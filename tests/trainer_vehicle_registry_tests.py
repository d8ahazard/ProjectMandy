"""Synthetic full model-registry tests; never opens a process or calls the game."""
import struct,sys,unittest
from unittest.mock import patch
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import feature_vehicle_registry as vehicle

class Reader:
    def __init__(self):self.memory={};self.before_read=None
    def put(self,address,data):
        for i,value in enumerate(data):self.memory[address+i]=value
    def read(self,address,size):
        if self.before_read:self.before_read(address,size)
        try:return bytes(self.memory[address+i] for i in range(size))
        except KeyError as error:raise vehicle.live.Refusal('synthetic unreadable span') from error

def fixture():
    r=Reader();title=0x100000;root=title+0x76d5cd0;headers=bytearray(2*88);struct.pack_into('<I',headers,4,2)
    keys={0:[(0x2222222200000002,1),(0x2222222200000004,2),(0x2222222200000006,3)],1:[(0xfedcba9876543211,0)]}
    for bucket,items in keys.items():
        at=bucket*88;address=0x700000+bucket*0x1000;struct.pack_into('<I',headers,at+12,len(items));struct.pack_into('<Q',headers,at+16,address);struct.pack_into('<Q',headers,at+32,address+0x100);r.put(address,b''.join(struct.pack('<Q',key) for key,_ in items));r.put(address+0x100,b''.join(struct.pack('<I',token) for _,token in items))
        if bucket==0:struct.pack_into('<I',headers,at+44,1);struct.pack_into('<Q',headers,at+48,address+0x200);r.put(address+0x200,struct.pack('<I',2))
    r.put(root,headers);pool=bytearray(48);struct.pack_into('<Q',pool,0,0x500000);struct.pack_into('<II',pool,8,8,4);struct.pack_into('<Q',pool,40,0x510000);r.put(title+0x76d5c98,pool);r.put(0x510000,b'\x07');r.put(0x500000,struct.pack('<QQQQ',0x600000,0x610000,0x620000,0))
    for pointer,key,kind in [(0x600000,0xfedcba9876543211,0x85),(0x610000,0x2222222200000002,0x86)]:
        model=bytearray(0x3a);struct.pack_into('<Q',model,0,key);model[0x39]=kind;r.put(pointer+0x60,model)
    return r,title

class RegistryTests(unittest.TestCase):
    def test_generic_observed_kinds_and_original_ped_classification(self):
        r,title=fixture()
        with patch.object(vehicle,'validate_model_profile')as qualified:
            report=vehicle.model_census(r,title)
        self.assertEqual(qualified.call_count,2)
        self.assertEqual(report['status'],'registered_model_census')
        self.assertEqual([(row['model_type'],row['is_ped'])for row in report['rows']],[(6,True),(5,False)])
        self.assertEqual(report['rows'][0]['key'],'0x2222222200000002')
        self.assertTrue(report['ped_predicate_verified'])
        with self.assertRaises(ValueError):vehicle.merge_catalogue({'version':1,'build':1794606036,'entries':[]},report)
    def test_generic_profile_is_required_and_kind_filter_is_bounded(self):
        r,title=fixture()
        with self.assertRaises(vehicle.live.Refusal):vehicle.model_census(r,title)
        for value in ([6],(8,),(),('6',)):
            with self.assertRaises(vehicle.live.Refusal):vehicle.census(r,title,model_kinds=value)
        self.assertEqual(len(vehicle.census(r,title,model_kinds=(6,))['rows']),1)
    def test_exact_predicate_and_exclusions(self):
        r,title=fixture();report=vehicle.census(r,title);self.assertTrue(report['registered_complete']);self.assertFalse(report['game_catalog_complete']);self.assertEqual([row['key'] for row in report['rows']],['0xFEDCBA9876543211']);self.assertEqual(report['statistics']['registered_keys'],4);self.assertEqual(report['statistics']['mode0_filtered'],1);self.assertEqual(report['statistics']['unresident'],1);self.assertEqual(report['statistics']['resident_types']['6'],1)
    def test_null_resident_slot_not_vehicle(self):
        r,title=fixture();r.put(0x500000,struct.pack('<Q',0));self.assertEqual(vehicle.census(r,title)['rows'],[])
    def test_capacity_guard(self):
        r,title=fixture();r.put(title+0x76d5c98+12,struct.pack('<I',0))
        with self.assertRaises(vehicle.live.Refusal):vehicle.census(r,title)
    def test_wrong_bucket_full64_key(self):
        r,title=fixture();r.put(0x701000,struct.pack('<Q',0xfedcba9876543210))
        with self.assertRaisesRegex(vehicle.live.Refusal,'Duplicate/misplaced'):vehicle.census(r,title)
    def test_changed_bucket_is_rejected_before_following_copied_values(self):
        r,title=fixture();root=title+0x76d5cd0;followed=[]
        def change(address,size):
            if address==root+88 and size==88:r.put(address+8,struct.pack('<I',1))
            if address==0x701000:followed.append(address)
        r.before_read=change
        with self.assertRaisesRegex(vehicle.live.Refusal,'Model registry/pool changed during full census'):vehicle.census(r,title)
        self.assertEqual(followed,[])
    def test_misplaced_key_with_changed_header_is_a_generation_change(self):
        r,title=fixture();root=title+0x76d5cd0;r.put(0x701000,struct.pack('<Q',0xfedcba9876543210))
        def change(address,size):
            if address==0x701000:r.put(root+88+8,struct.pack('<I',1))
        r.before_read=change
        with self.assertRaisesRegex(vehicle.live.Refusal,'Model registry/pool changed during full census'):vehicle.census(r,title)
    def test_changed_type_refuses_complete_report(self):
        r,title=fixture()
        def change(address,size):
            if address==0x600099:r.put(address,b'\x86')
        r.before_read=change
        with self.assertRaises(vehicle.live.Refusal):vehicle.census(r,title)
    def test_changed_key_array_refuses_complete_report(self):
        r,title=fixture();calls=0
        def change(address,size):
            nonlocal calls
            if address==0x701000:
                calls+=1
                if calls==2:r.put(address,struct.pack('<Q',0x1111111100000001))
        r.before_read=change
        with self.assertRaises(vehicle.live.Refusal):vehicle.census(r,title)
    def test_merge_extends_external_subset_without_name_guess(self):
        r,title=fixture();report=vehicle.census(r,title);report.update(pid=42,creation_filetime='123')
        current={'version':1,'build':1794606036,'entries':[{'kind':'weapon','key':'0x1234','label':'w'},{'kind':'vehicle','key':'0x1111111100000001','label':'known external model'}]}
        merged=vehicle.merge_catalogue(current,report);rows=[x for x in merged['entries'] if x['kind']=='vehicle'];self.assertEqual(len(rows),2);self.assertEqual(rows[1]['key'],'0xFEDCBA9876543211');self.assertEqual(rows[1]['label'],'Vehicle 0xFEDCBA9876543211');self.assertFalse(merged['vehicle_census']['game_catalog_complete']);self.assertEqual(merged['vehicle_census']['registered_vehicles'],1)

if __name__=='__main__':unittest.main()
