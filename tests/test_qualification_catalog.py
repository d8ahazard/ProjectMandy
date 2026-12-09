"""Invented partial ledgers; no installed data, process access or game calls."""
import copy
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock

sys.path[:0]=[str(Path(__file__).resolve().parents[1]/'tools'),str(Path(__file__).resolve().parents[1]/'python')]
import installation_catalog as ic
import catalog_preparation as preparation
import pm_larp_addon as addon
import qualify_features as qualify
from start_feature_qualifier import catalog_binding_mode
from projectmandy_wardrobe import installation


class QualificationCatalogTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name);self.game=self.root/'game';self.game.mkdir()
        (self.game/'game_scarlett_master.exe').write_bytes(b'Invented executable')
        archive=bytearray(64);archive[:4]=b'9FPR';struct.pack_into('<I',archive,4,64)
        (self.game/'invented.rpf').write_bytes(archive)
        self.session=self.root/'session';self.home=self.session/'shvi';self.home.mkdir(parents=True)
        addon.write_json(self.session/'staging-manifest.private.json',{})
        self.profile=dict(game=str(self.game),catalog_directory=str(self.root/'catalog'),catalog_mode='qualification',
            qualification_session=True,disposable_data=True,
            projectmandy_addon=dict(enabled=True,session=str(self.session),home=str(self.home),environment={}))

    def ledger(self,title,generation):
        source=dict(kind='localized',archive='invented.rpf',entry='1')
        proof=dict(definition_link=True,category_link=True,state_link=True,body_link=True,item_alias_link=True)
        rows=[dict(id='invented:coat',domain='wardrobe',disposition='selectable',label='Invented coat',category='Tops',
            native_key=11,state=12,slot=13,body='female',label_source=source,proof=proof,application_mapped=True),
            dict(id='invented:launcher',domain='weapons',disposition='selectable',label='Invented launcher',category='Launchers',
                weapon_key=21,weapon_group=31,equip_model=41,label_source=source,
                proof=dict(definition_link=True,category_link=True,equip_link=True),application_mapped=True),
            dict(id='unresolved:weapon',domain='weapons',weapon_key=22,disposition='unresolved',blockers=['Exact name not yet resolved']),
            dict(id='unresolved:vehicle',domain='vehicles',model_key=55,disposition='unresolved',blockers=['Exact vehicle class unresolved'])]
        return dict(schema=ic.SCHEMA,version=1,title_sha256=title,locale='en-US',generation=generation,status='blocked',
            archive_inventory_complete=True,coverage_complete=False,items=rows,blockers=['Unresolved mappings remain'],
            domains=dict(wardrobe=dict(discovered=1,resolved=1,non_player=0,unresolved=0),
                weapons=dict(discovered=2,resolved=1,non_player=0,unresolved=1),
                vehicles=dict(discovered=1,resolved=0,non_player=0,unresolved=1)))

    def prepare(self,profile=None):
        def reader(tool,request,output):addon.write_json(output/'catalog.private.json',dict(status='blocked',archive_inventory_complete=True))
        def finalize(request,output,runtime):addon.write_json(output/'catalog.private.json',self.ledger(request['installation']['title_sha256'],request['generation']))
        return ic.prepare_installation(profile or self.profile,runner=reader,runtime_prepare=lambda *args:dict(state='exported'),finalizer=finalize)

    def projection(self):
        installed=self.prepare()
        with mock.patch.object(ic,'prepare_installation',return_value=installed):
            prepared=preparation.prepare(self.profile)
        return installed,prepared

    def test_explicit_flags_required_and_strict_default_stays_blocked(self):
        for field in ('qualification_session','disposable_data'):
            for value in (False,'true',1,None):
                profile=dict(self.profile,**{field:value})
                with self.subTest(field=field,value=value),self.assertRaises(ic.CatalogPreparationError):self.prepare(profile)
        installed=self.prepare();ledger=addon.read_json(installed['index_file'])
        with self.assertRaises(ic.CatalogPreparationError):ic.validate_report(ledger,title_sha256=ledger['title_sha256'],locale='en-US')
        ic.validate_report(ledger,title_sha256=ledger['title_sha256'],locale='en-US',allow_unresolved=True)
        self.assertFalse(installed['ready']);self.assertFalse(installed['trainer_ready'])
        self.assertFalse(ledger['coverage_complete']);self.assertEqual(len(ledger['items']),4)

    def test_separate_cache_reuses_qualification_but_never_strict(self):
        first=self.prepare();second=self.prepare()
        self.assertTrue(second['reused']);self.assertEqual(first['generation'],second['generation'])
        self.assertIn('qualification',Path(first['index_file']).parts)
        strict=dict(self.profile,catalog_mode='installation')
        with self.assertRaises(ic.CatalogPreparationError):self.prepare(strict)
        self.assertTrue(Path(first['index_file']).exists())

    def test_normal_preparation_builds_and_stages_from_local_inputs_without_test_flags(self):
        profile=dict(self.profile,catalog_mode='prepared')
        for key in ('qualification_session','disposable_data'):profile.pop(key,None)
        installed=self.prepare(profile)
        with mock.patch.object(ic,'prepare_installation',return_value=installed):
            prepared=preparation.prepare(profile)
        self.assertEqual(prepared['mode'],'prepared');self.assertFalse(prepared['trainer_ready'])
        self.assertFalse(prepared['coverage_complete']);self.assertNotIn('disposable_data',prepared)
        self.assertEqual(len(addon.read_json(prepared['disposition_ledger'])['items']),4)
        self.assertTrue(Path(prepared['wardrobe_browse']).is_file())
        staged=addon.stage_prepared_metadata(profile,prepared)
        metadata=addon.validate_prepared_metadata(staged,self.home,addon.read_json(self.session/'staging-manifest.private.json'))
        self.assertEqual(metadata['mode'],'prepared');self.assertFalse(metadata['coverage_complete'])
        self.assertEqual(set(metadata['files']),{'wardrobe_browse','feature_catalogue'})
        self.assertFalse((self.home/'weapon-audit-input.json').exists())
        self.assertEqual(addon.read_json(prepared['wardrobe_browse'])['items'][0]['compatible'],False)
        bound,args=catalog_binding_mode(dict(catalog_preparation=prepared),self.home)
        self.assertTrue(bound);self.assertEqual(args,['--prepared-catalog',str(self.home/'feature_catalogue.json')])
        with mock.patch.object(qualify,'registered_weapons',side_effect=AssertionError('No gameplay catalog census')):
            self.assertEqual(qualify.qualification_keys(None,None,prepared=self.home/'feature_catalogue.json'),[21])

    def test_projects_only_valid_rows_preserves_ledger_and_all_weapon_ids(self):
        installed,prepared=self.projection()
        self.assertEqual(prepared['mode'],'qualification');self.assertFalse(prepared['catalog_complete'])
        self.assertEqual(prepared['qualification_summary'],'Qualification: 2 ready / 2 unresolved')
        ledger=addon.read_json(installed['index_file']);self.assertEqual(len(ledger['items']),4)
        browse=addon.read_json(prepared['wardrobe_browse']);features=addon.read_json(prepared['feature_catalogue'])
        self.assertEqual([row['label']for row in browse['items']],['Invented coat'])
        self.assertEqual([row['label']for row in features['entries']],['Invented launcher'])
        self.assertFalse(features['catalog_complete']);self.assertFalse(browse['trainer_ready'])
        audit=addon.read_json(prepared['audit_weapon_ids']);self.assertEqual([row['key']for row in audit['items']],['0x00000015','0x00000016'])
        self.assertTrue(all(not row['compatible']for row in browse['items']))

    def test_bad_selectable_mapping_cannot_hide_in_qualification(self):
        installed=self.prepare();report=addon.read_json(installed['index_file'])
        for field,value in (('application_mapped',False),('label','Unknown clothing')):
            broken=copy.deepcopy(report);broken['items'][0][field]=value
            with self.assertRaises(ic.CatalogPreparationError):ic.validate_report(broken,title_sha256=report['title_sha256'],locale='en-US',allow_unresolved=True)

    def test_ordinary_context_and_request_flags_cannot_read_partial_as_complete(self):
        installed,prepared=self.projection();context=addon.read_json(prepared['context_file'])
        self.assertEqual(len(installation.query(dict(context,_index_build=True))['items']),1)
        for name in ('catalog_mode','qualification_session','disposable_data'):
            ordinary=dict(context);ordinary.pop(name)
            with self.assertRaises(ValueError):installation.query(ordinary)
        from wardrobe_broker import serve
        request=dict(id='invented',op='catalog',source='full_compatible_catalog',catalog_mode='qualification',qualification_session=True,disposable_data=True)
        ordinary={key:value for key,value in context.items()if key not in ('catalog_mode','qualification_session','disposable_data','catalog_index','catalog_index_fingerprint')}
        self.assertFalse(serve(request,ordinary,self.session)['ok'])

    def test_staging_and_binding_require_disposable_mode_without_census(self):
        installed,prepared=self.projection()
        selected=addon.stage_prepared_metadata(self.profile,prepared)
        self.assertEqual(selected['projectmandy_addon']['environment']['PROJECTMANDY_CATALOG_MODE'],'qualification')
        manifest=addon.read_json(self.session/'staging-manifest.private.json')
        self.assertFalse(manifest['prepared_metadata']['trainer_ready'])
        addon.validate_prepared_metadata(self.profile,self.home,manifest)
        with self.assertRaises(ValueError):addon.validate_prepared_metadata(dict(self.profile,catalog_mode='installation'),self.home,manifest)
        state=dict(catalog_preparation=prepared)
        bound,args=catalog_binding_mode(state,self.home);self.assertTrue(bound)
        self.assertEqual(args,['--prepared-audit',str(self.home/'weapon-audit-input.json')])
        with mock.patch.object(qualify.live,'TITLE_SHA256',installed['game_identity']['title_sha256']),mock.patch.object(qualify,'registered_weapons',side_effect=AssertionError('No discovery')):
            self.assertEqual(qualify.qualification_keys(None,None,audit=self.home/'weapon-audit-input.json',state=state),[21,22])
            from weapon_qualification import audit_catalogue
            audit_path,audit_catalog=audit_catalogue(state,self.home)
            self.assertEqual(audit_path,self.home/'weapon-audit-input.json')
            self.assertEqual([int(row['key'],0)for row in audit_catalog['entries']],[21,22])
            self.assertIsNone(audit_catalog['entries'][1]['label'])
        with self.assertRaises(qualify.live.Refusal):qualify.prepared_audit_keys(self.home/'weapon-audit-input.json',{})


if __name__=='__main__':unittest.main()
