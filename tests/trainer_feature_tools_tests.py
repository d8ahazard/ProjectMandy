"""CPU-only fixtures. No actual process handles, game bytes or native calls."""
import importlib.util, json, struct, sys, unittest, hashlib
from unittest.mock import patch
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import feature_catalogue as catalog
import qualify_features as qualify
import weapon_swap_qualification as swap
from start_feature_qualifier import candidate_flags

class ReviewedHostConsistency(unittest.TestCase):
    def test_process_and_addon_host_fingerprints_agree(self):
        import re
        source=(ROOT/'src/trainer/feature_qualification.hpp').read_text()
        fingerprints=set(re.findall(r'k(?:Candidate|CheckedStatus)?FeatureCoreSha="([0-9a-f]{64})"',source))
        self.assertEqual(fingerprints,set(qualify.REVIEWED_CORE_SHAS))

class Reader:
    def __init__(self):self.memory={};self.mutate=None
    def put(self,address,data):
        for index,value in enumerate(data):self.memory[address+index]=value
    def read(self,address,size):
        if self.mutate:self.mutate(address,size)
        try:return bytes(self.memory[address+i] for i in range(size))
        except KeyError as error:raise qualify.live.Refusal('fixture unreadable') from error

class CatalogTests(unittest.TestCase):
    def test_all_keys_and_full_model(self):
        output=catalog.build({'rows':[{'key':'0x1234'},{'key':'0x5678'}]},'synthetic 0xFEDCBA9876543210\n')
        self.assertEqual(len(output['entries']),3);self.assertEqual(output['entries'][2]['key'],'0xFEDCBA9876543210')
    def test_bad_model_never_resolved_from_name(self):
        with self.assertRaises(ValueError):catalog.build({'rows':[]},'vehicle 0x1234\n')
    def test_data_only_literal_parser(self):
        text='inline constexpr HashName kWeapons[] = {\n{0x1234u, "synthetic", 1},\n};\n'
        output=catalog.build({'rows':[{'key':'0x1234'}]},'',text);self.assertEqual(output['entries'][0]['label'],'synthetic')
    def test_armor_positive_category_and_state(self):
        rows=[{'key':'0x1234','state':'0x44','category':'0xF8BB65BE'},{'key':'0x1234','state':'0x55','category':'0xF8BB65BE'},{'key':'0x9999','state':'0x44','category':'0x560BFB65'}]
        output=catalog.build({'rows':[]},'',armor_sources=[{'items':rows}]);self.assertEqual(len(output['entries']),2);self.assertTrue(all(row['kind']=='armor' for row in output['entries']))
    def test_private_path(self):
        with self.assertRaises(ValueError):catalog.private(ROOT/'would-leak.json')
    def test_weapon_labels_require_exact_hash_match(self):
        name='weaponspec_synthetic_test';ident=catalog.weapon_name_hash(name)
        output=catalog.build({'rows':[{'key':ident},{'key':1}]},'')
        self.assertEqual(catalog.apply_weapon_names(output,{'rows':[{'key':ident,'name':name}]}),1)
        self.assertEqual(output['entries'][0]['label'],'Synthetic Test')
        self.assertEqual(output['entries'][1]['label'],'Weapon 0x00000001')
        with self.assertRaises(ValueError):catalog.apply_weapon_names(output,{'rows':[{'key':ident^1,'name':name}]})

class TaskTests(unittest.TestCase):
    def fixture(self):
        r=Reader();types=0x100000;address=types+0x8c4*136;record=bytearray(136);parent=bytearray(136)
        struct.pack_into('<I',record,0x18,0xf5e9331b);struct.pack_into('<I',record,0x1c,0x8c4);struct.pack_into('<Q',record,0x20,0x200000);struct.pack_into('<I',record,0x34,0x8000002f);struct.pack_into('<I',record,0x70,0x04030018);struct.pack_into('<I',parent,0x18,0x478e07d0);struct.pack_into('<I',parent,0x1c,0x8000002e);r.put(address,record);r.put(0x200000,parent);return r,types,address
    def test_exact_type(self):
        r,types,address=self.fixture();self.assertEqual(qualify.task_metadata(r,types,0x8c4,0xf5e9331b,0x04030018),address)
    def test_wrong_generic_type(self):
        r,types,address=self.fixture();r.put(address+0x34,struct.pack('<I',0x8000002e))
        with self.assertRaises(qualify.live.Refusal):qualify.task_metadata(r,types,0x8c4,0xf5e9331b,0x04030018)
    def test_wrong_layout(self):
        r,types,address=self.fixture();r.put(address+0x70,struct.pack('<I',0x04030020))
        with self.assertRaises(qualify.live.Refusal):qualify.task_metadata(r,types,0x8c4,0xf5e9331b,0x04030018)

