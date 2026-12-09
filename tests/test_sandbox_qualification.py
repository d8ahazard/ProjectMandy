import hashlib
import importlib.util
from pathlib import Path
import unittest
import struct,sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))

path=Path(__file__).resolve().parents[1]/'tools/sandbox_qualification.py'
spec=importlib.util.spec_from_file_location('sandbox_qualification',path)
module=importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

class Reader:
    def __init__(self,values):self.values=iter(values)
    def read(self,address,size):
        assert address==0x10020 and size==7
        return next(self.values)

class QualificationTests(unittest.TestCase):
    def setUp(self):
        self.spans=(('INVENTED_TEST_NATIVE',0x20,3,7,hashlib.sha256(b'sandbox').hexdigest()),)
        self.table={'natives':{'INVENTED_TEST_NATIVE':{'rva':'0x20','args':3}}}
    def test_motion_uses_eight_cells_and_complete_body_proofs(self):
        self.assertEqual(module.MOTION[0][0],'SET_ENTITY_COORDS_NO_OFFSET')
        self.assertEqual(module.MOTION[0][2],8)
        self.assertEqual(len(module.MOTION),7)
        self.assertTrue(all(row[2] is None for row in module.MOTION[1:]))
        self.assertTrue(all(row[3]>0 and len(row[4])==64 for row in module.MOTION))
    def test_collision_proves_object_body_retention_branch(self):
        self.assertEqual({r[0] for r in module.COLLISION},{'GET_ENTITY_COLLISION_DISABLED','SET_ENTITY_COLLISION','collision-owner-ped','collision-physical-body'})
        self.assertEqual(next(r[1:4] for r in module.COLLISION if r[0]=='collision-physical-body'),(0x20833e0,None,352))
    def test_no_offset_cannot_use_nine_cell_binding(self):
        spans=(('INVENTED_TEST_NATIVE',0x20,8,7,hashlib.sha256(b'sandbox').hexdigest()),)
        self.table['natives']['INVENTED_TEST_NATIVE']['args']=9
        with self.assertRaises(ValueError):module.verify(Reader([]),0x10000,self.table,spans)
    def test_ray_requires_lifecycle_beyond_two_wrappers(self):
        self.assertEqual([(r[0],r[2])for r in module.CAMERA_RAY[:2]],[('START_SHAPE_TEST_LOS_PROBE',8),('GET_SHAPE_TEST_RESULT',6)])
        self.assertEqual({r[0]for r in module.CAMERA_RAY[2:7]},{'camera-ray-start','camera-ray-result','camera-ray-poll','camera-ray-handle','camera-ray-submit'})
        self.assertTrue(all(r[2] is None for r in module.CAMERA_RAY[2:7]))
        self.assertEqual(module.CAMERA_RAY[7:],module.RENDERED_VIEW)
    def test_rendered_view_requires_exact_getter_trio(self):
        self.assertEqual([(r[0],r[2])for r in module.RENDERED_VIEW],[('GET_FINAL_RENDERED_CAM_COORD',0),('GET_FINAL_RENDERED_CAM_ROT',1),('GET_FINAL_RENDERED_CAM_FOV',0)])
    def test_physics_qualification_covers_types_and_rejection_contracts(self):
        names={r[0]for r in module.PHYSICS_TARGETS}
        self.assertTrue({'IS_ENTITY_STATIC','IS_ENTITY_ATTACHED','IS_ENTITY_WAITING_FOR_WORLD_COLLISION','no-offset-object-implementation','no-offset-vehicle-implementation'}<=names)
        self.assertEqual({r[0]for r in module.VELOCITY},{'SET_ENTITY_VELOCITY','entity-velocity-dispatch','physical-velocity-setter'})
    def test_super_jump_needs_real_jump_air_and_world_velocity_contracts(self):
        names={r[0]for r in module.SUPER_JUMP}
        self.assertEqual(len(names),16)
        self.assertTrue({'IS_ENTITY_IN_AIR','IS_PED_JUMPING','IS_PED_FALLING','GET_ENTITY_SPEED_VECTOR','jump-task-predicate','jump-world-velocity-read','SET_ENTITY_VELOCITY','physical-velocity-setter'}<=names)
        self.assertEqual(next(r[2]for r in module.SUPER_JUMP if r[0]=='GET_ENTITY_SPEED_VECTOR'),3)
    def test_stable_original_span(self):
        self.assertEqual(module.verify(Reader([b'sandbox',b'sandbox']),0x10000,self.table,self.spans),['INVENTED_TEST_NATIVE'])
    def test_changed_span_is_not_qualification(self):
        with self.assertRaises(ValueError):module.verify(Reader([b'sandbox',b'changed']),0x10000,self.table,self.spans)
    def test_wrong_cells_fail_before_read(self):
        self.table['natives']['INVENTED_TEST_NATIVE']['args']=2
        with self.assertRaises(ValueError):module.verify(Reader([]),0x10000,self.table,self.spans)
    def test_wrong_digest_fail(self):
        with self.assertRaises(ValueError):module.verify(Reader([b'changed']),0x10000,self.table,self.spans)
    def test_internal_owner_helper_requires_complete_stable_bytes(self):
        spans=(('synthetic-owner-helper',0x20,None,7,hashlib.sha256(b'sandbox').hexdigest()),)
        self.assertEqual(module.verify(Reader([b'sandbox',b'sandbox']),0x10000,{},spans),['synthetic-owner-helper'])
        with self.assertRaises(ValueError):module.verify(Reader([b'sandbox',b'changed']),0x10000,{},spans)

