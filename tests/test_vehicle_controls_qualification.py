"""Synthetic qualification failures, without recovered game fixtures."""
import hashlib
from pathlib import Path
from types import SimpleNamespace
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import vehicle_controls_qualification as controls

class VehicleControlQualificationTests(unittest.TestCase):
    def test_groups_do_not_grant_flight_or_persistent_physics(self):
        for group in (controls.BOOST,controls.REPAIR,controls.UPRIGHT,controls.CLEAN):
            self.assertEqual(len(group),len({row[0] for row in group}))
            self.assertFalse({'SET_VEHICLE_GRAVITY','SET_ENTITY_COLLISION','FREEZE_ENTITY_POSITION'} & {row[0] for row in group})
        self.assertEqual([row[2] for row in controls.UPRIGHT if row[0]=='SET_VEHICLE_ON_GROUND_PROPERLY'],[5])
    def test_world_direction_is_not_forward_speed_override(self):
        self.assertEqual({row[0] for row in controls.BOOST},{'GET_ENTITY_FORWARD_VECTOR','vehicle-forward-vector'})
    def test_argument_shape_mismatch_blocks_before_read(self):
        data=b'invented';spans=(('NATIVE',0x20,5,len(data),hashlib.sha256(data).hexdigest()),)
        def no_read(*_):self.fail('bad cell shape must not qualify by matching bytes')
        with self.assertRaises(ValueError):controls.verify(SimpleNamespace(read=no_read),0x1000,{'natives':{'NATIVE':{'rva':'0x20','args':4}}},spans)
    def test_body_drift_between_reads_is_refused(self):
        data=b'invented';stream=iter((data,b'changed!'));spans=(('internal',0x20,None,len(data),hashlib.sha256(data).hexdigest()),)
        with self.assertRaises(ValueError):controls.verify(SimpleNamespace(read=lambda *_:next(stream)),0x1000,{},spans)

if __name__=='__main__':unittest.main()