class RegistryTests(unittest.TestCase):
    def fixture(self):
        r=Reader();title=0x100000;r.put(title+0xa922fc0,struct.pack('<Q',0x200000));r.put(title+0xab83ec0,struct.pack('<Q',0x300000));header=bytearray(40);struct.pack_into('<I',header,0x14,2);struct.pack_into('<Q',header,0x18,0x400000);r.put(0x200000,header);r.put(0x400000,struct.pack('<II',0x100,0x200));a=bytearray(36);b=bytearray(36);struct.pack_into('<I',a,32,0x1234);struct.pack_into('<I',b,32,0x5678);r.put(0x300100,a);r.put(0x300200,b);return r,title
    def test_full_registered_array(self):
        r,title=self.fixture();self.assertEqual(qualify.registered_weapons(r,title),[0x1234,0x5678])
    def test_duplicate_refused(self):
        r,title=self.fixture();r.put(0x300220,struct.pack('<I',0x1234))
        with self.assertRaises(qualify.live.Refusal):qualify.registered_weapons(r,title)

class WeaponSwapProofTests(unittest.TestCase):
    def test_startup_requires_both_lab_and_experimental(self):
        state={'native_environment':{'PROJECT_MANDY_WEAPON_SWAP_LAB':'1'}}
        self.assertNotIn('--weapon-swap-candidate',candidate_flags(False,state));self.assertNotIn('--weapon-swap-candidate',candidate_flags(True,{}));self.assertIn('--weapon-swap-candidate',candidate_flags(True,state))
    def fixture(self):
        r=Reader();title=0x100000;r.put(title+0xa922fc0,struct.pack('<Q',0x200000));r.put(title+0xab83ec0,struct.pack('<Q',0x300000))
        header=bytearray(40);struct.pack_into('<I',header,0x14,2);struct.pack_into('<Q',header,0x18,0x400000);r.put(0x200000,header);r.put(0x400000,struct.pack('<II',0x100,0x200))
        for i,key in enumerate([0x1234,0x5678]):
            row=bytearray(0x88);struct.pack_into('<I',row,0x20,key);struct.pack_into('<Q',row,0x28,0x500000+i*0x100);struct.pack_into('<I',row,0x84,2 if i else 0);r.put(0x300100+i*0x100,row);r.put(0x500010+i*0x100,struct.pack('<Q',0x600000+i*0x100));r.put(0x600030+i*0x100,struct.pack('<I',3 if i==0 else 1))
        return r,title
    def test_actual_class_not_weapon_group_and_flag81(self):
        r,title=self.fixture();rows=swap.rules(r,title,[0x1234,0x5678]);self.assertEqual(rows,[dict(key='0x00001234',kind=3,unrestricted=False),dict(key='0x00005678',kind=1,unrestricted=True)])
    def test_changed_fields_refuse(self):
        r,title=self.fixture();seen=0
        def mutate(at,size):
            nonlocal seen
            if at==0x600030:
                seen+=1
                if seen==2:r.put(at,struct.pack('<I',2))
        r.mutate=mutate
        with self.assertRaises(qualify.live.Refusal):swap.rules(r,title,[0x1234,0x5678])
    def test_wrong_registered_domain_refuses(self):
        r,title=self.fixture()
        with self.assertRaises(qualify.live.Refusal):swap.rules(r,title,[0x1234,0x9999])
    def test_unknown_class_refuses(self):
        r,title=self.fixture();r.put(0x600030,struct.pack('<I',5))
        with self.assertRaises(qualify.live.Refusal):swap.rules(r,title,[0x1234,0x5678])
    def test_native_argument_order_count_required(self):
        r,title=self.fixture();table={'natives':{name:{'rva':hex(rva),'args':cells} for name,(rva,cells) in swap.NATIVES.items()}};table['natives']['GET_PED_WEAPON_GUID_AT_ATTACH_POINT']['args']=4
        with self.assertRaises(qualify.live.Refusal):swap.verify(r,title,table,[0x1234,0x5678],lambda *args:[])
    def test_null_relative_refused(self):
        r,title=self.fixture();r.put(0x400000,struct.pack('<I',0))
        with self.assertRaises(qualify.live.Refusal):qualify.registered_weapons(r,title)

