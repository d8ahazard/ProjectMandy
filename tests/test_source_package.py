"""Synthetic source-package boundaries; no title, dependency or Git writes."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

SPEC = importlib.util.spec_from_file_location('package_source', Path(__file__).resolve().parents[1] / 'tools/package_source.py')
package = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(package)


class SourcePackageTests(unittest.TestCase):
    def test_exact_mapping_tables_require_their_metadata_only_schema(self):
        name='data/catalogs/vehicles.json';path=self.root/name;path.parent.mkdir(parents=True)
        path.write_text(json.dumps(dict(schema='ProjectMandy.BundledMappings',version=1,domain='vehicles',
            title_sha256='a'*64,locale='und',entries=[])))
        self.review(self.names+[name]);package.validated_payloads(self.root,self.names+[name])
        self.assertFalse(package.boundary_allowed('data/catalogs/runtime-index.json'))
        value=json.loads(path.read_text());value['save_bytes']='invented';path.write_text(json.dumps(value))
        with self.assertRaisesRegex(package.PackageError,'metadata-only schema'):
            package.validated_payloads(self.root,self.names+[name])

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / 'source'
        self.root.mkdir()
        self.names = ['README.md', 'LICENSE', 'NOTICE.txt', 'src/addon.cpp',
                      'tools/package_source.py', 'distribution/source-files.txt']
        for name, content in [('README.md', '# Synthetic preview\n'), ('LICENSE', 'Synthetic license fixture\n'),
                              ('NOTICE.txt', 'Synthetic notice fixture\n'), ('src/addon.cpp', 'int fixture() { return 1; }\n'),
                              ('tools/package_source.py', '# synthetic packaging-tool fixture\n')]:
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content, encoding='utf-8')
        self.output = Path(self.temp.name) / 'packages'
        self.review(self.names)

    def review(self, names):
        path=self.root/package.REVIEW_MANIFEST
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_text('# Original synthetic review fixture\n'+'\n'.join(sorted(names))+'\n')

    def make(self, names=None, **kwargs):
        return package.create_package(self.root, self.output, self.names if names is None else names,
                                      source_commit='a' * 40, **kwargs)

    def test_exact_manifest_full_version_and_checksums(self):
        (self.root / 'untracked-runtime.json').write_text('{"private":true}')
        result = self.make(name='ProjectMandy-0.1.0-source-preview')
        archive = Path(result['archive'])
        self.assertEqual(archive.name, 'ProjectMandy-0.1.0-source-preview.zip')
        with zipfile.ZipFile(archive) as zipped:
            prefix = 'ProjectMandy-0.1.0-source-preview/'
            self.assertEqual(set(zipped.namelist()), {prefix + n for n in self.names + ['source-manifest.json']})
            manifest = json.loads(zipped.read(prefix + 'source-manifest.json'))
            for row in manifest['files']:
                raw = zipped.read(prefix + row['path'])
                self.assertEqual(package.sha256(raw), row['sha256'])
                self.assertEqual(len(raw), row['bytes'])
            self.assertFalse(manifest['phase1_release_ready'])
        with self.assertRaises(FileExistsError):
            self.make(name='ProjectMandy-0.1.0-source-preview')

    def test_runtime_media_and_outreach_paths_rejected_before_output(self):
        for name in ['addon/core.dll', 'natives/1794606036.json', 'docs/catalogue.json', 'docs/logs.txt',
                     'private/receipt.txt', 'docs/capture.png', 'marketing/POST_QUEUE.md', 'marketing/TARGETS.md',
                     'marketing/METRICS.md', 'tools/weapon.private.py', '.env', '../outside.py', 'C:/secret.py']:
            with self.subTest(name=name), self.assertRaises(package.PackageError):
                self.make(self.names + [name])
        self.assertFalse(self.output.exists())

    def test_binary_or_secret_masquerading_as_source_rejected(self):
        target = self.root / 'src/addon.cpp'
        target.write_bytes(b'MZ\x00synthetic')
        with self.assertRaises(package.PackageError):
            self.make()
        target.write_text('token = "' + 'ghp_' + 'Z' * 24 + '"')
        with self.assertRaisesRegex(package.PackageError, 'Potential secret'):
            self.make()
        target.write_text('-----BEGIN ' + 'PRIVATE KEY-----')
        with self.assertRaisesRegex(package.PackageError, 'Potential secret'):
            self.make()
        self.assertFalse(self.output.exists())

    def test_duplicates_missing_notices_and_output_inside_source_refused(self):
        for names in [self.names + ['README.md'], [n for n in self.names if n != 'NOTICE.txt']]:
            with self.assertRaises(package.PackageError):
                self.make(names)
        with self.assertRaises(package.PackageError):
            package.create_package(self.root, self.root / 'output', self.names)
        self.assertFalse((self.root / 'output').exists())

    def test_symlink_escape_refused_when_platform_supports_it(self):
        outside = Path(self.temp.name) / 'outside.cpp'
        outside.write_text('int outside_fixture;')
        link = self.root / 'src/linked.cpp'
        try:
            link.symlink_to(outside)
        except OSError:
            self.skipTest('Creating symbolic links is unavailable on this Windows account')
        self.review(self.names+['src/linked.cpp'])
        with self.assertRaises(package.PackageError):
            self.make(self.names + ['src/linked.cpp'])
        self.assertFalse(self.output.exists())

    def test_changed_snapshot_and_external_svg_refused_before_write(self):
        def changed():
            raise package.PackageError('Changed fixture')
        with self.assertRaisesRegex(package.PackageError, 'Changed fixture'):
            self.make(verify_unchanged=changed)
        path = self.root / 'assets/project-mandy-mark.svg'
        path.parent.mkdir()
        path.write_text('<svg><image href="external.png"/></svg>')
        self.review(self.names+['assets/project-mandy-mark.svg'])
        with self.assertRaises(package.PackageError):
            self.make(self.names + ['assets/project-mandy-mark.svg'])
        self.assertFalse(self.output.exists())

    def test_new_source_extensions_do_not_bypass_review(self):
        for name in ['src/natives.hpp','tools/generated.py']:
            path=self.root/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_text('// synthetic disguised table\n')
            self.assertTrue(package.boundary_allowed(name))
            self.assertFalse(package.allowed_source(name,package.reviewed_sources(self.root)))
            with self.assertRaisesRegex(package.PackageError,'not been reviewed'):
                self.make(self.names+[name])
        self.assertFalse(self.output.exists())

    def test_malicious_review_cannot_override_hard_exclusions(self):
        for name in ['natives/table.hpp','tools/catalog.private.py','tools/catalog.sqlite3','docs/catalogue.json','runtime/source.rs','../escape.py']:
            self.review(self.names+[name])
            with self.assertRaisesRegex(package.PackageError,'cannot override'):
                self.make(self.names+[name])
        self.assertFalse(self.output.exists())

    def test_missing_reviewed_file_and_partial_exports_fail_explicitly(self):
        for mandatory in ['README.md','tools/package_source.py',package.REVIEW_MANIFEST]:
            with self.assertRaisesRegex(package.PackageError,'partial exports are unsupported'):
                self.make([name for name in self.names if name!=mandatory])
        (self.root/'src/addon.cpp').unlink()
        with self.assertRaisesRegex(package.PackageError,'Reviewed source file is missing'):
            self.make()
        self.assertFalse(self.output.exists())

    def test_review_requires_tool_manifest_notices_and_unique_paths(self):
        for names in ([n for n in self.names if n!='tools/package_source.py'],self.names+['README.md']):
            self.review(names)
            with self.assertRaises(package.PackageError):self.make()

    def test_same_reviewed_snapshot_has_deterministic_archive_bytes(self):
        first=self.make(name='fixture');other=Path(self.temp.name)/'second-output'
        second=package.create_package(self.root,other,reversed(self.names),name='fixture',source_commit='a'*40)
        self.assertEqual(first['sha256'],second['sha256'])
        self.assertEqual(Path(first['archive']).read_bytes(),Path(second['archive']).read_bytes())
        with zipfile.ZipFile(first['archive']) as archive:
            self.assertTrue(all(info.date_time==(1980,1,1,0,0,0) for info in archive.infolist()))
            self.assertIn('fixture/'+package.REVIEW_MANIFEST,archive.namelist())
            self.assertIn('fixture/tools/package_source.py',archive.namelist())


if __name__ == '__main__':
    unittest.main()
