"""Invented bodies only; no target fixtures."""
import hashlib
import sys
import unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import physics_impulse_qualification as qualification

class TestProof(unittest.TestCase):
    def check_case(self,kind):
        data=b'invented';digest=hashlib.sha256(data).hexdigest()
        spans=(('TEST_IMPULSE',8,9,len(data),digest),)
        table={'natives':{'TEST_IMPULSE':{'rva':'0x8','args':8 if kind=='cells' else 9}}}
        class Reader:
            calls=0
            def read(self,at,size):
                self.calls+=1
                return b'corrupt!' if kind=='body' or (kind=='unstable' and self.calls>1) else data
        with patch.object(qualification,'SPANS',spans):
            return qualification.verify(Reader(),100,table)
    def test_exact(self):self.assertEqual(self.check_case('exact'),['TEST_IMPULSE'])
    def test_bad_cells(self):
        with self.assertRaises(ValueError):self.check_case('cells')
    def test_bad_body(self):
        with self.assertRaises(ValueError):self.check_case('body')
    def test_unstable(self):
        with self.assertRaises(ValueError):self.check_case('unstable')

if __name__=='__main__':unittest.main()