class ArmorProfileTests(unittest.TestCase):
    def fixture(self):
        r=Reader();title=0x100000;table={'natives':{}};spans=[]
        for index,(name,(rva,argc)) in enumerate(qualify.ARMOR_INVENTORY_NATIVES.items()):
            payload=bytes([index+1,17,33]);r.put(title+rva,payload);spans.append((name,rva,argc,3,hashlib.sha256(payload).hexdigest()));table['natives'][name]={'rva':hex(rva),'args':argc}
        parts=[]
        for index in range(5):
            payload=bytes([88,index,99]);rva=0x200+index*16;r.put(title+rva,payload);parts.append(('synthetic-'+str(index),rva,3,hashlib.sha256(payload).hexdigest()))
        r.put(title+0x6dd56a0,struct.pack('<I',0xb8b2adb0));return r,title,table,spans,parts
    def test_primary_parts_and_inventory_proof(self):
        r,title,table,spans,parts=self.fixture()
        with patch.object(qualify,'ARMOR_PART_SPANS',parts):
            inventory,proof=qualify.armor_profiles(r,title,table,spans)
        self.assertEqual(len(inventory),6);self.assertEqual(len(proof),6)
    def test_wrong_native_binding_refuses(self):
        r,title,table,spans,parts=self.fixture();table['natives']['INVENTORY_GET_GUID_FROM_ITEMID']['args']=4
        with patch.object(qualify,'ARMOR_PART_SPANS',parts),self.assertRaises(qualify.live.Refusal):qualify.armor_profiles(r,title,table,spans)
    def test_wrong_producer_code_refuses(self):
        r,title,table,spans,parts=self.fixture();r.put(title+parts[0][1],b'bad')
        with patch.object(qualify,'ARMOR_PART_SPANS',parts),self.assertRaises(qualify.live.Refusal):qualify.armor_profiles(r,title,table,spans)
    def test_wrong_reflection_type_refuses(self):
        r,title,table,spans,parts=self.fixture();r.put(title+0x6dd56a0,struct.pack('<I',1))
        with patch.object(qualify,'ARMOR_PART_SPANS',parts),self.assertRaises(qualify.live.Refusal):qualify.armor_profiles(r,title,table,spans)

class OptionalProofTests(unittest.TestCase):
    def test_ammo_policy_requires_both_directions_but_not_unrelated_tls_bytes(self):
        r=Reader();r.put(0x1200,b'down');r.put(0x1240,b'up!!');r.put(0x1220,b'TLS changed')
        policies=[('down',0x200,None,4,hashlib.sha256(b'down').hexdigest()),('up',0x240,None,4,hashlib.sha256(b'up!!').hexdigest())]
        with patch.object(qualify,'AMMO_TARGET_POLICY_SPANS',policies):
            proof,details=qualify.ammo_profiles(r,0x1000,{},[])
            self.assertEqual(proof,['ammo-absolute-target-policy']);self.assertEqual(details,['down','up'])
            for address,original in [(0x1200,b'down'),(0x1240,b'up!!')]:
                r.put(address,b'bad!')
                with self.assertRaises(qualify.live.Refusal):qualify.ammo_profiles(r,0x1000,{},[])
                r.put(address,original)

    def test_qualified_optional_wrapper_and_internal_span(self):
        r=Reader();r.put(0x1200,b'original fixture');spans=[('synthetic',0x200,3,16,hashlib.sha256(b'original fixture').hexdigest())];table={'natives':{'synthetic':{'rva':'0x200','args':3}}}
        self.assertEqual(qualify.optional_native_proof(r,0x1000,table,spans),['synthetic'])
        table['natives']['synthetic']['args']=4
        with self.assertRaises(qualify.live.Refusal):qualify.optional_native_proof(r,0x1000,table,spans)
    def test_changed_code_refused(self):
        r=Reader();r.put(0x1200,b'changed!');spans=[('synthetic',0x200,None,8,hashlib.sha256(b'original').hexdigest())]
        with self.assertRaises(qualify.live.Refusal):qualify.optional_native_proof(r,0x1000,{},spans)
    def test_unstable_code_refused(self):
        r=Reader();r.put(0x1200,b'original');calls=0
        def change(address,size):
            nonlocal calls
            calls+=1
            if calls==2:r.put(address,b'changed!')
        r.mutate=change;spans=[('synthetic',0x200,None,8,hashlib.sha256(b'original').hexdigest())]
        with self.assertRaises(qualify.live.Refusal):qualify.optional_native_proof(r,0x1000,{},spans)

class LocalizedWeaponNames(unittest.TestCase):
    def report(self, rows):
        return dict(schema=1,status='runtime_weapon_display_names',read_only=True,
                    title_sha256='e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',locale='en-US',rows=rows)
    def test_exact_key_localized_names_and_atomic_conflict(self):
        output={'entries':[dict(kind='weapon',key='0x1234',label='Unidentified weapon 1')]}
        row=dict(key='0x1234',display_name='Synthetic localized pistol',runtime_text_verified=True)
        self.assertEqual(catalog.apply_weapon_display_names(output,self.report([row])),1)
        self.assertEqual(output['entries'][0]['label'],'Synthetic localized pistol')
        self.assertIn('locale=en-US',output['entries'][0]['label_basis'])
        before=json.loads(json.dumps(output))
        with self.assertRaises(ValueError):catalog.apply_weapon_display_names(output,self.report([row,dict(row,display_name='Conflicting name')]))
        self.assertEqual(output,before)
    def test_unverified_text_and_wrong_title_are_refused(self):
        output={'entries':[]};row=dict(key='0x1234',display_name='Synthetic',runtime_text_verified=False)
        with self.assertRaises(ValueError):catalog.apply_weapon_display_names(output,self.report([row]))
        report=self.report([]);report['title_sha256']='wrong'
        with self.assertRaises(ValueError):catalog.apply_weapon_display_names(output,report)

if __name__=='__main__':unittest.main()
