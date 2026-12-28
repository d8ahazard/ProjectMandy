"""Invented bytes exercise qualification behavior without recovered fixtures."""
import hashlib
from pathlib import Path
import sys
import unittest
from unittest import mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import animal_combat_qualification as q

BODY=b'original synthetic contract'
INPUT=b'invented input contract'
C=('TASK_COMBAT_PED',0x100,8,len(BODY),hashlib.sha256(BODY).hexdigest())
I=('IS_CONTROL_JUST_PRESSED',0x200,2,len(INPUT),hashlib.sha256(INPUT).hexdigest())

class Reader:
    def __init__(self):self.calls=[];self.change=False;self.short=False
    def read(self,address,size):
        self.calls.append(address)
        value={0x1100:BODY,0x1200:INPUT}[address]
        if self.short:return value[:-1]
        if self.change and self.calls.count(address)>1:return b'x'*size
        return value

class Tests(unittest.TestCase):
    def setUp(self):
        self.combat=mock.patch.object(q,'COMBAT_SPANS',(C,));self.input=mock.patch.object(q,'INPUT_SPANS',(I,))
        self.combat.start();self.input.start();self.addCleanup(self.combat.stop);self.addCleanup(self.input.stop)
        self.table={'natives':{'TASK_COMBAT_PED':{'rva':'0x100','args':8},'IS_CONTROL_JUST_PRESSED':{'rva':'0x200','args':2}}}
    def test_cpp_receipt_consumer_matches_current_producer(self):
        import re
        source=(Path(__file__).resolve().parents[1]/'src/trainer/feature_qualification.hpp').read_text()
        expected=re.search(r'exact_spans\("animal_combat_spans",\{([^}]*)\}',source)
        self.assertIsNotNone(expected)
        consumed=re.findall(r'"([^"\n]+)"',expected.group(1))
        produced=[row[0] for row in q.SPANS]
        self.assertEqual(len(consumed),len(produced))
        self.assertEqual(set(consumed),set(produced))
        self.assertEqual(len(set(consumed)),len(consumed))

    def test_action_task_read_is_typed_and_double_checked(self):
        getter=('GET_IS_TASK_ACTIVE',0x100,3,len(BODY),hashlib.sha256(BODY).hexdigest())
        helper=('animal-active-task-query',0x200,None,len(INPUT),hashlib.sha256(INPUT).hexdigest())
        table={'natives':{'GET_IS_TASK_ACTIVE':{'rva':'0x100','args':3}}}
        with mock.patch.object(q,'COMBAT_SPANS',(getter,helper)):
            reader=Reader()
            self.assertEqual(q.verify(reader,0x1000,table,include_input=False),['GET_IS_TASK_ACTIVE','animal-active-task-query'])
            self.assertEqual(reader.calls,[0x1100,0x1100,0x1200,0x1200])
            table['natives']['GET_IS_TASK_ACTIVE']['args']=2
            with self.assertRaises(ValueError):q.verify(Reader(),0x1000,table,include_input=False)

    def test_action_helper_changes_cannot_reuse_a_verified_getter(self):
        getter=('GET_IS_TASK_ACTIVE',0x100,3,len(BODY),hashlib.sha256(BODY).hexdigest())
        helper=('animal-active-task-query',0x200,None,len(INPUT),'0'*64)
        table={'natives':{'GET_IS_TASK_ACTIVE':{'rva':'0x100','args':3}}}
        with mock.patch.object(q,'COMBAT_SPANS',(getter,helper)):
            with self.assertRaises(ValueError):q.verify(Reader(),0x1000,table,include_input=False)

    def test_exact_typed_bindings_and_double_reads(self):
        r=Reader();self.assertEqual(q.verify(r,0x1000,self.table),['TASK_COMBAT_PED','IS_CONTROL_JUST_PRESSED'])
        self.assertEqual(r.calls,[0x1100,0x1100,0x1200,0x1200])
    def test_input_is_separately_qualified(self):
        del self.table['natives']['IS_CONTROL_JUST_PRESSED']
        self.assertEqual(q.verify(Reader(),0x1000,self.table,include_input=False),['TASK_COMBAT_PED'])
        with self.assertRaises(ValueError):q.verify(Reader(),0x1000,self.table)
    def test_wrong_cell_count_and_address_are_refused(self):
        for field,value in [('args',7),('args',True),('rva','0x101'),('rva','invalid')]:
            with self.subTest(field=field,value=value):
                t={'natives':{'TASK_COMBAT_PED':dict(self.table['natives']['TASK_COMBAT_PED'],**{field:value})}}
                with self.assertRaises(ValueError):q.verify(Reader(),0x1000,t,include_input=False)
    def test_short_original_body_is_not_qualified(self):
        r=Reader();r.short=True
        with self.assertRaises(ValueError):q.verify(r,0x1000,self.table)
    def test_lifetime_change_is_not_qualified(self):
        r=Reader();r.change=True
        with self.assertRaises(ValueError):q.verify(r,0x1000,self.table)
    def test_mismatched_fingerprint_is_not_qualified(self):
        wrong=C[:-1]+('0'*64,)
        with mock.patch.object(q,'COMBAT_SPANS',(wrong,)):
            with self.assertRaises(ValueError):q.verify(Reader(),0x1000,self.table)

if __name__=='__main__':unittest.main()