class LoaderTlsTests(unittest.TestCase):
    def fixture(self):
        title,rva,bank=0x100000000,0x300,0xffff0000
        sites=((8,8),(32,1));original=bytearray(b'\xcc'*64);live=bytearray(original);thunks=bytearray()
        for reg in range(16):
            high,low=reg>>3,reg&7
            code=bytes((0x65,0x48|high<<2,0x8b,low<<3|4,0x25,0x58,0,0,0,0x48|high<<2|high,0x8d,0x80|low<<3|low))
            if low==4:code+=b'\x24'
            thunks.extend((code+struct.pack('<I',18*8)+b'\xc3').ljust(32,b'\0'))
        for offset,reg in sites:
            original[offset:offset+9]=bytes((0x65,0x48|(reg>>3)<<2,0x8b,(reg&7)<<3|4,0x25,0x58,0,0,0))
            live[offset:offset+9]=b'\xe8'+struct.pack('<i',bank+reg*32-(title+rva+offset+5))+b'\x0f\x1f\x40\x00'
        class Memory:
            def read(self,at,size):
                if at==bank and size==512:return bytes(thunks)
                if at==title+rva and size==64:return bytes(live)
                raise ValueError('Unexpected synthetic address')
        spans=(('invented-tls-function',rva,None,64,hashlib.sha256(original).hexdigest()),)
        return title,sites,live,thunks,Memory(),spans
    def test_declared_multiple_register_sites_need_complete_digest(self):
        title,sites,live,_,reader,spans=self.fixture();evidence=[]
        self.assertEqual(module.verify(reader,title,{},spans,tls_sites={spans[0][0]:sites},evidence=evidence),[spans[0][0]])
        self.assertEqual([e['register']for e in evidence],['r8','rcx'])
        self.assertTrue(all(e['verified_register_thunks']==16 for e in evidence))
        for offset in (0,7,17,63):
            live[offset]^=1
            with self.assertRaises(ValueError):module.verify(reader,title,{},spans,tls_sites={spans[0][0]:sites})
            live[offset]^=1
    def test_undeclared_missing_or_wrong_site_cannot_authorize(self):
        title,sites,_,_,reader,spans=self.fixture()
        for declared in (None,{}, {spans[0][0]:sites[:1]}, {spans[0][0]:((8,7),(32,1))}):
            with self.assertRaises(ValueError):module.verify(reader,title,{},spans,tls_sites=declared)
    def test_complete_bank_validation_rejects_other_register_corruption(self):
        title,sites,_,bank,reader,spans=self.fixture();bank[15*32]^=1
        with self.assertRaises(ValueError):module.verify(reader,title,{},spans,tls_sites={spans[0][0]:sites})

if __name__=='__main__':unittest.main()
