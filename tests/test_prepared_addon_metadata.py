"""Synthetic-only staging and launch validation; never start a process."""
import copy,json,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pm_larp_addon as addon

class PreparedMetadataTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.session=self.root/'session';self.home=self.session/'shvi';self.home.mkdir(parents=True)
        self.game=self.root/'game';self.game.mkdir();(self.game/'game_scarlett_master.exe').write_bytes(b'invented executable')
        addon.write_json(self.session/'staging-manifest.private.json',{'no_old_identity_receipts':True})
        self.profile={'game':str(self.game),'projectmandy_addon':{'enabled':True,'session':str(self.session),'home':str(self.home),'environment':{}}}
        self.wardrobe=self.root/'wardrobe.json';self.features=self.root/'features.json'
        addon.write_json(self.wardrobe,{'schema':'ProjectMandy.PreparedWardrobe','version':1,'title_sha256':addon.sha256(self.game/'game_scarlett_master.exe'),'catalog_id':'invented-generation','status':'available','items':[]})
        addon.write_json(self.features,{'version':1,'build':1794606036,'entries':[]})
        self.prepared={'mode':'installation','installation':{'state':'ready','coverage_complete':True,'generation':'invented-generation'},'wardrobe_browse':str(self.wardrobe),'feature_catalogue':str(self.features)}
    def validate(self):return addon.validate_prepared_metadata(self.profile,self.home,addon.read_json(self.session/'staging-manifest.private.json'))
    def test_stage_once_reuse_without_rebuilding_or_old_authority(self):
        before=copy.deepcopy(self.profile);selected=addon.stage_prepared_metadata(self.profile,self.prepared)
        self.assertEqual(self.profile,before)
        self.assertEqual(selected['projectmandy_addon']['environment'],{'PROJECTMANDY_CATALOG_MODE':'installation','PROJECTMANDY_NATIVE_TRAINER':'0'})
        first=self.validate();mtime=(self.home/'wardrobe-prepared.json').stat().st_mtime_ns
        addon.stage_prepared_metadata(self.profile,self.prepared)
        self.assertEqual((self.home/'wardrobe-prepared.json').stat().st_mtime_ns,mtime)
        self.assertEqual(first['generation'],'invented-generation')
        self.assertFalse((self.home/'feature_qualification.json').exists())
    def test_old_native_setting_is_migrated_to_standalone_without_changing_catalogs(self):
        old=copy.deepcopy(self.profile);old['native_trainer']=True
        old['projectmandy_addon']['environment']['PROJECTMANDY_NATIVE_TRAINER']='1'
        staged=addon.stage_prepared_metadata(old,self.prepared)
        self.assertFalse(staged['native_trainer'])
        self.assertEqual(staged['projectmandy_addon']['environment']['PROJECTMANDY_NATIVE_TRAINER'],'0')
        self.assertTrue(self.validate()['coverage_complete'])
        self.assertTrue(old['native_trainer'])

    def test_incomplete_or_wrong_title_never_stages(self):
        for field,value in (('state','blocked'),('coverage_complete',False),('generation','')):
            prepared=copy.deepcopy(self.prepared);prepared['installation'][field]=value
            with self.subTest(field=field),self.assertRaises(ValueError):addon.stage_prepared_metadata(self.profile,prepared)
        doc=addon.read_json(self.wardrobe);doc['title_sha256']='0'*64;addon.write_json(self.wardrobe,doc)
        with self.assertRaisesRegex(ValueError,'identity'):addon.stage_prepared_metadata(self.profile,self.prepared)
        self.assertFalse((self.home/'wardrobe-prepared.json').exists())
    def test_changed_files_or_installation_rejected_after_preparation(self):
        addon.stage_prepared_metadata(self.profile,self.prepared)
        target=self.home/'feature_catalogue.json';original=target.read_bytes();target.write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError,'changed'):self.validate()
        target.write_bytes(original);(self.game/'game_scarlett_master.exe').write_bytes(b'other executable')
        with self.assertRaisesRegex(ValueError,'another installed'):self.validate()
    def test_other_generation_and_escaped_path_rejected(self):
        addon.stage_prepared_metadata(self.profile,self.prepared)
        self.features.write_bytes(b'other generation')
        with self.assertRaises(ValueError):addon.stage_prepared_metadata(self.profile,self.prepared)
        manifest=addon.read_json(self.session/'staging-manifest.private.json')
        manifest['prepared_metadata']['files']['wardrobe_browse']['path']=str(self.wardrobe)
        with self.assertRaisesRegex(ValueError,'identity'):addon.validate_prepared_metadata(self.profile,self.home,manifest)
    def test_read_only_plan_requires_staged_both_files(self):
        with self.assertRaisesRegex(ValueError,'before playable'):self.validate()
        addon.stage_prepared_metadata(self.profile,self.prepared)
        manifest=addon.read_json(self.session/'staging-manifest.private.json');del manifest['prepared_metadata']['files']['feature_catalogue']
        with self.assertRaisesRegex(ValueError,'both display'):addon.validate_prepared_metadata(self.profile,self.home,manifest)
    def test_explicit_legacy_rollback_keeps_its_protocol(self):
        legacy=addon.stage_prepared_metadata(self.profile,{'mode':'legacy'})
        self.assertEqual(legacy['projectmandy_addon']['environment']['PROJECTMANDY_NATIVE_TRAINER'],'0')
        standalone=addon.stage_prepared_metadata(dict(self.profile,native_trainer=False),self.prepared)
        self.assertFalse(standalone['native_trainer'])

    def test_verified_empty_is_only_a_partial_unavailable_domain(self):
        value={'status':'verified_empty','items':[],'total_items':0,'caps':{'browse':False},
               'trainer_ready':False,'coverage_complete':False}
        self.assertTrue(addon.wardrobe_display_status(value,partial=True))
        self.assertFalse(addon.wardrobe_display_status(value,partial=False))
        for key,bad in (('items',[{'id':'invented'}]),('total_items',1),('trainer_ready',True),
                        ('coverage_complete',True),('caps',{'browse':True})):
            with self.subTest(key=key):self.assertFalse(addon.wardrobe_display_status(dict(value,**{key:bad}),partial=True))

