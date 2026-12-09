import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.ped_names import browser,table_references,animal_display,enrich_user_models
from projectmandy_catalog.model_names import model_key
from projectmandy_catalog.ped_models import name_key
class PedNames(unittest.TestCase):
 def fixture(self):
  name='invented_actor';key=model_key(name);alias=name_key(name)
  source=f'inline constexpr ModelName kPedModels[] = {{\n{{0x{alias:08X}u, 0x{key:016X}ull, "{name}", nullptr, "invented"}},\n}};'
  ledger=dict(schema='ProjectMandy.PedModelLedger',version=1,items=[dict(model_key=hex(key),model_type=6,name32=hex(alias),registered=True,definition_sources=[dict(archive='invented')])])
  return name,key,alias,source,ledger
 def test_exact_join_is_display_only(self):
  name,key,alias,text,ledger=self.fixture();refs=table_references(text,dict(path='optional-local.txt'));models,report=browser(ledger,refs)
  self.assertEqual(len(models['models']),1);self.assertEqual(models['models'][0]['key'],f'0x{key:016X}');self.assertEqual(models['models'][0]['label'],'Invented Actor');self.assertEqual(report['unresolved'],0);self.assertFalse(report['mutation_authority']);self.assertFalse(report['playability_verified'])
 def test_bad_hash_and_duplicate_are_rejected(self):
  name,key,alias,text,ledger=self.fixture()
  with self.assertRaises(ValueError):table_references(text.replace(f'0x{key:016X}',f'0x{key+1:016X}'),{})
  row=text.split('\n')[1]
  with self.assertRaises(ValueError):table_references(text.replace(row,row+'\n'+row),{})
  with self.assertRaises(ValueError):table_references('arbitrary words are not model definitions',{})
 def test_missing_registered_definition_or_alias_remains_accounted(self):
  name,key,alias,text,ledger=self.fixture();refs=table_references(text,{})
  for field,value in [('registered',False),('model_type',5),('definition_sources',[]),('name32',hex(alias+1))]:
   changed={**ledger,'items':[{**ledger['items'][0],field:value}]};models,report=browser(changed,refs);self.assertEqual(len(models['models']),0);self.assertEqual(report['unresolved'],1)
 def test_species_category_does_not_assert_live_fit(self):
  name,key,alias,text,ledger=self.fixture();ledger['items'][0]['species_name']='SPECIES_INVENTED';models,report=browser(ledger,table_references(text,{}));self.assertEqual(models['models'][0]['category'],'Animals / Special creatures');self.assertFalse(report['playability_verified'])
 def test_whole_tokens_avoid_catfish_and_dolphinfish_false_categories(self):
  self.assertEqual(animal_display('Crf_Catfish_Invented_M_00')['category'],'Animals / Fish / Other fish')
  self.assertEqual(animal_display('Crf_Dolphinfish_Invented_M_00','SPECIES_DOLPHIN')['category'],'Animals / Fish / Other fish')
  self.assertEqual(animal_display('Crm_Dolphin_Invented_F_01')['category'],'Animals / Mammals / Marine mammals')
  self.assertEqual(animal_display('Crm_Cat_Invented_F_00')['category'],'Animals / Mammals / Cats')
 def test_taxa_and_exact_suffix_metadata(self):
  for token,category in [('Snake','Reptiles / Snakes'),('Shark','Fish / Sharks'),('Iguana','Reptiles / Lizards'),('Frog','Amphibians'),('Crab','Invertebrates / Crustaceans'),('Fly','Insects'),('Eagle','Birds'),('Raccoon','Mammals / Other mammals')]:
   with self.subTest(token=token):self.assertEqual(animal_display('Crm_'+token+'_Invented_M_00')['category'],'Animals / '+category)
  row=animal_display('Crm_Dog_InventedBreed_F_02');self.assertEqual(row['label'],'Invented Breed (Female; Variant 02)');self.assertEqual(row['sex_token'],'F');self.assertEqual(row['variant_token'],'02')
 def test_common_compound_breeds_and_stray_display(self):
  for kind,breed,wanted in [('Dog','Retrieverlabrador','Labrador Retriever'),('Dog','Bulldogfrench','French Bulldog'),('Dog','Shepherdgerman','German Shepherd'),('Cat','Shorthairamerican','American Shorthair'),('Eagle','Bald','Bald Eagle')]:
   self.assertTrue(animal_display('Crm_'+kind+'_'+breed+'_M_00')['label'].startswith(wanted+' ('),wanted)
  row=animal_display('Crm_Dog_Retrieverlabradorstray_F_01');self.assertTrue(row['label'].startswith('Labrador Retriever (Stray; Female'));self.assertTrue(row['stray_token'])
 def test_exact_animal_family_groups_sex_and_stray_without_merging_breeds(self):
  male=animal_display('Crm_Dog_Retrieverlabrador_M_00');female=animal_display('Crm_Dog_Retrieverlabradorstray_F_01')
  self.assertEqual(male['family_id'],female['family_id']);self.assertEqual(male['family_label'],'Labrador Retriever')
  self.assertEqual(male['variant_label'],'Male');self.assertEqual(female['variant_label'],'Stray / Female / Variant 01')
  self.assertNotEqual(male['family_id'],animal_display('Crm_Dog_Shepherdgerman_M_00')['family_id'])
  self.assertEqual(animal_display('Crb_Eagle_Bald_M_00')['family_label'],'Bald Eagle')
  self.assertNotIn('family_id',animal_display('invented_human'))
 def test_preparation_upgrades_only_exact_original_name_rows(self):
  name='crm_dog_inventedbreed_m_00';key=model_key(name);row=dict(kind='ped',key=hex(key),label='Crm Dog Inventedbreed M 00',category='Animals')
  upgraded=enrich_user_models(dict(models=[row]))['models'][0]
  self.assertEqual(upgraded['key'],row['key']);self.assertEqual(upgraded['family_id'],'crm_dog_inventedbreed')
  self.assertEqual(row['label'],'Crm Dog Inventedbreed M 00')
  mismatch=dict(row,key=hex(key+1));self.assertEqual(enrich_user_models(dict(models=[mismatch]))['models'][0],mismatch)
  missing=dict(row,label='Unidentified model '+hex(key));self.assertEqual(enrich_user_models(dict(models=[missing]))['models'][0],missing)
 def test_unknown_prefix_does_not_invent_taxonomy_or_human_surnames(self):
  self.assertEqual(animal_display('Crm_Imaginary_Invented_M_00')['category'],'Animals / Special creatures')
  self.assertEqual(animal_display('human_fox_actor')['category'],'Other models')
  self.assertEqual(animal_display('human_fox_actor','SPECIES_HUMAN')['category'],'Other models')
 def test_unidentified_is_opt_in_and_still_requires_registered_ped_definition(self):
  name,key,alias,text,ledger=self.fixture();self.assertFalse(browser(ledger,[])[0]['models'])
  models,report=browser(ledger,[],include_unresolved=True);self.assertEqual(models['models'][0]['category'],'Unidentified models (experimental)');self.assertIn(f'0x{key:016X}',models['models'][0]['label']);self.assertEqual(report['named'],0);self.assertEqual(report['unresolved'],1);self.assertFalse(report['playability_verified'])
  for field,value in [('registered',False),('model_type',5),('definition_sources',[])]:
   changed={**ledger,'items':[{**ledger['items'][0],field:value}]};self.assertFalse(browser(changed,[],include_unresolved=True)[0]['models'])
 def test_prepared_families_migrate_only_with_matching_full_identity(self):
  name='crb_eagle_bald_m_00';row=dict(kind='ped',key=hex(model_key(name)),label='Bald Eagle (Male; Variant 00)',category='Animals / Birds',family_id='crb_eagle_bald',family_label='Bald Eagle',variant_label='Male')
  first=enrich_user_models(dict(models=[row]));self.assertEqual(first['models'][0]['key'],row['key']);self.assertEqual(first,enrich_user_models(first))
  cat='crm_cat_feral_m_00';r=dict(row,key=hex(model_key(cat)),label='Feral (Male; Variant 00)',category='Animals / Cats',family_id='crm_cat_feral',family_label='Feral')
  fresh=enrich_user_models(dict(models=[r]))['models'][0];self.assertEqual(fresh['category'],'Animals / Mammals / Cats');self.assertEqual(fresh['family_label'],'Feral Cat')
  bad=dict(r,key=hex(model_key(cat)+1));self.assertEqual(enrich_user_models(dict(models=[bad]))['models'][0],bad)
 def test_ordinary_compounds_and_geographic_modifiers(self):
  for noun,descriptor,label in [('Parrot','Macawblueyellow','Blue and Yellow Macaw'),('Heron','Bluegreat','Great Blue Heron'),('Hawk','Tailedredeastern','Eastern Red Tailed Hawk'),('Snake','Pythonburmese','Burmese Python'),('Snake','Rattlediamondbackeastern','Eastern Diamondback Rattlesnake'),('Ray','Eaglespotted','Spotted Eagle Ray'),('Dog','Malinoisbelgian','Belgian Malinois'),('Otter','Riveramericannorth','North American River Otter')]:
   with self.subTest(noun=noun,descriptor=descriptor):self.assertEqual(animal_display('Crm_'+noun+'_'+descriptor+'_M_00')['family_label'],label)
if __name__=='__main__':unittest.main()
