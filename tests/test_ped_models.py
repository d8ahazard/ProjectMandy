from pathlib import Path
import sys,unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.ped_models import collect,resolve,name_key,species_references,browser_projection
from projectmandy_catalog.model_names import model_key,xml_references
class PedModels(unittest.TestCase):
 def fixture(self):
  name='invented_actor';key=model_key(name);alias=name_key(name)
  d={'root':{'_struct':'00000000eb66d086','e91fa78e':f'{key:016x}','acec22be':alias,'fb5833a9':alias}}
  return name,key,alias,collect(d,{'archive':'invented.rpf','entry':'4'})
 def test_exact_relationship_and_no_eligibility_claim(self):
  name,key,alias,defs=self.fixture();refs=xml_references(f'<Invented><ModelName>{name}</ModelName></Invented>'.encode(),{'archive':'invented.rpf','entry':'9'})
  result=resolve(defs,[{'key':hex(key),'model_type':6,'name32':hex(alias)}],refs)
  self.assertEqual(result['counts'],dict(discovered=1,resolved=0,unresolved=1));self.assertNotIn('internal_name',result['items'][0]);self.assertTrue(result['items'][0]['name_candidates']);self.assertFalse(result['mutation_authority']);self.assertFalse(result['installation_complete'])
 def test_complete_unresolved_union(self):
  name,key,alias,defs=self.fixture();r=resolve(defs,[{'key':hex(key+1),'model_type':6,'name32':hex(alias)}]);self.assertEqual(r['counts']['unresolved'],2)
  self.assertTrue(all('internal_name'not in x for x in r['items']))
 def test_conflicting_aliases_are_retained(self):
  name,key,alias,defs=self.fixture();r=resolve(defs+[dict(defs[0],model_name32=hex(alias+1))],[{'key':hex(key),'model_type':6,'name32':hex(alias)}]);self.assertIn('Installed ped definitions disagree about Name or ModelName',r['items'][0]['blockers'])
 def test_other_schemas_and_widths(self):
  self.assertEqual(collect({'root':{'_struct':'00000000','e91fa78e':'0123456789abcdef'}},{}),[])
  with self.assertRaises(ValueError):collect({'root':{'_struct':'eb66d086','e91fa78e':'0x10000000000000000','acec22be':1,'fb5833a9':1}}, {})
  name,key,alias,defs=self.fixture()
  with self.assertRaises(ValueError):resolve(defs,[{'key':hex(key),'model_type':5,'name32':hex(alias)}])
 def test_exact_species_is_not_a_model_name_or_playability(self):
  name,key,alias,defs=self.fixture();species='SPECIES_INVENTED_CREATURE';species_key=name_key(species)
  defs[0]['species_key']=hex(species_key)
  sources=species_references(f'<CAnimalAnimationContexts><SpeciesName>{species}</SpeciesName></CAnimalAnimationContexts>'.encode(),{'archive':'invented.rpf','entry':'10'})
  seen={'key':hex(key),'model_type':6,'name32':hex(alias),'species_key':hex(species_key),'species_predicate_verified':True}
  item=resolve(defs,[seen],species_names=sources)['items'][0]
  self.assertEqual(item['species_name'],species);self.assertEqual(item['species_label'],'Invented Creature');self.assertEqual(item['species_kind'],'animal');self.assertTrue(item['species_verified'])
  self.assertEqual(item['disposition'],'unresolved');self.assertNotIn('internal_name',item);self.assertNotIn('player_substitution_verified',item)
 def test_species_requires_actual_qualified_snapshot(self):
  name,key,alias,defs=self.fixture();defs[0]['species_key']='0x1234'
  for extra in ({},{'species_key':'0x1234'},{'species_key':'0x1235','species_predicate_verified':True}):
   item=resolve(defs,[dict(key=hex(key),model_type=6,name32=hex(alias),**extra)])['items'][0]
   self.assertFalse(item['species_verified']);self.assertNotIn('species_kind',item)
  conflict=dict(defs[0],species_key='0x2345');item=resolve(defs+[conflict],[])['items'][0]
  self.assertIn('species_blocker',item)
 def test_species_xml_rejects_unproved_or_hostile_inputs(self):
  self.assertEqual(species_references(b'<Other><SpeciesName>SPECIES_INVENTED</SpeciesName></Other>',{}),[])
  for xml in (b'<!DOCTYPE x><CAnimalAnimationContexts/>',b'<CAnimalAnimationContexts><SpeciesName>unknown name</SpeciesName></CAnimalAnimationContexts>'):
   with self.assertRaises(ValueError):species_references(xml,{})
  with self.assertRaises(ValueError):resolve([],[],species_names=[dict(species_key='0x1234',internal_name='SPECIES_INVENTED',source={'field':'SpeciesName'})])
 def test_collector_retains_species_definition(self):
  doc={'root':{'_struct':'eb66d086','e91fa78e':'0x123456789abcdef0','acec22be':1,'fb5833a9':1,'3295e70b':0}}
  row=collect(doc,{'archive':'invented.rpf','entry':1})[0]
  self.assertEqual(row['species_key'],'0x00000000');self.assertEqual(row['source']['species_field'],'3295e70b')
  doc['root']['3295e70b']=True
  with self.assertRaises(ValueError):collect(doc,{})

 def browser_item(self,*,model='invented_model_one'):
  key=model_key(model);species='SPECIES_INVENTED_BIRD'
  return dict(model_key=hex(key),model_type=6,registered=True,name32='0x1',
   definition_sources=[dict(archive='invented.rpf',entry=4)],disposition='unresolved',
   blockers=['No exact installed ModelName string'],species_verified=True,species_kind='animal',
   species_key=hex(name_key(species)),species_name=species,
   species_sources=[dict(archive='invented.rpf',entry=6,field='SpeciesName')])
 def project(self,items):return browser_projection(dict(schema='ProjectMandy.PedModelLedger',version=1,items=items))
 def test_species_projection_labels_models_without_claiming_original_name(self):
  item=self.browser_item();models,coverage=self.project([item]);row=models['models'][0]
  self.assertEqual(row['label'],'Invented Bird');self.assertIn('Species models (experimental) / Birds',row['category'])
  self.assertFalse(coverage['items'][0]['model_name_resolved']);self.assertEqual(coverage['named'],0)
  self.assertEqual(coverage['species_labelled'],1);self.assertEqual(coverage['selectable_candidates'],1)
  self.assertEqual(item['disposition'],'unresolved');self.assertNotIn('spawn_blocked_reason',row)
  self.assertFalse(coverage['mutation_authority']);self.assertFalse(coverage['playability_verified'])
 def test_species_variants_are_stable_and_not_fabricated_color_or_sex(self):
  a=self.browser_item();b=self.browser_item(model='invented_model_two')
  models,_=self.project([b,a]);again,_=self.project([a,b])
  self.assertEqual(models,again)
  self.assertEqual({r['variant_label']for r in models['models']},{'Model variant 1','Model variant 2'})
  self.assertEqual(len({r['key']for r in models['models']}),2)
 def test_type_definition_registration_and_species_proof_remain_required(self):
  for field,value in [('registered',False),('model_type',5),('definition_sources',[]),
    ('species_verified',False),('species_kind','human_predicate'),('species_sources',[])]:
   item=self.browser_item();item[field]=value
   with self.subTest(field=field):self.assertEqual(self.project([item])[0]['models'],[])
  item=self.browser_item();item['species_key']='0x1234'
  with self.assertRaises(ValueError):self.project([item])
 def test_explicit_rejection_and_independent_metadata_blockers_are_preserved(self):
  item=self.browser_item();item.update(player_substitution_verified=False,spawn_blocked_reason='Observed missing component')
  item['blockers'].append('Installed ped definitions disagree about Name or ModelName')
  models,cov=self.project([item]);reason=models['models'][0]['spawn_blocked_reason']
  self.assertIn('explicitly rejected',reason);self.assertIn('Observed missing component',reason);self.assertIn('disagree',reason)
  self.assertEqual(cov['selectable_candidates'],0)
 def test_exact_full64_name_keeps_taxonomy_without_resolving_name32(self):
  item=self.browser_item(model='crb_eagle_example_M_00')
  item['name_candidates']=[dict(internal_name='crb_eagle_example_M_00',source=dict(archive='invented.rpf',entry=9))]
  models,cov=self.project([item]);self.assertIn('Animals / Birds',models['models'][0]['category'])
  self.assertTrue(cov['items'][0]['model_name_resolved']);self.assertFalse(cov['items'][0]['name32_contract_verified'])
  self.assertEqual(cov['named'],1)
  item['name_candidates'][0]['internal_name']='different_model'
  with self.assertRaises(ValueError):self.project([item])
 def test_browser_does_not_admit_hash_only_rows_or_repeated_identity(self):
  item=self.browser_item();item.pop('species_name')
  self.assertEqual(self.project([item])[0]['models'],[])
  with self.assertRaisesRegex(ValueError,'repeats'):self.project([self.browser_item(),self.browser_item()])
 def test_bundled_facts_require_both_hashes_but_do_not_claim_name32_serializer(self):
  item=self.browser_item();name='invented_model_one'
  ref=dict(kind='ped',model_key=item['model_key'],name32=hex(name_key(name)),internal_name=name)
  ledger=dict(schema='ProjectMandy.PedModelLedger',version=1,items=[item])
  models,cov=browser_projection(ledger,[ref]);self.assertEqual(len(models['models']),1)
  self.assertTrue(cov['items'][0]['model_name_resolved']);self.assertFalse(cov['items'][0]['name32_contract_verified'])
  self.assertFalse(cov['items'][0]['bundled_name32_alias_agrees'])
  self.assertEqual(cov['items'][0]['name_sources'][0]['kind'],'bundled_factual_metadata')
  for field,value in [('model_key',hex(model_key('another_model'))),('name32','0x3'),('kind','vehicle')]:
   bad=dict(ref);bad[field]=value
   with self.subTest(field=field),self.assertRaises(ValueError):browser_projection(ledger,[bad])
 def test_bundled_facts_cannot_admit_unregistered_or_rejected_models(self):
  item=self.browser_item();name='invented_model_one'
  ref=dict(kind='ped',model_key=item['model_key'],name32=hex(name_key(name)),internal_name=name,
   spawn_blocked_reason='Confirmed incompatible model')
  ledger=dict(schema='ProjectMandy.PedModelLedger',version=1,items=[item])
  models,cov=browser_projection(ledger,[ref]);self.assertEqual(cov['selectable_candidates'],0)
  self.assertEqual(models['models'][0]['spawn_blocked_reason'],'Confirmed incompatible model')
  item['registered']=False;self.assertEqual(browser_projection(ledger,[ref])[0]['models'],[])
if __name__=='__main__':unittest.main()
