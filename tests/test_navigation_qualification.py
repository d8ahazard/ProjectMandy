import hashlib
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import navigation_qualification as subject

class Reader:
    def __init__(self):self.calls=0;self.drift=False
    def read(self,address,size):
        self.calls+=1
        return b'abc' if not self.drift or self.calls==1 else b'xyz'

class NavigationQualificationChecks(unittest.TestCase):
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
