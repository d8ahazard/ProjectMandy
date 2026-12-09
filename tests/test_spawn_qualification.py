"""Invented VM instructions and metadata; never reads a game or process."""
import hashlib
from pathlib import Path
import struct
import sys
import unittest
from unittest import mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import spawn_qualification as q


class WrapperTests(unittest.TestCase):
    def fixture(self,kind='ped',encoded=False,partial=False,aggregate=False):
        program=0x10000;code=0x20000;types=0x80000;base=0x180000
        offset,argc=q.WRAPPERS[kind];header=bytearray(0x150)
        struct.pack_into('<I',header,0x10,0x48391b87);struct.pack_into('<H',header,0x18,111)
        struct.pack_into('<Q',header,0xe8,code);struct.pack_into('<II',header,0xf8,0x30528,0)
        struct.pack_into('<I',header,0x2c,4028);struct.pack_into('<Q',header,0x30,types);header[0x111]=encoded
        raw=bytearray();keys=(0x85,0x94,0xa7,0xb6,0xc1,0xd0,0xe3,0xf2)
        def emit(op,value=0):
            raw.extend(struct.pack('<H',(op*pow(0x3315,-1,65536))&65535 if encoded else op))
            operands=value.to_bytes(q.LENGTHS[op]-2,'little')
            raw.extend(((value*0x65)^keys[i])&255 for i,value in enumerate(operands))if encoded else raw.extend(operands)
        token,name=q.TASK_TYPES[kind]
        emit(131,argc<<4)
        if aggregate:
            for op,value in q.AGGREGATE_PREFIX:emit(op,value)
            emit(7,3|((argc-3)<<8))
        else:emit(7,(4 if partial else argc)<<8)
        emit(47,token);emit(139,0x123456|((argc+1)<<32)|(1<<40));emit(145)
        raw.extend(bytes(96-len(raw)));metadata=bytearray(0x78)
        struct.pack_into('<IIQ',metadata,0x18,name,token,base);struct.pack_into('<I',metadata,0x34,0x8000002f);struct.pack_into('<I',metadata,0x70,0x00030020)
        base_meta=bytearray(0x20);struct.pack_into('<II',base_meta,0x18,0x478e07d0,0x8000002e)
        donor=b'Invented independent ABI guard!!';self.assertEqual(len(donor),32)
        blocks={program:bytes(header),code+offset:bytes(raw),code+0x1395c:donor,types+token*136:bytes(metadata),base:bytes(base_meta)}
        def read(at,size):
            value=blocks[at]
            if len(value)!=size:raise ValueError('Incorrect invented read extent')
            return value
        return program,blocks,read,hashlib.sha256(donor).hexdigest()

    def test_both_wrappers_and_encodings_require_complete_exact_calls(self):
        for kind in ('ped','object'):
            for encoded in (False,True):
                program,blocks,read,digest=self.fixture(kind,encoded)
                with mock.patch.object(q,'DONOR_SHA',digest):value=q.qualify_wrapper(read,program,kind,0x123456)
                self.assertTrue(value['wrapper_verified']);self.assertTrue(value['no_native_calls'])
                self.assertEqual(value['argument_cells'],13 if kind=='ped' else 10)

    def test_exact_aggregate_lowering_for_both_wrappers_and_encodings(self):
        for kind in ('ped','object'):
            for encoded in (False,True):
                program,blocks,read,digest=self.fixture(kind,encoded,aggregate=True)
                with mock.patch.object(q,'DONOR_SHA',digest):value=q.qualify_wrapper(read,program,kind,0x123456)
                self.assertTrue(value['aggregate_arguments']);self.assertEqual(value['task_type_handle'],q.TASK_TYPES[kind][0])

    def test_partial_arguments_wrong_callee_and_wrong_task_refuse(self):
        program,blocks,read,digest=self.fixture(partial=True)
        with mock.patch.object(q,'DONOR_SHA',digest),self.assertRaisesRegex(ValueError,'complete caller'):q.qualify_wrapper(read,program,'ped',0x123456)
        program,blocks,read,digest=self.fixture()
        with mock.patch.object(q,'DONOR_SHA',digest),self.assertRaisesRegex(ValueError,'native identity'):q.qualify_wrapper(read,program,'ped',0x123457)
        at=0x80000+q.TASK_TYPES['ped'][0]*136;metadata=bytearray(blocks[at]);struct.pack_into('<I',metadata,0x70,12);blocks[at]=bytes(metadata)
        with mock.patch.object(q,'DONOR_SHA',digest),self.assertRaisesRegex(ValueError,'kind-specific'):q.qualify_wrapper(read,program,'ped',0x123456)

    def test_changing_metadata_and_unknown_instruction_cannot_be_qualified(self):
        program,blocks,read,digest=self.fixture();at=0x80000+q.TASK_TYPES['ped'][0]*136;seen=0
        def changing(address,size):
            nonlocal seen
            if address==at:
                seen+=1
                if seen==2:return bytes(size)
            return read(address,size)
        with mock.patch.object(q,'DONOR_SHA',digest),self.assertRaisesRegex(ValueError,'changed'):q.qualify_wrapper(changing,program,'ped',0x123456)
        body=bytearray(blocks[0x20000+0x18247]);body[:2]=b'\xff\xff';blocks[0x20000+0x18247]=bytes(body)
        with mock.patch.object(q,'DONOR_SHA',digest),self.assertRaisesRegex(ValueError,'Unqualified instruction'):q.qualify_wrapper(read,program,'ped',0x123456)


if __name__=='__main__':unittest.main()


