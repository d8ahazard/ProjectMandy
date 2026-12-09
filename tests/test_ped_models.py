from pathlib import Path
import sys,unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.ped_models import collect,resolve,name_key,species_references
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
if __name__=='__main__':unittest.main()
