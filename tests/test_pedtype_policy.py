"""Invented memory/metadata fixtures for qualifier policy; no game data."""
from pathlib import Path
import hashlib
import struct
import sys
import unittest
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog import garments as g, pedtype as p


def policy(mode=0):
    return dict(schema='ProjectMandy.PedtypePolicy',version=1,read_only=True,no_native_calls=True,
        property_key='0x3a57a0fc',mode=mode,guard_sha256=[row[2]for row in p.GUARDS])


class PedtypePolicyTests(unittest.TestCase):
    def definitions(self):
        def row(key,parent,values):
            return dict(key=key,parent=parent,category=13,own_states=[key+10],own_pedtype_values=values,
                qualifiers={g.hx(g.PEDTYPE):values,'0x00000555':[123]},state_rows=[],
                source_asset=dict(archive='invented.rpf',entry=str(key)))
        return [row(1,0,[g.MALE,17]),row(2,1,[g.FEMALE,19])]

    def test_union_and_membership_preserve_other_requirements(self):
        child=g.resolve(self.definitions(),pedtype_policy=policy())[1]
        self.assertEqual(child['body'],'any')
        self.assertEqual(set(child['pedtype_values']),{g.FEMALE,g.MALE,17,19})
        self.assertEqual(child['qualifier_ancestry'][1]['qualifiers']['0x00000555'],[123])
        self.assertNotIn('compatible',child)

    def test_nearest_override_and_empty_union_have_distinct_meaning(self):
        defs=self.definitions()
        self.assertEqual(g.resolve(defs,pedtype_policy=policy(1))[1]['body'],'female')
        defs[1]['own_pedtype_values']=[];defs[1]['qualifiers'][g.hx(g.PEDTYPE)]=[]
        self.assertEqual(g.resolve(defs,pedtype_policy=policy())[1]['body'],'male')
        self.assertEqual(g.resolve(defs,pedtype_policy=policy(1))[1]['body'],'unknown')

    def test_absent_disabled_or_incomplete_policy_cannot_prove_body(self):
        for value in (None,{},policy(2),dict(policy(),guard_sha256=[])):
            self.assertEqual(g.resolve(self.definitions(),pedtype_policy=value)[0]['body'],'unknown')
        defs=self.definitions();defs[0]['parent']=99
        self.assertEqual(g.resolve(defs,pedtype_policy=policy())[1]['body'],'unknown')

    def test_proven_exclusion_is_accounted_without_claiming_a_player_fit(self):
        defs=self.definitions()[:1];defs[0]['own_pedtype_values']=[17]
        leaf=g.resolve(defs,pedtype_policy=policy())[0]
        self.assertTrue(leaf['supported_body_excluded'])
        itemdb=dict(schema='ProjectMandy.ItemDefinitions',version=1,complete=True,read_only=True,items=[])
        result=g.finalize([leaf],itemdb,{},lambda key:dict(kind='clothing',label='Invented slot'))
        self.assertEqual(result['counts']['non_player'],1)
        self.assertEqual(result['items'][0]['disposition'],'non_player')
        self.assertFalse(result['items'][0]['proof']['body_link'])
        self.assertEqual(result['items'][0]['pedtype_values'],[17])

    def fixture(self,mode=0):
        base=0x1000;data=0x2000;first=b'invented predicate';second=b'invented policy getter'
        guards=((0x20,len(first),hashlib.sha256(first).hexdigest()),(0x40,len(second),hashlib.sha256(second).hexdigest()))
        group=bytearray(b'\x80'*144);group[0]=p.PROPERTY&127
        struct.pack_into('<II',group,16,p.PROPERTY,mode)
        blocks={base+0x20:first,base+0x40:second,base+0xab567c8:struct.pack('<IIQ',1,0,data),data:bytes(group)}
        class Reader:
            def read(self,at,size):
                raw=blocks[at]
                if len(raw)!=size:raise ValueError('Incorrect synthetic read extent')
                return raw
        return base,blocks,guards,Reader()

    def test_reader_guards_and_exports_only_static_policy(self):
        base,blocks,guards,reader=self.fixture()
        with mock.patch.object(p,'GUARDS',guards): result=p.collect_policy(reader,base)
        self.assertEqual(result['mode'],0);self.assertTrue(result['ancestor_union'])
        self.assertNotIn('pid',result);self.assertNotIn('address',result)
        for mode in (1,2,3):
            base,blocks,guards,reader=self.fixture(mode)
            with mock.patch.object(p,'GUARDS',guards):self.assertEqual(p.collect_policy(reader,base)['mode'],mode)

    def test_reader_refuses_code_mismatch_missing_policy_and_changing_table(self):
        base,blocks,guards,reader=self.fixture();blocks[base+0x20]=b'x'*len(blocks[base+0x20])
        with mock.patch.object(p,'GUARDS',guards),self.assertRaisesRegex(ValueError,'code differs'):p.collect_policy(reader,base)
        base,blocks,guards,reader=self.fixture();blocks[0x2000]=b'\x80'*144
        with mock.patch.object(p,'GUARDS',guards),self.assertRaises(p.PolicyNotReady):p.collect_policy(reader,base)
        base,blocks,guards,reader=self.fixture();original=reader.read;count=0
        def read(at,size):
            nonlocal count
            if at==0x2000:
                count+=1
                if count==2:return b'\x80'*size
            return original(at,size)
        reader.read=read
        with mock.patch.object(p,'GUARDS',guards),self.assertRaisesRegex(ValueError,'changed'):p.collect_policy(reader,base)


if __name__=='__main__':unittest.main()
