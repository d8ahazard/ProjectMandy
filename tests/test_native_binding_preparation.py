"""Invented PE/contract fixtures only; never start or attach to a process."""
import hashlib,json,struct,sys,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import native_binding_preparation as binding


def handler(identity=0x1122334455667788):
    return binding.GUARD+b'\x78\x0a'+b'\x90'*10+b'\x48\xb8'+struct.pack('<Q',identity)+b'\xc3'


def invented_pe(code=None,timestamp=123):
    code=handler()if code is None else code
    data=bytearray(0x400);data[:2]=b'MZ';struct.pack_into('<I',data,0x3c,0x80)
    data[0x80:0x84]=b'PE\0\0';struct.pack_into('<HHI',data,0x84,0x8664,1,timestamp)
    struct.pack_into('<H',data,0x94,0xf0);struct.pack_into('<H',data,0x98,0x20b)
    table=0x188;struct.pack_into('<IIII',data,table+8,0x200,0x1000,0x200,0x200)
    struct.pack_into('<I',data,table+36,0x60000020);data[0x200:0x200+len(code)]=code
    return bytes(data)


class DecoderTests(unittest.TestCase):
    def test_short_and_near_negative_guards(self):
        self.assertEqual(binding.handler_id(handler()),0x1122334455667788)
        code=binding.GUARD+b'\x0f\x88'+struct.pack('<i',6)+b'\x90'*6+b'\x49\xbf'+struct.pack('<Q',99)
        self.assertEqual(binding.handler_id(code),99)
    def test_long_guard_walk_ignores_spoof_in_displacement(self):
        code=b'\x50\x48\x81\xec'+binding.GUARD+b'\xc5\xf8\x29\x84\x24'+binding.GUARD+binding.GUARD+b'\x78\x0a'+b'\x90'*10+b'\x48\xb8'+struct.pack('<Q',77)
        # Strict long walker finds the real instruction boundary, not spill data.
        self.assertEqual(binding.long_guard(code),17)
        self.assertIsNone(binding.long_guard(b'\x48\x83\xec\x20'+binding.GUARD))
    def test_truncated_and_unqualified_handlers(self):
        for code in (b'',b'\x90'*50,binding.GUARD+b'\x78\x7f',handler()[:-7],binding.GUARD+b'\x0f\x88'+struct.pack('<i',-1)):
            with self.subTest(code=code),self.assertRaises(ValueError):binding.handler_id(code)
    def test_pe_bounds_and_code_section(self):
        pe=binding.PE(invented_pe());self.assertEqual(pe.timestamp,123)
        self.assertEqual(binding.handler_id(pe.handler(0x1000)),0x1122334455667788)
        for raw in (b'',b'MZ',invented_pe()[:0x200]):
            with self.assertRaises(ValueError):binding.PE(raw)
        with self.assertRaises(ValueError):pe.read(0x11ff,2)
        data=bytearray(invented_pe());struct.pack_into('<I',data,0x188+36,0x40000040)
        with self.assertRaises(ValueError):binding.PE(data).handler(0x1000)


class PreparationTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.root=Path(self.temp.name)
        self.exe=self.root/'game'/'installed.exe';self.exe.parent.mkdir();self.exe.write_bytes(invented_pe())
        self.contract={'title_sha256':binding.digest(self.exe),'timestamp':123,'contracts_hash':'a'*64,
            'contracts':{'INVENTED_NATIVE':{'rva':0x1000,'args':2,'spans':[(len(handler()),hashlib.sha256(handler()).hexdigest())]}}}
    def run_prepare(self):
        with patch.object(binding,'collect_contracts',return_value=self.contract):return binding.prepare(self.exe,self.root/'state')
    def test_generated_output_reuse_and_corrupt_cache_repair(self):
        first=self.run_prepare();self.assertFalse(first['reused']);path=Path(first['path']);value=json.loads(path.read_text())
        self.assertEqual(value['natives']['INVENTED_NATIVE'],{'rva':'0x1000','id':'0x1122334455667788','args':2})
        self.assertFalse(first['appearance_ready']);self.assertIn('_GET_PERSCHAR_OUTFIT',first['unsupported_required_contracts'])
        self.assertTrue(self.run_prepare()['reused']);path.write_bytes(b'corrupt')
        self.assertFalse(self.run_prepare()['reused']);self.assertEqual(binding.digest(path),first['sha256'])
    def test_source_contract_revision_invalidates_generation(self):
        first=self.run_prepare();self.contract['contracts_hash']='b'*64
        self.assertNotEqual(first['path'],self.run_prepare()['path'])
    def test_title_timestamp_and_fingerprint_mismatch_refused(self):
        for field,value in (('title_sha256','0'*64),('timestamp',124)):
            old=self.contract[field];self.contract[field]=value
            with self.assertRaises(ValueError):self.run_prepare()
            self.contract[field]=old
        self.contract['contracts']['INVENTED_NATIVE']['spans']=[(10,'0'*64)]
        with self.assertRaisesRegex(ValueError,'fingerprint'):self.run_prepare()
    def test_storage_does_not_write_game_or_source(self):
        with patch.object(binding,'collect_contracts',return_value=self.contract),self.assertRaises(ValueError):binding.prepare(self.exe,self.exe.parent/'cache')
    def test_ast_contract_conflict_and_no_execution(self):
        folder=self.root/'sources';folder.mkdir()
        title="TITLE_SHA256='"+'1'*64+"'\nTIMESTAMP=123\n"
        (folder/'appearance_live_probe.py').write_text(title+"N={'INVENTED_NATIVE':(4096,2)}\nraise RuntimeError('never execute')\n")
        first=binding.collect_contracts(folder,('appearance_live_probe.py',));self.assertEqual(len(first['contracts']),1)
        (folder/'other.py').write_text("N={'INVENTED_NATIVE':(4097,2)}")
        with self.assertRaisesRegex(ValueError,'Conflicting'):binding.collect_contracts(folder,('appearance_live_probe.py','other.py'))
        with self.assertRaises(ValueError):binding.collect_contracts(folder,('../escape.py',))
        source=folder/'appearance_live_probe.py';source.write_text(source.read_text()+'# revision change\n')
        self.assertNotEqual(first['contracts_hash'],binding.collect_contracts(folder,('appearance_live_probe.py',))['contracts_hash'])

if __name__=='__main__':unittest.main()
