"""Synthetic source trees, tiny Git histories and invented metadata only."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
spec=importlib.util.spec_from_file_location('public_source',Path(__file__).resolve().parents[1]/'tools/public_source.py')
public=importlib.util.module_from_spec(spec);spec.loader.exec_module(public)


class PublicSourceTests(unittest.TestCase):
    def test_only_reviewed_metadata_tables_cross_data_boundary(self):
        name='data/catalogs/vehicles.json';path=self.root/name;path.parent.mkdir(parents=True)
        path.write_text(json.dumps(dict(schema='ProjectMandy.BundledMappings',version=1,domain='vehicles',
            title_sha256='a'*64,locale='und',entries=[])))
        self.review(self.rows+[dict(source=name,path=name)])
        self.export();self.assertTrue((self.output/name).is_file())
        self.assertFalse(public.boundary('data/catalogs/private-index.json'))
        value=json.loads(path.read_text());value['asset_data']='invented base64 payload';path.write_text(json.dumps(value))
        with self.assertRaisesRegex(public.PackageError,'metadata-only schema'):public.read_source(self.root,name)

    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.base=Path(self.temp.name);self.root=self.base/'private-source';self.root.mkdir()
        names=sorted(public.MANDATORY|{'src/addon.cpp','.gitignore'})
        for name in names:
            path=self.root/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_text('# invented text\n',encoding='utf-8')
        (self.root/'.gitignore').write_text('__pycache__/\n')
        (self.root/'src/addon.cpp').write_text('int invented() { return 1; }\n')
        self.rows=[{'source':name,'path':name}for name in names]
        self.review(self.rows)
        self.output=self.base/'public-source'

    def review(self,rows):
        (self.root/public.REVIEW).write_text(json.dumps({'schema':'ProjectMandy.PublicSourceReview','version':1,'files':rows}))

    def export(self):return public.create_export(self.root,self.output,'a'*40)
    def git(self,*args):return subprocess.check_output(['git','-C',str(self.output),*args],text=True,stderr=subprocess.PIPE).strip()
    def init(self):
        self.git('init','-b','main');self.git('config','user.name','Invented Source Tester');self.git('config','user.email','fixture@example.invalid')
        self.git('add','.');self.git('commit','-m','Synthetic clean public snapshot')

    def test_existing_public_gallery_refuses_an_unreviewed_image(self):
        old=self.base/'old'
        gallery=old/'assets/screenshots/colossus-suit.png'
        gallery.parent.mkdir(parents=True)
        gallery.write_bytes(b'\x89PNG\r\n\x1a\nsynthetic')
        with self.assertRaisesRegex(public.PackageError,'reviewed original'):
            public.create_export(self.root,self.output,'a'*40,existing_public_root=old)
        self.assertFalse(self.output.exists())

    def test_exact_export_excludes_unlisted_private_history(self):
        (self.root/'private').mkdir();(self.root/'private/secret.json').write_text('{"invented":"private"}')
        (self.root/'AGENTS.md').write_text('# invented private agent instructions')
        marker=self.export();self.assertFalse(marker['private_history_included'])
        self.assertFalse((self.output/'AGENTS.md').exists());self.assertFalse((self.output/'private').exists())
        self.assertFalse(public.verify(self.output)['modified_from_export'])

    def test_boundary_cannot_be_overridden_by_review(self):
        for name in ['AGENTS.md','private/catalog.hpp','natives/table.json','docs/recovered.json','runtime/engines/larp/src/game.rs','runtime/docs/patches/invented.json','tools/package.py','tools/build_runtime.py','../escape.py','C:/secret.py']:
            with self.subTest(name=name):
                self.review(self.rows+[{'source':name,'path':name}])
                with self.assertRaisesRegex(public.PackageError,'boundaries'):public.review(self.root)
        self.assertFalse(self.output.exists())

    def test_only_exact_workspace_remap_is_permitted(self):
        self.review(self.rows+[{'source':'src/addon.cpp','path':'src/new.cpp'}])
        with self.assertRaisesRegex(public.PackageError,'rewrite'):public.review(self.root)

    def test_secret_and_binary_refused(self):
        for raw in [b'MZ\0invented',('token="'+'ghp_'+'X'*24+'"').encode()]:
            (self.root/'src/addon.cpp').write_bytes(raw)
            with self.assertRaises(public.PackageError):self.export()
        self.assertFalse(self.output.exists())

    def test_public_developer_can_edit_commit_build_without_private_history(self):
        self.export();self.init();first,report=public.build_check(self.output)
        self.assertFalse(report['modified_from_export'])
        (self.output/'src/addon.cpp').write_text('int invented() { return 2; }\n')
        with self.assertRaisesRegex(public.PackageError,'Commit'):public.build_check(self.output)
        self.git('add','.');self.git('commit','-m','Invented contributor improvement')
        head,report=public.build_check(self.output)
        self.assertNotEqual(first,head);self.assertEqual(head,self.git('rev-parse','HEAD'))
        self.assertTrue(report['modified_from_export']);self.assertFalse(report['gameplay_qualification'])
        with self.assertRaisesRegex(public.PackageError,'pinned export'):public.verify(self.output)

    def test_export_marker_cannot_disable_private_integration_gate(self):
        self.export();path=self.output/'integration/workers.json';path.parent.mkdir();path.write_text('{}')
        with self.assertRaisesRegex(public.PackageError,'bypass private'):public.verify(self.output,pinned=False)

    def test_archives_are_deterministic_and_never_include_git_metadata(self):
        self.export();self.init()
        one=public.archive(self.output,self.base/'one.zip');two=public.archive(self.output,self.base/'two.zip')
        self.assertEqual(one['sha256'],two['sha256'])
        with zipfile.ZipFile(one['archive'])as z:
            self.assertFalse(any('.git/'in name for name in z.namelist()))
            self.assertTrue(all(info.date_time==(1980,1,1,0,0,0)for info in z.infolist()))

    def test_generated_bytecode_is_not_archived(self):
        self.export();cache=self.output/'tools/__pycache__';cache.mkdir();(cache/'invented.pyc').write_bytes(b'bytecode')
        public.verify(self.output)
        result=public.archive(self.output,self.base/'cache-test.zip')
        with zipfile.ZipFile(result['archive'])as z:self.assertFalse(any('__pycache__'in name for name in z.namelist()))

    def test_unreviewed_extra_source_and_input_inside_tree_rejected(self):
        with self.assertRaisesRegex(public.PackageError,'outside'):public.create_export(self.root,self.root/'out','a'*40)
        self.export();(self.output/'src/unreviewed.cpp').write_text('int extra;')
        with self.assertRaisesRegex(public.PackageError,'Unreviewed file'):public.verify(self.output,pinned=False)

    def test_export_uses_canonical_lf_bytes(self):
        (self.root/'src/addon.cpp').write_bytes(b'int invented() {\r\n return 1;\r\n}\r\n')
        self.export()
        self.assertEqual((self.output/'src/addon.cpp').read_bytes(),b'int invented() {\n return 1;\n}\n')
        self.assertFalse(public.verify(self.output)['modified_from_export'])

    def test_only_reviewed_adapter_source_leaves_the_engine_tree(self):
        source,destination=next(iter(public.ADAPTER_MAP.items()))
        path=self.root/source;path.parent.mkdir(parents=True);path.write_text('// Invented adapter source only\n')
        self.review(self.rows+[{'source':source,'path':destination}])
        self.export()
        self.assertEqual((self.output/destination).read_text(),'// Invented adapter source only\n')
        self.assertFalse((self.output/'runtime/engines').exists())
        self.assertFalse(public.boundary(source))
        self.assertTrue(public.boundary(source,source=True))

    def test_exact_new_docs_and_frontend_module_do_not_expand_runtime_boundary(self):
        names=['docs/TELEKINESIS_TARGETING.md','docs/LOCAL_MODEL_QUALIFICATION.md',
               'runtime/apps/victory/src/launcher/save_import.rs']
        for name in names:
            path=self.root/name;path.parent.mkdir(parents=True,exist_ok=True)
            path.write_text('// Invented authored interface only\n',encoding='utf-8')
        self.review(self.rows+[{'source':name,'path':name}for name in names])
        self.export()
        for name in names:self.assertTrue((self.output/name).is_file())
        self.assertFalse(public.boundary('runtime/apps/victory/src/launcher/private_helper.rs'))
        self.assertFalse(public.boundary('runtime/docs/patches/invented.json'))

    def test_omitted_cpp_and_rust_dependencies_block_export(self):
        (self.root/'src/addon.cpp').write_text('#include "missing.hpp"\n')
        with self.assertRaisesRegex(public.PackageError,'dependency is missing'):self.export()
        (self.root/'src/addon.cpp').write_text('int invented;\n')
        source=self.root/'launcher/src/main.rs';source.parent.mkdir(parents=True);source.write_text('#[path="missing.rs"] mod ui;\n')
        self.review(self.rows+[{'source':'launcher/src/main.rs','path':'launcher/src/main.rs'}])
        with self.assertRaisesRegex(public.PackageError,'dependency is missing'):self.export()


if __name__=='__main__':unittest.main()
