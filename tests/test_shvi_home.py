"""Synthetic staged files and fake junctions; never touches an installed game."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch,Mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import shvi_home as home


class FakeJunctions:
    def __init__(self):self.entries={};self.operations=[];self.fail=False;self.partial=False;self.foreign=False
    def exists(self,path):return path in self.entries
    def target(self,path):
        kind,target=self.entries[path]
        if kind!='junction':raise ValueError('Real folder is not launcher-owned')
        return target
    def rename(self,source,target):
        if target in self.entries:raise OSError('Destination exists')
        self.operations.append(('rename',source,target));self.entries[target]=self.entries.pop(source)
    def create(self,link,target):
        self.operations.append(('create',link,target))
        if self.partial:self.entries[link]=('junction',target)
        if self.foreign:self.entries[link]=('folder',None)
        if self.fail:raise OSError('Synthetic creator failed')
        self.entries[link]=('junction',target)


class HomeTests(unittest.TestCase):
    def publish_metadata_then_move(self,*,legacy_newline=None,change=None):
        old=self.home;manifest_path=old.parent/'staging-manifest.private.json'
        base=json.loads(manifest_path.read_text())
        if legacy_newline is not None:
            manifest_path.write_bytes((json.dumps(base,indent=2)+'\n').replace('\n',legacy_newline).encode('utf-8'))
        first=self.ensure();record_path=Path(first['receipt'])
        if legacy_newline is not None:
            record=json.loads(record_path.read_text());record.pop('ownership');home.write_json(record_path,record)
        metadata=dict(generation='invented',files={})
        published=dict(base,prepared_metadata=metadata)
        if change is not None:change(published,old)
        home.write_json(manifest_path,published)
        self.root=self.base/'next-state';self.root.mkdir();self.home=self.stage('next')
        return old,record_path

    def test_stable_creation_ownership_survives_only_metadata_publication(self):
        old,receipt=self.publish_metadata_then_move()
        result=self.ensure(migration=True)
        self.assertEqual(result['recognized_previous_installation']['manifest_match'],'stable-creation-manifest')
        self.assertEqual(self.ops.target(Path(result['backup_entry'])),old)
        self.assertTrue((old/'plugins/project_mandy.asi').is_file())

    def test_legacy_crlf_receipt_matches_exact_pre_metadata_writer(self):
        old,_=self.publish_metadata_then_move(legacy_newline='\r\n')
        result=self.ensure(migration=True)
        self.assertEqual(result['recognized_previous_installation']['manifest_match'],'legacy-prepared-metadata-publication')
        self.assertEqual(self.ops.target(Path(result['backup_entry'])),old)

    def test_legacy_lf_receipt_matches_exact_pre_metadata_writer(self):
        self.publish_metadata_then_move(legacy_newline='\n')
        self.assertEqual(self.ensure(migration=True)['recognized_previous_installation']['manifest_match'],'legacy-prepared-metadata-publication')

    def test_metadata_reconstruction_never_ignores_other_manifest_fields(self):
        old,_=self.publish_metadata_then_move(legacy_newline='\r\n',change=lambda value,old:value.update(files=['invented-foreign-creation-file']))
        before=list(self.ops.operations)
        with self.assertRaisesRegex(ValueError,'outside this state root'):self.ensure(migration=True)
        self.assertEqual(self.ops.target(self.link),old);self.assertEqual(self.ops.operations,before)

    def test_stable_fingerprint_rejects_rehashed_replacement_payload(self):
        def replace(value,old):
            payload=old/'plugins/project_mandy.asi';payload.write_bytes(b'invented replacement')
            value['payloads']['trainer'].update(bytes=payload.stat().st_size,sha256=home.sha256(payload))
        old,_=self.publish_metadata_then_move(change=replace)
        before=list(self.ops.operations)
        with self.assertRaisesRegex(ValueError,'outside this state root'):self.ensure(migration=True)
        self.assertEqual(self.ops.target(self.link),old);self.assertEqual(self.ops.operations,before)

    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.base=Path(self.temp.name);self.game=self.base/'game';self.root=self.base/'state'
        self.game.mkdir();self.root.mkdir();self.ops=FakeJunctions();self.home=self.stage('new');self.link=self.game/'shvi'
    def stage(self,name):
        session=self.root/name;shvi=session/'shvi';shvi.mkdir(parents=True);rows={}
        for key,relative in home.PAYLOADS.items():
            path=session/relative;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(('invented-'+name+'-'+key).encode())
            rows[key]={'path':str(path),'sha256':home.sha256(path),'bytes':path.stat().st_size}
        (session/'staging-manifest.private.json').write_text(json.dumps(dict(version=1,payloads=rows,no_old_identity_receipts=True,no_pending_requests_copied=True)))
        return shvi
    def ensure(self,**kwargs):return home.ensure_home(self.game,self.home,self.root,allow_recognized_migration=kwargs.get('migration',False),_ops=self.ops,_active_titles=kwargs.get('alive',lambda:[]))
    def test_create_then_exact_match_reuses_without_mutation(self):
        first=self.ensure();self.assertEqual(first['status'],'created');count=len(self.ops.operations)
        second=self.ensure();self.assertEqual(second['status'],'reused');self.assertEqual(len(self.ops.operations),count)
        self.assertTrue(Path(second['receipt']).is_relative_to(self.root))
    def test_junction_creator_uses_explicit_windows_component_without_path_lookup(self):
        executable=self.base/'Windows/System32/WindowsPowerShell/v1.0/powershell.exe'
        with patch.object(home,'windows_powershell',return_value=executable),patch.object(home.subprocess,'run',return_value=Mock(returncode=0))as run:
            home.WindowsJunctions().create(self.link,self.home)
        self.assertEqual(run.call_args.args[0][0],str(executable))
        self.assertEqual(run.call_args.kwargs['env']['PROJECTMANDY_JUNCTION_LINK'],str(self.link))
        self.assertEqual(run.call_args.kwargs['env']['PROJECTMANDY_JUNCTION_TARGET'],str(self.home))
    def test_owned_retarget_preserves_old_junction_entry(self):
        old=self.stage('old');self.ops.entries[self.link]=('junction',old);result=self.ensure()
        self.assertEqual(result['status'],'retargeted');self.assertEqual(self.ops.target(self.link),self.home)
        self.assertEqual(self.ops.target(Path(result['backup_entry'])),old)
        self.assertTrue((old/'plugins/project_mandy.asi').exists())
    def test_creator_failure_restores_old_entry_and_preserves_partial(self):
        old=self.stage('old');self.ops.entries[self.link]=('junction',old);self.ops.fail=self.ops.partial=True
        with self.assertRaisesRegex(ValueError,'existing entries were preserved'):self.ensure()
        self.assertEqual(self.ops.target(self.link),old)
        receipt=json.loads(next((self.root/'shvi-home-links').glob('*.json')).read_text())
        self.assertEqual(receipt['status'],'rolled_back');self.assertIn(Path(receipt['failed_entry']),self.ops.entries)
    def test_real_folder_and_unowned_junction_are_untouched(self):
        for entry in [('folder',None),('junction',self.game)]:
            self.ops.entries[self.link]=entry
            with self.assertRaises(ValueError):self.ensure()
            self.assertEqual(self.ops.entries[self.link],entry);self.assertEqual(self.ops.operations,[])
    def test_foreign_entry_racing_creator_failure_is_never_moved(self):
        old=self.stage('old');self.ops.entries[self.link]=('junction',old);self.ops.fail=self.ops.foreign=True
        with self.assertRaises(ValueError):self.ensure()
        self.assertEqual(self.ops.entries[self.link],('folder',None))
        receipt=json.loads(next((self.root/'shvi-home-links').glob('*.json')).read_text())
        self.assertEqual(receipt['status'],'recovery_required')
        self.assertEqual(self.ops.target(Path(receipt['backup_entry'])),old)
        self.assertEqual([op[0] for op in self.ops.operations],['rename','create'])
    def test_live_game_refuses_even_reuse_before_any_mutation(self):
        self.ops.entries[self.link]=('junction',self.home)
        with self.assertRaisesRegex(ValueError,'game is alive'):self.ensure(alive=lambda:[{'pid':123}])
        self.assertEqual(self.ops.operations,[])
    def test_hash_corruption_and_missing_manifest_refuse(self):
        (self.home/'plugins/project_mandy.asi').write_text('changed')
        with self.assertRaisesRegex(ValueError,'payload'):self.ensure()
        (self.home.parent/'staging-manifest.private.json').unlink()
        with self.assertRaisesRegex(ValueError,'manifest'):self.ensure()
        self.assertEqual(self.ops.operations,[])
    def test_outside_home_and_relative_paths_refuse(self):
        with self.assertRaises(ValueError):home.ensure_home(self.game,Path('relative'),self.root,_ops=self.ops,_active_titles=lambda:[])
        with self.assertRaises(ValueError):home.ensure_home(self.game,self.home,self.game,_ops=self.ops,_active_titles=lambda:[])
    def test_old_target_needs_valid_staging_manifest(self):
        old=self.stage('old');(old.parent/'staging-manifest.private.json').unlink();self.ops.entries[self.link]=('junction',old)
        with self.assertRaises(ValueError):self.ensure()
        self.assertEqual(self.ops.operations,[])
    def test_recognized_previous_installation_can_migrate_without_moving_target(self):
        old=self.home;first=self.ensure();old_root=self.root
        self.root=self.base/'second-state';self.root.mkdir();self.home=self.stage('next')
        with self.assertRaisesRegex(ValueError,'outside this state root'):self.ensure()
        moved=self.ensure(migration=True)
        self.assertEqual(moved['status'],'retargeted');self.assertEqual(self.ops.target(self.link),self.home)
        self.assertEqual(self.ops.target(Path(moved['backup_entry'])),old)
        self.assertEqual(Path(moved['recognized_previous_installation']['root']),old_root)
        self.assertTrue((old/'plugins/project_mandy.asi').is_file())
        self.assertEqual(json.loads(Path(first['receipt']).read_text())['status'],'created')
    def test_cross_root_forgery_or_corruption_stays_untouched(self):
        old=self.home;first=self.ensure();self.root=self.base/'other-state';self.root.mkdir();self.home=self.stage('next')
        receipt=Path(first['receipt']);record=json.loads(receipt.read_text());record['manifest']['sha256']='0'*64;receipt.write_text(json.dumps(record))
        before=list(self.ops.operations)
        with self.assertRaises(ValueError):self.ensure(migration=True)
        self.assertEqual(self.ops.target(self.link),old);self.assertEqual(self.ops.operations,before)

if __name__=='__main__':unittest.main()
