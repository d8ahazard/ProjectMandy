"""Synthetic owner diagnostics; no process handles or engine calls."""
import struct,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import feature_owner_probe as probe
class Reader:
    def __init__(self):self.data={}
    def put(self,at,raw):
        for i,value in enumerate(raw):self.data[at+i]=value
    def read(self,at,size):
        try:return bytes(self.data[at+i] for i in range(size))
        except KeyError as error:raise probe.live.Refusal('unreadable fixture') from error
def fixture(allowed=False):
    r=Reader();title=0x100000;thread=0x200000;owner=0x300000;table=0x400000;vtable=0x500000
    r.put(thread+8,struct.pack('<Q',owner));r.put(owner,struct.pack('<Q',vtable));identity=bytearray(16);identity[0]=2;struct.pack_into('<I',identity,4,17);r.put(owner+0x344,identity)
    r.put(title+0x98c1840,struct.pack('<IIQ',1,0,table));r.put(table,struct.pack('<IIQ',17,0,owner));method=title+(0x4870 if allowed else 0x4810);r.put(vtable+0x58,struct.pack('<Q',method));r.put(method,bytes((0xb0,1,0xc3)) if allowed else bytes((0x31,0xc0,0xc3)));r.put(owner+0x378,struct.pack('<Q',0));r.put(owner+0x388,struct.pack('<Q',thread));return r,title,thread,owner
class Tests(unittest.TestCase):
    def test_denied_actual_vm_owner(self):
        r,title,thread,_=fixture();out=probe.inspect(r,title,thread);self.assertFalse(out['may_create']);self.assertEqual(out['captured_owner_if_known'],0);self.assertTrue(out['thread_matches_owner_slot'])
    def test_allowed_owner(self):
        r,title,thread,_=fixture(True);self.assertEqual(probe.inspect(r,title,thread)['captured_owner_if_known'],17)
    def test_unregistered_owner_refused(self):
        r,title,thread,owner=fixture();r.put(owner+0x348,struct.pack('<I',99))
        with self.assertRaises(probe.live.Refusal):probe.inspect(r,title,thread)
    def test_unknown_permission_is_not_allowed(self):
        r,title,thread,_=fixture();r.put(title+0x4810,b'bad');self.assertIsNone(probe.inspect(r,title,thread)['may_create'])
if __name__=='__main__':unittest.main()
