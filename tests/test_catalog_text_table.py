from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.text_table import parse


def invented():
    data = bytearray(256); data[16:21] = b'0DRPz'
    struct.pack_into('<Q', data, 0x38, 0x50000060); struct.pack_into('<H', data, 0x4c, 3)
    for i, (kind, size, at) in enumerate(((0xa8478889, 16, 0x90), (0x101, 16, 0xa0), (0x10, 32, 0xb0))):
        struct.pack_into('<IIQ', data, 0x60+i*16, kind, size, 0x50000000|at)
    struct.pack_into('<Q', data, 0x98, 3)
    struct.pack_into('<IIQ', data, 0xa0, 1234, 0, 1)
    data[0xb0:0xb0+16] = b'Invented label!\0\0'
    return data


class TextTableTests(unittest.TestCase):
    def test_exact_label_ref_and_utf8(self):
        value = parse(invented()); self.assertEqual(value['labels'], {1234: 'Invented label!'})
        self.assertEqual(value['mapped_references'], 1)

    def test_bad_reference_and_truncated_blob_refuse(self):
        data = invented(); struct.pack_into('<Q', data, 0x98, (1000 << 20)|3)
        with self.assertRaises(ValueError): parse(data)
        with self.assertRaises(ValueError): parse(invented()[:180])

    def test_reference_cannot_name_another_kind_of_block(self):
        data = invented(); struct.pack_into('<Q', data, 0x98, 2)
        with self.assertRaisesRegex(ValueError, 'string-blob'): parse(data)


if __name__ == '__main__': unittest.main()
