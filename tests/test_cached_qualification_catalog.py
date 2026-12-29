"""Invented private snapshots only; no process, archive, or game calls."""
import copy
import json
from pathlib import Path
import sqlite3
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path[:0]=[str(Path(__file__).resolve().parents[1]/'tools'),str(Path(__file__).resolve().parents[1]/'python')]
import cached_qualification_catalog as cached
import catalog_preparation
import pm_larp_addon
from projectmandy_catalog import pedtype
from projectmandy_wardrobe import index


class CachedQualificationTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.game=self.root/'game';self.game.mkdir()
        (self.game/'game_scarlett_master.exe').write_bytes(b'invented title')
        self.title=cached.sha256(self.game/'game_scarlett_master.exe');self.generation='a'*64
        self.session=self.root/'session';self.home=self.session/'shvi';self.home.mkdir(parents=True)
        cached.write_json(self.session/'staging-manifest.private.json',{})
        self.profile=dict(game=str(self.game),catalog_directory=str(self.root/'cache'),catalog_mode='qualification',
            qualification_session=True,disposable_data=True,projectmandy_addon=dict(enabled=True,home=str(self.home),session=str(self.session),environment={}))
        policy=dict(schema='ProjectMandy.PedtypePolicy',version=1,read_only=True,no_native_calls=True,
            property_key='0x3a57a0fc',mode=0,guard_sha256=[row[2]for row in pedtype.GUARDS])
        item=dict(id='invented:coat',key='0x0000000b',state='0x0000000c',category='0x0000000d',body='female',
            label='Invented coat',item_name_verified=True,application_mapped=True,compatible=False,owned=False,
            label_source=dict(kind='localized',origin='invented cached producer',source_sha256='b'*64),
            definition_source=dict(archive='invented.rpf',entry='1',key='0x0000000b'),
            ancestry_complete=True,pedtype_values=[f'0x{pedtype.FEMALE:08x}'],
            proof=dict(definition_link=True,category_link=True,state_link=True,body_link=True))
        self.documents=dict(wardrobe_browse=dict(schema='ProjectMandy.PreparedWardrobe',version=1,title_sha256=self.title,
            catalog_id=self.generation,status='available',offset=0,has_more=False,total_items=1,items=[item],
            categories=[dict(id='0x0000000d',label='Invented tops',kind='clothing')],body_policy=policy,coverage_complete=False,trainer_ready=False),
            dispositions=dict(schema='ProjectMandy.CachedWardrobeQualificationLedger',version=1,title_sha256=self.title,
                generation=self.generation,coverage_complete=False,trainer_ready=False,discovered=2,resolved=1,unresolved=1,
                items=[dict(id='invented:coat',disposition='qualified_metadata',blockers=[]),dict(id='invented:unresolved',disposition='unresolved',blockers=['No exact name'])]),
            feature_catalogue=dict(version=1,build=1794606036,installation_generation=self.generation,
                catalog_complete=False,catalog_mode='qualification',entries=[dict(kind='weapon',key='0x00000015',label='Invented launcher',
                    category='Launchers',source='Invented metadata',label_basis='Invented exact display key')]),
            audit_weapon_ids=dict(schema='ProjectMandy.PreparedWeaponAudit',version=1,title_sha256=self.title,catalog_id=self.generation,
                catalog_mode='qualification',qualification_session=True,disposable_data=True,read_only=True,no_mutation_authority=True,items=[dict(key='0x00000015')]))
        self.publish()

    def publish(self):
        files={}
        for key,doc in self.documents.items():
            path=self.root/(key+'.json');cached.write_json(path,doc)
            files[key]=dict(path=str(path),bytes=path.stat().st_size,sha256=cached.sha256(path))
        manifest=dict(schema=cached.SCHEMA,version=1,title_sha256=self.title,generation=self.generation,
            catalog_mode='qualification',qualification_session=True,disposable_data=True,coverage_complete=False,trainer_ready=False,
            input_scope='Invented two-definition qualification; installation coverage is incomplete',files=files)
        path=self.root/'manifest.json';cached.write_json(path,manifest)
        self.profile['qualification_catalog_manifest']=dict(path=str(path),sha256=cached.sha256(path))

    def test_bulk_preparation_reuses_static_generation_and_existing_staging(self):
        first=cached.prepare(self.profile,self.root/'cache');second=cached.prepare(self.profile,self.root/'cache')
        self.assertFalse(first['index']['reused']);self.assertTrue(second['index']['reused'])
        self.assertFalse(first['trainer_ready']);self.assertFalse(first['coverage_complete'])
        context=cached.read_json(first['context_file'])
        reply=index.query(dict(context,source='full_compatible_catalog',body='female'))
        self.assertEqual(reply['items'][0]['label'],'Invented coat');self.assertFalse(reply['items'][0]['compatible'])
        profile=pm_larp_addon.stage_prepared_metadata(self.profile,first)
        self.assertEqual(profile['projectmandy_addon']['environment']['PROJECTMANDY_CATALOG_MODE'],'qualification')
        self.assertTrue((self.home/'wardrobe-prepared.json').is_file())
        self.assertFalse(pm_larp_addon.validate_prepared_metadata(profile,self.home,cached.read_json(self.session/'staging-manifest.private.json'))['coverage_complete'])

    def test_external_garments_never_provide_model_authority(self):
        _,prepared=catalog_preparation.prepare_profile(self.profile)
        for title,generation in [('0'*64,self.generation),(self.title,'other')]:
            with self.assertRaisesRegex(ValueError,'identity differs'):
                pm_larp_addon.prepared_user_models(prepared,title=title,generation=generation)
        self.assertEqual(pm_larp_addon.prepared_user_models(prepared,title=self.title,generation=self.generation),(None,None))
        with self.assertRaisesRegex(ValueError,'identity differs'):
            pm_larp_addon.prepared_user_models(dict(prepared,external_manifest=None),title=self.title,generation=self.generation)

    def test_prewarm_launch_joins_cached_generation_without_readers_or_runtime(self):
        with patch('installation_catalog.prepare_installation',side_effect=AssertionError('No archive/runtime preparation allowed')):
            profile,first=catalog_preparation.prepare_profile(self.profile)
            _,second=catalog_preparation.prepare_profile(profile)
        self.assertEqual(first['context_file'],second['context_file'])

    def test_normal_prepared_metadata_needs_no_disposable_session_and_preserves_all_dispositions(self):
        profile=dict(self.profile,catalog_mode='prepared',prepared_catalog_manifest=self.profile['qualification_catalog_manifest'])
        for key in ('qualification_catalog_manifest','qualification_session','disposable_data'):profile.pop(key,None)
        with patch('installation_catalog.prepare_installation',side_effect=AssertionError('Pinned prepared metadata must not rebuild')):
            selected,first=catalog_preparation.prepare_profile(profile);_,second=catalog_preparation.prepare_profile(selected)
        self.assertEqual(first['mode'],'prepared');self.assertTrue(second['index']['reused'])
        self.assertFalse(first['trainer_ready']);self.assertFalse(first['coverage_complete'])
        self.assertEqual(first['dispositions'],dict(discovered=2,resolved=1,unresolved=1))
        self.assertNotIn('disposable_data',first);self.assertNotIn('qualification_session',first)
        staged=pm_larp_addon.stage_prepared_metadata(profile,first)
        self.assertEqual(staged['projectmandy_addon']['environment']['PROJECTMANDY_CATALOG_MODE'],'prepared')
        receipt=pm_larp_addon.validate_prepared_metadata(staged,self.home,cached.read_json(self.session/'staging-manifest.private.json'))
        self.assertFalse(receipt['trainer_ready']);self.assertFalse(receipt['coverage_complete'])
        context=cached.read_json(first['context_file']);self.assertNotIn('disposable_data',context)
        self.assertFalse(index.query(dict(context,body='female'))['items'][0]['compatible'])
        # A normal partial generation must never become strict complete launch.
        with self.assertRaises(ValueError):pm_larp_addon.validate_prepared_metadata(dict(staged,catalog_mode='installation'),self.home,cached.read_json(self.session/'staging-manifest.private.json'))

    def test_explicit_qualification_flags_are_required(self):
        for name,value in [('catalog_mode','installation'),('qualification_session',False),('disposable_data',False)]:
            with self.subTest(name=name),self.assertRaisesRegex(ValueError,'explicit disposable'):
                cached.load(dict(self.profile,**{name:value}))

    def test_external_hash_is_mandatory(self):
        self.profile['qualification_catalog_manifest']['sha256']='0'*64
        with self.assertRaisesRegex(ValueError,'checksum'):cached.load(self.profile)

    def test_wrong_title_rejected(self):
        (self.game/'game_scarlett_master.exe').write_bytes(b'different invented title')
        with self.assertRaisesRegex(ValueError,'installation'):cached.load(self.profile)

    def test_full_ledger_cannot_drop_unresolved_or_selected_rows(self):
        for change in ('drop_unresolved','hide_selected','count'):
            original=copy.deepcopy(self.documents)
            if change=='drop_unresolved':self.documents['dispositions']['items'].pop()
            elif change=='hide_selected':self.documents['dispositions']['items'][0]['disposition']='unresolved';self.documents['dispositions']['items'][0]['blockers']=['invented']
            else:self.documents['dispositions']['resolved']=2
            self.publish()
            with self.subTest(change=change),self.assertRaisesRegex(ValueError,'counts differ'):cached.load(self.profile)
            self.documents=original

    def test_process_authority_and_preapproved_fit_are_rejected(self):
        for name,value in [('runtime_mapping_pid',1),('address','0x100'),('compatible',True),('owned',True)]:
            item=self.documents['wardrobe_browse']['items'][0];item[name]=value;self.publish()
            with self.subTest(name=name),self.assertRaisesRegex(ValueError,'forbidden|must remain false'):cached.load(self.profile)
            item.pop(name)

    def test_unresolved_body_and_unproved_definition_are_rejected(self):
        for change in ('body','proof','source'):
            original=copy.deepcopy(self.documents);item=self.documents['wardrobe_browse']['items'][0]
            if change=='body':item['pedtype_values']=[f'0x{pedtype.MALE:08x}']
            elif change=='proof':item['proof']['state_link']=False
            else:item['definition_source']['key']='0x000000ff'
            self.publish()
            with self.subTest(change=change),self.assertRaises(ValueError):cached.load(self.profile)
            self.documents=original

    def test_missing_or_modified_inputs_fail_bounded(self):
        (self.root/'dispositions.json').unlink()
        with self.assertRaisesRegex(ValueError,'missing'):cached.load(self.profile)

    def test_immutable_private_copy_tamper_is_not_silently_rebuilt(self):
        result=cached.prepare(self.profile,self.root/'cache')
        Path(result['wardrobe_browse']).write_text('{}')
        with self.assertRaisesRegex(ValueError,'immutable private file changed'):cached.prepare(self.profile,self.root/'cache')

    def test_same_count_sqlite_row_mutation_cannot_republish_expected_checksum(self):
        result=cached.prepare(self.profile,self.root/'cache');path=Path(result['index']['path'])
        published=path.with_name('index-receipt.private.json');prior=published.read_bytes()
        with sqlite3.connect(path)as db:db.execute("UPDATE item SET value=? WHERE seq=0",('{"id":"changed"}',));db.commit()
        self.assertEqual(index.inspect(path,result['index']['fingerprint']),1)
        with self.assertRaisesRegex(ValueError,'immutable query index changed'):cached.prepare(self.profile,self.root/'cache')
        self.assertEqual(published.read_bytes(),prior)

    def test_launch_chain_cached_result_rechecks_immutable_database(self):
        profile,result=catalog_preparation.prepare_profile(self.profile)
        with sqlite3.connect(result['index']['path'])as db:db.execute('UPDATE item SET body=? WHERE seq=0',('male',));db.commit()
        with self.assertRaisesRegex(ValueError,'immutable query index changed'):catalog_preparation.prepare_profile(profile)

    def test_metadata_cannot_be_inside_application(self):
        with self.assertRaisesRegex(ValueError,'outside'):
            cached.load(dict(self.profile,package=str(self.root)))

    def test_missing_audit_identity_and_unidentified_feature_are_rejected(self):
        self.documents['audit_weapon_ids']['items']=[];self.publish()
        with self.assertRaisesRegex(ValueError,'missing from'):cached.load(self.profile)
        self.documents['audit_weapon_ids']['items']=[dict(key='0x00000015')]
        self.documents['feature_catalogue']['entries'][0]['label']='Unidentified launcher';self.publish()
        with self.assertRaisesRegex(ValueError,'unresolved'):cached.load(self.profile)


if __name__=='__main__':unittest.main()