class GeneratedModelTests(PreparedMetadataTests):
    def setUp(self):
        super().setUp()
        from projectmandy_catalog.model_names import model_key
        from projectmandy_catalog.ped_models import name_key
        name='invented_actor';key=model_key(name)
        self.model={'model_key':hex(key),'name32':hex(name_key(name)),
            'registered':True,'model_type':6,'definition_sources':[{'archive':'invented.rpf','entry':2}],
            'name_candidates':[{'internal_name':name,'source':{'archive':'invented.rpf','entry':3}}],
            'disposition':'resolved','blockers':[]}
        self.ledger=self.root/'installed-ledger.json'
        self.prepared['disposition_ledger']=str(self.ledger)
        self.document={'schema':'ProjectMandy.InstallationCatalog','version':1,'title_sha256':addon.sha256(self.game/'game_scarlett_master.exe'),
            'generation':'invented-generation','coverage_report':{'ped_model_ledger':{
                'schema':'ProjectMandy.PedModelLedger','version':1,'items':[self.model]}}}
        self.publish()
    def publish(self):addon.write_json(self.ledger,self.document)
    def test_named_projection_staged_once_and_rechecked(self):
        addon.stage_prepared_metadata(self.profile,self.prepared)
        path=self.home/'user_models.json';doc=addon.read_json(path)
        self.assertEqual(doc['models'][0]['label'],'Invented Actor')
        self.assertEqual(doc['models'][0]['category'],'Other models')
        self.assertNotIn('spawn_blocked_reason',doc['models'][0])
        stamp=path.stat().st_mtime_ns
        addon.stage_prepared_metadata(self.profile,self.prepared)
        self.assertEqual(path.stat().st_mtime_ns,stamp)
        self.assertIn('user_models',self.validate()['files'])
        path.write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError,'changed'):self.validate()
    def test_explicit_user_override_wins(self):
        user={'schema':'ProjectMandy.UserModels','version':1,'models':[{'kind':'ped','name':'user_actor','label':'User choice'}]}
        addon.write_json(self.home/'user_models.json',user)
        addon.stage_prepared_metadata(self.profile,self.prepared)
        self.assertEqual(addon.read_json(self.home/'user_models.json'),user)
        self.assertNotIn('user_models',self.validate()['files'])
    def test_name32_does_not_gate_an_exact_full64_display_candidate(self):
        self.model['name32']='0x1';self.publish()
        addon.stage_prepared_metadata(self.profile,self.prepared)
        self.assertTrue((self.home/'user_models.json').exists())
        coverage=addon.read_json(self.home/'model-name-coverage.private.json')
        self.assertEqual(coverage['named'],1)
        self.assertFalse(coverage['items'][0]['name32_contract_verified'])
        self.assertFalse(coverage['playability_verified'])
    def test_negative_qualification_preserved(self):
        self.model.update(disposition='unresolved',blockers=['Definition unresolved'],spawn_blocked_reason='Missing movement component',player_substitution_verified=False)
        self.publish();addon.stage_prepared_metadata(self.profile,self.prepared)
        row=addon.read_json(self.home/'user_models.json')['models'][0]
        self.assertIn('Definition unresolved',row['spawn_blocked_reason'])
        self.assertIn('Missing movement component',row['spawn_blocked_reason'])
        self.assertIn('explicitly rejected',row['spawn_blocked_reason'])
    def test_species_requires_verified_installed_metadata(self):
        self.model.update(species_label='Invented Species',species_kind='animal',species_verified=False)
        self.publish();models,_=addon.prepared_user_models(self.prepared,title=self.document['title_sha256'],generation='invented-generation')
        self.assertEqual(models['models'][0]['category'],'Other models')
        self.model['species_verified']=True;self.publish()
        models,_=addon.prepared_user_models(self.prepared,title=self.document['title_sha256'],generation='invented-generation')
        self.assertEqual(models['models'][0]['category'],'Other models') # A bare label is not a verified species source.
        from projectmandy_catalog.ped_models import name_key
        self.model.update(species_name='SPECIES_INVENTED_BIRD',species_key=hex(name_key('SPECIES_INVENTED_BIRD')),
            species_sources=[{'archive':'invented.rpf','entry':4,'field':'SpeciesName'}])
        self.publish();models,_=addon.prepared_user_models(self.prepared,title=self.document['title_sha256'],generation='invented-generation')
        self.assertEqual(models['models'][0]['category'],'Animals / Birds')
    def test_wrong_title_generation_and_repeated_identity_rejected(self):
        for field in ('generation','title_sha256'):
            old=self.document[field];self.document[field]='other';self.publish()
            with self.subTest(field=field),self.assertRaisesRegex(ValueError,'identity'):addon.stage_prepared_metadata(self.profile,self.prepared)
            self.document[field]=old
        self.document['coverage_report']['ped_model_ledger']['items'].append(copy.deepcopy(self.model));self.publish()
        with self.assertRaisesRegex(ValueError,'repeats'):addon.stage_prepared_metadata(self.profile,self.prepared)

if __name__=='__main__':unittest.main()
