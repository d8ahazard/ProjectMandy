"""Synthetic cached TextStore fixtures; no process handles or game data."""
import json
from pathlib import Path
import struct
import sys
import unittest
import hashlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import weapon_names_probe as probe

class Reader:
    def __init__(self):self.memory={};self.reads=0;self.change=None
    def put(self,at,value):self.memory.update((at+i,b) for i,b in enumerate(value))
    def read(self,at,size):
        self.reads+=1
        if self.change:self.change(at,size,self.reads)
        try:return bytes(self.memory[at+i] for i in range(size))
        except KeyError:raise probe.live.Refusal('Synthetic unavailable bytes')

def fixture():
    r=Reader();title=0x10000000;array=0x200000;cache=0x210000;bank=0x220000;layers=0x230000;slots=0x240000;bitmap=0x250000;resource=0x260000;table=0x270000;data=0x280000;vtable=0x300000
    head=bytearray(0x60);struct.pack_into('<Q',head,0,array);struct.pack_into('<IIQ',head,0x18,1,1,cache);r.put(title+0xab44480,head);r.put(cache,struct.pack('<Q',(89<<32)|1));r.put(array+89*8,struct.pack('<Q',bank));r.put(bank,struct.pack('<IIQ',1,1,layers));r.put(layers,struct.pack('<II',0,0))
    pool=bytearray(0x68);struct.pack_into('<II',pool,8,0,3);struct.pack_into('<QII',pool,0x38,slots,8,1);struct.pack_into('<Q',pool,0x60,bitmap);r.put(title+0xab44380,pool);r.put(bitmap,b'\1');r.put(slots,struct.pack('<Q',resource));r.put(resource,struct.pack('<Q',table));r.put(table,struct.pack('<IIQ',1,0,data))
    group=bytearray(272);group[:16]=bytes([128])*16
    for i,text in enumerate(['Synthetic pistol','Synthetic rifle']):
        key=i+1;node=0x290000+i*0x100;string=0x310000+i*0x100;group[i]=key&127;struct.pack_into('<IIQ',group,16+i*16,key,0,node);raw=bytearray(48);struct.pack_into('<QQ',raw,0,vtable,string);r.put(node,raw);r.put(string,text.encode()+bytes(32-len(text)))
    r.put(data,group);r.put(vtable,struct.pack('<QQQ',title+0x3756740,title+0x3756770,title+0x4810));return r,title

