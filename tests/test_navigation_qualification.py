import hashlib
from pathlib import Path
import sys
import unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import navigation_qualification as subject

class Reader:
    def __init__(self):self.calls=0;self.drift=False
    def read(self,address,size):
        self.calls+=1
        return b'abc' if not self.drift or self.calls==1 else b'xyz'

class NavigationQualificationChecks(unittest.TestCase):
    def test_normal_travel_checks_cleanup_in_addition_to_wrapper(self):
        digest=hashlib.sha256(b'abc').hexdigest()
        wrapper=[('synthetic',16,3,3,digest)]
        internal=[('cleanup',32,3,digest)]
        table={'natives':{'synthetic':{'rva':'0x10','args':3}}}
        with patch.object(subject,'SPANS',wrapper),patch.object(subject,'TELEPORT_INTERNAL_SPANS',internal),patch.object(subject,'verify',side_effect=lambda r,t,b: ['synthetic']):
            self.assertEqual(subject.verify_navigation(Reader(),4096,table),['synthetic','cleanup'])
            changing=Reader();changing.drift=True
            with self.assertRaises(ValueError):subject.verify_navigation(changing,4096,table)
            with patch.object(subject,'TELEPORT_INTERNAL_SPANS',[('cleanup',32,3,'wrong')]):
                with self.assertRaises(ValueError):subject.verify_navigation(Reader(),4096,table)
    def test_owner_helpers_are_independently_checked(self):
        digest=hashlib.sha256(b'abc').hexdigest();table={'natives':{'synthetic':{'rva':'0x10','args':0}}}
        self.assertEqual(subject.verify_owner(Reader(),4096,table,[('synthetic',16,0,3,digest)],[('owner-helper',32,3,digest)]),['synthetic','owner-helper'])
        with self.assertRaises(ValueError):subject.verify_owner(Reader(),4096,table,[],[('owner-helper',32,3,'wrong')])
    def test_exact_bindings_and_stable_bytes(self):
        spans=[('synthetic',16,3,3,hashlib.sha256(b'abc').hexdigest())]
        table={'natives':{'synthetic':{'rva':'0x10','args':3}}}
        self.assertEqual(subject.verify(Reader(),4096,table,spans),['synthetic'])
        table['natives']['synthetic']['args']=2
        with self.assertRaises(ValueError):subject.verify(Reader(),4096,table,spans)
    def test_changing_code_is_not_qualified(self):
        reader=Reader();reader.drift=True
        spans=[('synthetic',16,3,3,hashlib.sha256(b'abc').hexdigest())]
        with self.assertRaises(ValueError):subject.verify(reader,4096,{'natives':{'synthetic':{'rva':'0x10','args':3}}},spans)

if __name__=='__main__':unittest.main()
