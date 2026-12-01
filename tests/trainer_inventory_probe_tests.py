"""Original synthetic runtime GUID fixtures; no process access."""
import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import feature_inventory_probe as subject


class Reader:
    def __init__(self):
        self.blocks = {0x1060: struct.pack('<IIQ', 1, 0, 0x2000)}
        row = bytearray(400); row[:16] = bytes([128] * 16); row[0] = 3
        self.first, self.second = 0x123456789ABCDEF0, 0xFEDCBA9876543210
        struct.pack_into('<QQQ', row, 16, self.first, self.second, 0x3000)
        self.blocks[0x2000] = row
        record = bytearray(0x48)
        struct.pack_into('<QQ', record, 0x20, self.first, self.second)
        struct.pack_into('<Q', record, 0x38, 0x4000)
        struct.pack_into('<I', record, 0x40, 7); record[0x44] = 3
        self.blocks[0x3000] = record
        self.blocks[0x4000] = struct.pack('<III', 0, 0, 0x10203040)
        self.reads = 0

    def read(self, address, size):
        self.reads += 1
        raw = bytes(self.blocks[address])
        if len(raw) != size: raise ValueError('Unexpected synthetic read')
        return raw


class Tests(unittest.TestCase):
    def test_public_guid_native_dword_order(self):
        self.assertEqual(subject.public_guid(0x123456789ABCDEF0, 0xFEDCBA9876543210),
                         [0x12345678, 0x9ABCDEF0, 0xFEDCBA98, 0x76543210])

    def test_actual_record_guid_and_equipped_bit(self):
        rows = subject.guid_rows(Reader(), 0x1000)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]['public_guid_dwords'][0], '0x12345678')
        self.assertTrue(rows[0]['equipped'])
        self.assertEqual(rows[0]['definition_field_8'], '0x10203040')

    def test_map_record_identity_mismatch_refuses(self):
        reader = Reader(); reader.blocks[0x3000][0x20] ^= 1
        with self.assertRaises(subject.live.Refusal): subject.guid_rows(reader, 0x1000)

    def test_zero_half_guid_is_not_saved64_conversion(self):
        reader = Reader(); struct.pack_into('<Q', reader.blocks[0x2000], 24, 0)
        with self.assertRaises(subject.live.Refusal): subject.guid_rows(reader, 0x1000)

    def test_changing_record_refuses(self):
        class MovingReader(Reader):
            def read(self, address, size):
                raw = super().read(address, size)
                if self.reads == 5: raw = bytes([raw[0] ^ 1]) + raw[1:]
                return raw
        with self.assertRaises(subject.live.Refusal): subject.guid_rows(MovingReader(), 0x1000)


if __name__ == '__main__': unittest.main()
