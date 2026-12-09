"""Invented bytes only; original span metadata does not imply live acceptance."""
import hashlib,sys,unittest
from types import SimpleNamespace
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import vehicle_hop_qualification as module

class QualificationTests(unittest.TestCase):
    def test_driver_is_actual_component_selector_not_guessed_seat(self):
        names={row[0]for row in module.SPANS}
        self.assertEqual(len(names),len(module.SPANS));self.assertEqual(len(names),23)
        self.assertTrue({'GET_DRIVER_OF_VEHICLE','vehicle-driver-query','vehicle-driver-component','vehicle-seat-component','vehicle-driver-seat'}<=names)
        self.assertNotIn('GET_PED_IN_VEHICLE_SEAT',names)
        self.assertEqual(next(row[2]for row in module.SPANS if row[0]=='GET_DRIVER_OF_VEHICLE'),2)
    def test_hop_does_not_qualify_persistent_or_task_writes(self):
        names={row[0]for row in module.SPANS}
        self.assertFalse({'SET_ENTITY_COLLISION','FREEZE_ENTITY_POSITION','SET_VEHICLE_GRAVITY','CLEAR_PED_TASKS','SET_ENTITY_COORDS'}&names)
        self.assertTrue({'SET_ENTITY_VELOCITY','GET_ENTITY_SPEED_VECTOR','jump-air-state','physical-velocity-setter'}<=names)
    def test_stable_body_and_exact_binding(self):
        data=b'invented';spans=(('TEST',0x20,2,len(data),hashlib.sha256(data).hexdigest()),)
        table={'natives':{'TEST':{'rva':'0x20','args':2}}}
        def read(address,size):self.assertEqual((address,size),(0x1020,len(data)));return data
        self.assertEqual(module.verify(SimpleNamespace(read=read),0x1000,table,spans),['TEST'])
        table['natives']['TEST']['args']=3
        with self.assertRaises(ValueError):module.verify(SimpleNamespace(read=read),0x1000,table,spans)
    def test_changed_body_rejected(self):
        source=iter((b'invented',b'changed!'));spans=(('internal',0x20,None,8,hashlib.sha256(b'invented').hexdigest()),)
        with self.assertRaises(ValueError):module.verify(SimpleNamespace(read=lambda *_:next(source)),0x1000,{},spans)

if __name__=='__main__':unittest.main()