class TextNames(unittest.TestCase):
    def test_loader_detour_requires_original_copy_tail_and_runtime_destination(self):
        title=0x10000000;entry=title+0x37580d0;relay=entry+0x1000;module=(0x50000000,0x10000)
        prefix=b'abcdefgh';tail=b'x'*107;jump=b'\xff\x25\0\0\0\0'
        raw=jump+struct.pack('<Q',module[0]+0x100)+prefix+jump+struct.pack('<Q',entry+8)
        code=b'\xe9'+struct.pack('<i',relay-entry-5)+b'\xcc'*3+tail
        def build():
            r=Reader();r.put(entry,code);r.put(relay,raw);return r
        kwargs=dict(prefix_sha=hashlib.sha256(prefix).hexdigest(),tail_sha=hashlib.sha256(tail).hexdigest())
        self.assertTrue(probe.check_text_lookup_detour(build(),title,module,**kwargs)['original_copy_verified'])
        for at in (entry+5,entry+8,relay,relay+13,relay+14,relay+22,relay+28):
            r=build();r.put(at,bytes([r.read(at,1)[0]^255]))
            with self.assertRaises(probe.live.Refusal):probe.check_text_lookup_detour(r,title,module,**kwargs)
        with self.assertRaises(probe.live.Refusal):probe.check_text_lookup_detour(build(),title,(0x60000000,0x100),**kwargs)
    def test_cached_bank_exact_keys_and_unknowns(self):
        r,title=fixture();capture=probe.collect_text(r,title,[1,2,3],{1:'Synthetic pistol',2:'Synthetic rifle'})
        result=probe.display_report(capture,{1,2,3},'en-US')
        self.assertEqual([x['key'] for x in result['rows']],['0x00000001','0x00000002'])
        self.assertEqual(result['unresolved_keys'],['0x00000003'])
        self.assertTrue(result['no_native_calls']);self.assertLess(r.reads,100)
    def test_stale_snapshot_or_wrong_accessor_never_publishes_names(self):
        r,title=fixture();r.put(0x300008,struct.pack('<Q',title+0x1234))
        with self.assertRaises(probe.live.Refusal):probe.collect_text(r,title,[1,2],{1:'Synthetic pistol',2:'Synthetic rifle'})
        r,title=fixture();count=0
        def change(at,size,reads):
            nonlocal count
            if at==0x290000:
                count+=1
                if count==2:r.put(at,b'X')
        r.change=change
        with self.assertRaises(probe.live.Refusal):probe.collect_text(r,title,[1,2],{1:'Synthetic pistol',2:'Synthetic rifle'})
    def test_unobserved_controls_and_ambiguous_banks_remain_unqualified(self):
        r,title=fixture()
        with self.assertRaises(probe.live.Refusal):probe.collect_text(r,title,[1,2],{1:'Wrong control',2:'Synthetic rifle'})
        nodes=[dict(key='0x1',text=text,text_qualified=True) for text in ['Synthetic pistol','Different context']]
        result=probe.display_report(dict(text_qualified=True,nodes=nodes),{1,2},'en-US')
        self.assertEqual(result['rows'],[]);self.assertEqual(result['ambiguous_keys'],['0x00000001']);self.assertEqual(result['unresolved_keys'],['0x00000002'])
    def test_actual_primary_label_mapping_and_special_mode_fallback(self):
        r,title=fixture();r.put(title+0x7453dbe,b'\0');r.put(title+0xabb75a0,struct.pack('<Q',0x400000));r.put(0x400110,struct.pack('<QH',0x410000,1)+bytes(6))
        item=bytearray(48);struct.pack_into('<I',item,0,1);struct.pack_into('<QH',item,0x10,0x420000,1);r.put(0x410000,item)
        group=bytearray(24);struct.pack_into('<I',group,0,0x73186832);struct.pack_into('<QH',group,8,0x430000,1);r.put(0x420000,group);r.put(0x430000,struct.pack('<I',99))
        mapping,scope=probe.primary_label_keys(r,title,{1,2})
        self.assertEqual(mapping,{1:99,2:2});self.assertIn('mode0',scope)
        capture=dict(text_qualified=True,nodes=[dict(key='0x63',text='Synthetic mapped name',text_qualified=True)])
        report=probe.display_report(capture,{1},'en-US',mapping)
        self.assertEqual(report['rows'][0]['key'],'0x00000001');self.assertEqual(report['rows'][0]['label_key'],'0x00000063')
        self.assertEqual(report['rows'][0]['label_mapping'],'native_primary_label')
        predicate=bytearray(29)
        for offset,value in zip((4,12,20),(99,90,91)):struct.pack_into('<I',predicate,offset,value)
        r.put(title+0x33397d0,predicate);r.put(title+0x7453dbe,b'\4');mapping,scope=probe.primary_label_keys(r,title,{1,2})
        self.assertEqual(mapping,{1:99,2:2});self.assertIn('exemptions',scope)
        struct.pack_into('<I',predicate,4,1);r.put(title+0x33397d0,predicate)
        self.assertEqual(probe.primary_label_keys(r,title,{1,2})[0],{1:1,2:2})

    def test_report_flows_through_exact_key_overlay(self):
        r,title=fixture();capture=probe.collect_text(r,title,[1,2],{1:'Synthetic pistol',2:'Synthetic rifle'});report=probe.display_report(capture,{1},'en-US')
        from feature_catalogue import apply_weapon_display_names
        catalogue={'entries':[dict(kind='weapon',key='0x1',label='Unknown')]}
        self.assertEqual(apply_weapon_display_names(catalogue,report),1)
        self.assertEqual(catalogue['entries'][0]['label'],'Synthetic pistol')

if __name__=='__main__':unittest.main()
