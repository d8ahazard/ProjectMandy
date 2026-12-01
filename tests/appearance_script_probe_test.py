"""Synthetic decoder cases only; no external SDK or title bytes required."""
import importlib.util
from pathlib import Path
import struct
import sys
import unittest

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
spec = importlib.util.spec_from_file_location('script_probe', TOOLS / 'appearance_script_probe.py')
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


def synthetic_metadata(change=None):
    lengths = [2] * 530
    lengths[139] = 8
    if change:
        lengths[change[0]] = change[1]
    return 'kCaseLength{{\n' + ','.join(map(str, lengths)) + '\n}};'


class DecoderTest(unittest.TestCase):
    def test_external_metadata_shape(self):
        lengths = probe.instruction_lengths(synthetic_metadata())
        self.assertEqual((len(lengths), lengths[139], lengths[144]), (530, 8, 2))

    def test_reject_bad_metadata(self):
        for text in ('', 'kCaseLength{{2}};', synthetic_metadata((5, 0)),
                     synthetic_metadata((5, 19)), synthetic_metadata((139, 2))):
            with self.subTest(text=text[:30]), self.assertRaises(ValueError):
                probe.instruction_lengths(text)

    def test_plain_operands_and_offset(self):
        self.assertEqual(probe.decode(b'xx' + struct.pack('<H', 1) + b'abc', 2, False, [2, 5]),
                         {'offset': 2, 'case': 1, 'length': 5, 'operand': '616263'})

    def test_obfuscated_round_trip(self):
        # Independently construct a synthetic instruction using inverse modular operations.
        case, payload = 1, bytes(range(16))
        keys = bytes((0x85, 0x94, 0xa7, 0xb6, 0xc1, 0xd0, 0xe3, 0xf2,
                      0x0d, 0x1c, 0x2f, 0x3e, 0x49, 0x58, 0x6b, 0x7a))
        raw = (case * pow(0x3315, -1, 65536)) & 0xffff
        encoded = bytes((((value * pow(0x6d, -1, 256)) & 255) ^ key)
                        for value, key in zip(payload, keys))
        self.assertEqual(probe.decode(struct.pack('<H', raw) + encoded, 0, True, [2, 18])['operand'],
                         payload.hex())

    def test_reject_bounds_and_unknown_opcode(self):
        for data, at, lengths in ((b'', 0, [2]), (b'\0\0', -1, [2]),
                                   (b'\1\0', 0, [2]), (b'\0\0', 1, [2]),
                                   (b'\0\0', 0, [0]), (b'\0\0', 0, [3]),
                                   (bytes(32), 0, [19])):
            with self.subTest(data=data, at=at, lengths=lengths):
                self.assertIsNone(probe.decode(data, at, False, lengths))


if __name__ == '__main__':
    unittest.main()
