"""Source integration regression for the serialized ScriptMain wake service.

Entity-creation context is a separate host capability and must not suppress
ordinary PAD cleanup or camera readbacks on otherwise eligible callbacks.
"""
from pathlib import Path
import re
import unittest

ROOT=Path(__file__).resolve().parents[1]

class CameraWakeCallbackTests(unittest.TestCase):
    def service(self):
        source=(ROOT/'src/trainer/plugin.cpp').read_text(encoding='utf-8')
        loop=source.index('while(!host->is_blocked())')
        body=source[loop:source.index('auto keys=menu_input.take',loop)]
        call=re.search(r'diagnostic_camera_wake->advance\((.*?)\);',body,re.S)
        self.assertIsNotNone(call,'Existing wake must be serviced before input/transport work')
        return re.sub(r'\s+','',call.group(1)),source,loop

    def test_regular_callback_does_not_require_entity_creation_permission(self):
        call,_,_=self.service()
        self.assertEqual(call,'GetTickCount64(),true,diagnostic_camera_motion_idle()')
        self.assertNotIn('script_owner_tick',call)
        self.assertNotIn('host_owner_tick_available',call)

    def test_only_one_service_precedes_new_input(self):
        _,source,loop=self.service()
        self.assertEqual(source.count('diagnostic_camera_wake->advance('),1)
        self.assertLess(source.index('diagnostic_camera_wake->advance(',loop),source.index('auto keys=menu_input.take',loop))

    def test_effect_qualification_and_diagnostic_admission_remain_separate(self):
        source=(ROOT/'src/trainer/plugin.cpp').read_text(encoding='utf-8')
        construct=source.index('diagnostic_camera_wake=std::make_unique<CameraWakeController>')
        block=source[construct:source.index(';',construct)]
        self.assertIn('feature_qualification.camera_aim_verified',block)
        self.assertIn('sandbox_process_token',block)
        dispatch=source[source.index('if(value.starts_with("tests.camera."))'):]
        self.assertLess(dispatch.index('if(!diagnostic_action_lease.enabled())'),dispatch.index('value=="tests.camera.wake"'))

if __name__=='__main__':unittest.main()
