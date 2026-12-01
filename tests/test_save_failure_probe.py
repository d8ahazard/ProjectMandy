"""Synthetic scalar decoding only; never opens a process."""
import importlib.util
from pathlib import Path
import struct
import sys
import unittest

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
spec = importlib.util.spec_from_file_location('save_failure_probe', TOOLS / 'save_failure_probe.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class SaveFailureScalars(unittest.TestCase):
    def blocks(self, code=9, slot=15, pending=1, index=2):
        error = bytearray(44)
        pump = bytearray(16)
        struct.pack_into('<I', error, 0, code)
        struct.pack_into('<I', error, 40, slot)
        pump[0] = pending
        struct.pack_into('<i', pump, 12, index)
        return bytes(error), b'\x01', bytes(pump)

    def test_known_branch_and_fields(self):
        result = module.decode_scalars(*self.blocks())
        self.assertEqual(result['save_error_enum'], 9)
        self.assertIn('queue-start', result['save_error_branch'])
        self.assertEqual(result['header_slot_word'], 15)
        self.assertEqual(result['header_autosave_byte'], 1)
        self.assertEqual(result['pump_object_index'], 2)
        self.assertIsNone(result['hresult'])

    def test_unknown_value_is_not_invented_hresult(self):
        result = module.decode_scalars(*self.blocks(code=0x80830002, slot=0xffffffff, index=-1))
        self.assertEqual(result['save_error_enum_hex'], '0x80830002')
        self.assertIn('No branch classification', result['save_error_branch'])
        self.assertEqual(result['header_slot_word'], 0xffffffff)
        self.assertEqual(result['pump_object_index'], -1)
        self.assertIsNone(result['hresult'])

    def test_wrong_block_sizes_rejected(self):
        blocks = self.blocks()
        for index in range(3):
            bad = list(blocks)
            bad[index] = bad[index][:-1]
            with self.assertRaises(ValueError):
                module.decode_scalars(*bad)


if __name__ == '__main__':
    unittest.main()
