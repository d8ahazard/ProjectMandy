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
if __name__=='__main__':unittest.main()
