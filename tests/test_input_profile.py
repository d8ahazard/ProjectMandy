import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from input_profile import select_input_environment

class InputProfileChecks(unittest.TestCase):
    def test_no_controller_uses_existing_keyboard_path(self):
        env,receipt=select_input_environment({},present=False,independent_prompts=True)
        self.assertEqual(env,{'VICTORY_PROMPTS':'keyboard'})
        self.assertTrue(receipt['keyboard_prompt_hook_expected'])
    def test_connected_controller_keeps_auto(self):
        env,receipt=select_input_environment({},present=True,independent_prompts=True)
        self.assertEqual(env,{'VICTORY_PROMPTS':'gamepad'})
        self.assertFalse(receipt['keyboard_requested'])
    def test_unknown_detection_preserves(self):
        env,receipt=select_input_environment({'other':'value'},present=None)
        self.assertEqual(env,{'other':'value'})
        self.assertFalse(receipt['changed'])
    def test_explicit_mode_and_custom_bindings_survive(self):
        native={'VICTORY_CONTROLS':'dualsense','VICTORY_MNK_BINDINGS':'private.json'}
        env,receipt=select_input_environment(native,present=False)
        self.assertEqual(env,native)
        self.assertFalse(receipt['changed'])
        env,receipt=select_input_environment(native,'keyboard',True,True)
        self.assertEqual(env['VICTORY_MNK_BINDINGS'],'private.json')
        self.assertEqual(env['VICTORY_CONTROLS'],'dualsense')
        self.assertFalse(receipt['keyboard_prompt_hook_expected'])
    def test_override_is_explicit_and_input_not_mutated(self):
        native={}
        env,_=select_input_environment(native,'keyboard',True,True)
        self.assertEqual(native,{})
        self.assertEqual(env['VICTORY_PROMPTS'],'keyboard')
        with self.assertRaises(ValueError):select_input_environment({},'bad',False)
    def test_unsupported_host_does_not_force_keyboard_devices(self):
        env,receipt=select_input_environment({},present=False)
        self.assertEqual(env,{})
        self.assertFalse(receipt['changed'])

if __name__=='__main__':unittest.main()
