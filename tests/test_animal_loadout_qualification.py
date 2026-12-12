import sys,struct,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from animal_loadout_qualification import installed_loadout,registered_loadout,_hash,model_loadouts
class Reader:
 def __init__(self):
  self.mem={};self.put(0xaa552a8,struct.pack('<QH',0x1000,1));self.put(0x1000,struct.pack('<IIQH6x',5,0,0x2000,1));self.put(0x2000,struct.pack('<Q',0x3000))
 def put(self,a,b):self.mem.update({a+i:v for i,v in enumerate(b)})
 def read(self,a,n):return bytes(self.mem[a+i]for i in range(n))
class Tests(unittest.TestCase):
 def test_registered(self):
  r=Reader();self.assertTrue(registered_loadout(r,0,5,1)['registered'])
  with self.assertRaises(ValueError):registered_loadout(r,0,6,1)
  with self.assertRaises(ValueError):registered_loadout(r,0,5,2)
 def test_transient_model_snapshot_retry(self):
  from animal_loadout_qualification import stable_model_links
  calls=[];delays=[]
  def collect():
   calls.append(1)
   if len(calls)<3:raise ValueError('Prepared model bucket changed')
   return ['invented mapping']
  self.assertEqual(stable_model_links(collect,sleep=delays.append),['invented mapping'])
  self.assertEqual(delays,[.5,1]);self.assertEqual(len(calls),3)
  calls.clear()
  def bad():calls.append(1);raise ValueError('Registered model fallback loadout differs from installed definition')
  with self.assertRaisesRegex(ValueError,'fallback'):stable_model_links(bad,sleep=delays.append)
  self.assertEqual(len(calls),1)
  calls.clear()
  def changing():calls.append(1);raise ValueError('Prepared model bucket changed')
  with self.assertRaisesRegex(ValueError,'bucket'):stable_model_links(changing,sleep=lambda _:None)
  self.assertEqual(len(calls),4)

 def test_mapping(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp)/'invented.xml';p.write_text('<CPedInventoryLoadOutManager><LoadOuts><Item><Name>InventedSet</Name><Items><Item type="CLoadOutWeapon"><WeaponSpec>InventedClaw</WeaponSpec></Item></Items></Item></LoadOuts></CPedInventoryLoadOutManager>')
   d=installed_loadout(p,'inventedset');self.assertEqual(d['loadout_key'],_hash('InventedSet'));self.assertEqual(d['weapon_key'],_hash('inventedclaw'))
   with self.assertRaises(ValueError):installed_loadout(p,'other')
 def test_exact_model_source(self):
  import json
  with tempfile.TemporaryDirectory() as tmp:
   base=Path(tmp);xml=base/'loadout.xml';typed=base/'models.json';psin=base/'source.psin'
   xml.write_text('<CPedInventoryLoadOutManager><LoadOuts><Item><Name>InventedSet</Name><Items><Item type="CLoadOutWeapon"><WeaponSpec>InventedClaw</WeaponSpec></Item></Items></Item></LoadOuts></CPedInventoryLoadOutManager>')
   typed.write_text(json.dumps({'objects':{'eb66d086':[{'e91fa78e':'0000000000000001','feedbeef':_hash('InventedSet')}]}}))
   head=struct.pack('<QII8sIHH',0xeb66d086,0,0,b'\xaa'*8,0x180,0,1)
   member=struct.pack('<IIBBHI',0xfeedbeef,0xf0,0x4a,0,0,0);body=head+member
   psin.write_bytes(b'PSIN'+struct.pack('>I',8)+b'LSCH'+struct.pack('>I',len(body)+8)+body)
   mapped=model_loadouts(typed,psin,xml);self.assertEqual(mapped[1]['weapon_key'],_hash('InventedClaw'));self.assertEqual(mapped[1]['source_offset'],0xf0)
   # A similar value under another field cannot substitute for the initializer's source.
   typed.write_text(json.dumps({'objects':{'eb66d086':[{'e91fa78e':'0000000000000001','deadcafe':_hash('InventedSet')}]}}))
   self.assertEqual(model_loadouts(typed,psin,xml),{})

 def test_optional_launcher_inputs(self):
  import json
  from start_feature_qualifier import animal_loadout_flags
  with tempfile.TemporaryDirectory() as tmp:
   home=Path(tmp);self.assertEqual(animal_loadout_flags(home),[])
   source=home/'source';source.write_text('invented')
   paths={key:str(source.resolve()) for key in ('models','psin','xml')}
   config=home/'animal_loadout_inputs.json';config.write_text(json.dumps(paths))
   flags=animal_loadout_flags(home);self.assertEqual(flags[::2],['--animal-loadout-models','--animal-loadout-psin','--animal-loadout-xml'])
   paths['xml']='relative.xml';config.write_text(json.dumps(paths))
   with self.assertRaises(RuntimeError):animal_loadout_flags(home)
 def test_only_known_models_and_shared_registry_cache(self):
  from unittest.mock import patch
  import animal_loadout_qualification as module
  import feature_vehicle_registry as models
  import ped_model_metadata as peds
  r=Reader();pool=bytearray(48);struct.pack_into('<QII',pool,0,0x2000,8,2);struct.pack_into('<Q',pool,40,0x2200);r.put(0x76d5c98,pool)
  header=bytearray(88);struct.pack_into('<I',header,4,1);struct.pack_into('<I',header,12,2);struct.pack_into('<Q',header,16,0x1000);struct.pack_into('<Q',header,32,0x1100);r.put(0x76d5cd0,header)
  r.put(0x1000,struct.pack('<QQ',1,2));r.put(0x1100,struct.pack('<II',0,1));r.put(0x2000,struct.pack('<QQ',0x3000,0x4000));r.put(0x2200,b'\x03')
  mappings={}
  for key,pointer in ((1,0x3000),(2,0x4000)):
   data=bytearray(0x208);struct.pack_into('<Q',data,0,key);data[0x39]=6;struct.pack_into('<I',data,0xe0,5);struct.pack_into('<I',data,0x204,0x12345678);r.put(pointer+0x60,data)
   mappings[key]={'model_key':hex(key),'loadout_key':5,'weapon_key':7,'item_count':1}
  with patch.object(models,'validate_model_profile'),patch.object(peds,'validate_species_profile'),patch.object(module,'model_loadouts',return_value=mappings),patch.object(module,'registered_loadout',return_value={'registered':True})as proof:
   rows=module.collect_model_loadouts(r,0,None,None,None)
  self.assertEqual(len(rows),2);self.assertEqual(proof.call_count,2) # One distinct collection plus one final recheck.
 def test_registered_fallback_joins_exact_xml_and_excludes_humans(self):
  from unittest.mock import patch
  import animal_loadout_qualification as module
  import feature_vehicle_registry as models
  with tempfile.TemporaryDirectory()as tmp:
   source=Path(tmp)/'installed.xml';source.write_text('<CPedInventoryLoadOutManager><LoadOuts><Item><Name>InventedSet</Name><Items><Item type="CLoadOutWeapon"><WeaponSpec>InventedClaw</WeaponSpec></Item></Items></Item></LoadOuts></CPedInventoryLoadOutManager>')
   r=Reader();pool=bytearray(48);struct.pack_into('<QII',pool,0,0x2000,8,2);struct.pack_into('<Q',pool,40,0x2200);r.put(0x76d5c98,pool);r.put(0x2000,struct.pack('<QQ',0x3000,0x4000));r.put(0x2200,b'\x03')
   rows=[]
   for key,pointer,species in ((1,0x3000,0x11223344),(2,0x4000,0xf6a70676)):
    data=bytearray(0x208);struct.pack_into('<Q',data,0,key);data[0x39]=6;struct.pack_into('<I',data,0xe0,_hash('InventedSet'));struct.pack_into('<I',data,0x204,species);r.put(pointer+0x60,data);rows.append(dict(key=hex(key),token=hex(key-1),model_type=6))
   with patch.object(models,'model_census',return_value={'rows':rows}):mapped=module.registered_model_mappings(r,0,source)
   self.assertEqual(set(mapped),{1});self.assertEqual(mapped[1]['weapon_key'],_hash('InventedClaw'));self.assertEqual(mapped[1]['source_kind'],'qualified_registered_model_fallback')
   source.write_text('<!DOCTYPE bad [<!ENTITY a "bad">]><CPedInventoryLoadOutManager/>')
   with self.assertRaises(ValueError):module.registered_model_mappings(r,0,source)
 def test_prepared_source_marker_is_private_and_hash_checked(self):
  import hashlib,json
  import animal_loadout_qualification as module
  from start_feature_qualifier import animal_loadout_flags
  import appearance_live_probe as live
  with tempfile.TemporaryDirectory()as tmp:
   root=Path(tmp);generation=root/'generation';metadata=generation/'metadata';metadata.mkdir(parents=True);home=root/'home';home.mkdir()
   source=metadata/'common-1.xml';source.write_text('<CPedInventoryLoadOutManager><LoadOuts/></CPedInventoryLoadOutManager>')
   (generation/'archive-inventory.private.json').write_text(json.dumps([dict(archive='common.rpf',entry='1',kind='xml',payload=source.name)]))
   prepared=dict(installation=dict(index_file=str(generation/'catalog.private.json'),game_identity=dict(title_sha256=live.TITLE_SHA256)))
   marker=module.stage_installed_source(prepared,home);self.assertEqual(marker['state'],'ready');self.assertEqual(animal_loadout_flags(home),['--animal-loadout-xml',str(source),'--animal-model-index',str(home/'user_models.json')])
   source.write_text('changed')
   with self.assertRaises(RuntimeError):animal_loadout_flags(home)
   self.assertEqual(module.stage_installed_source({},home)['state'],'unavailable');self.assertEqual(animal_loadout_flags(home),[])
 def test_prepared_keys_use_exact_buckets_without_whole_pool_census(self):
  import animal_loadout_qualification as module
  r=Reader();header=bytearray(88);struct.pack_into('<I',header,4,1);struct.pack_into('<I',header,12,2);struct.pack_into('<Q',header,16,0x1000);struct.pack_into('<Q',header,32,0x1100);r.put(0x76d5cd0,header);r.put(0x1000,struct.pack('<QQ',1,2));r.put(0x1100,struct.pack('<II',0,1))
  self.assertEqual(module.prepared_model_tokens(r,0,[1]),[dict(key='0x1',token='0x0',model_type=6)])
  self.assertEqual(module.prepared_model_tokens(r,0,[3]),[])
  with self.assertRaises(ValueError):module.prepared_model_tokens(r,0,[0])
if __name__=='__main__':unittest.main()
