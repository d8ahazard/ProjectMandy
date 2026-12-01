"""Synthetic registry fixtures; no process/native access or game data."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import feature_inventory_definitions as subject


class Reader:
    def __init__(self, mutate=False):
        self.header = struct.pack('<IIQ', 2, 0, 0x2000)
        self.rows = bytearray([128] * (2 * 528))
        self.mutate, self.reads = mutate, 0

    def add(self, key, kit=0x1234, state=0x5678, group=None, slot=0):
        group = ((key >> 7) & 1) if group is None else group
        start = group * 528
        self.rows[start + slot] = key & 127
        at = start + 16 + slot * 32
        self.rows[at:at + 32] = bytes(32)
        struct.pack_into('<I', self.rows, at, key)
        self.rows[at + 12] = 1
        struct.pack_into('<II', self.rows, at + 16, kit, state)

    def read(self, address, size):
        self.reads += 1
        raw = self.header if address == 0x1000 else bytes(self.rows)
        if self.mutate and self.reads == 4:
            raw = bytes([raw[0] ^ 1]) + raw[1:]
        if len(raw) != size:
            raise ValueError('Unexpected fixture read')
        return raw


class Tests(unittest.TestCase):
    def test_exact_pair_join_not_hash_or_state_guess(self):
        reader = Reader(); reader.add(0x180)
        result = subject.collect_table(reader, 0x1000, [(0x1234, 0x5678)])
        self.assertEqual(result['armortorso_matches'], 1)
        self.assertEqual(result['entries'][0]['item_id'], '0x00000180')
        self.assertFalse(result['armor_protection_verified'])
        self.assertFalse(result['ownership_verified'])
        self.assertEqual(subject.collect_table(reader, 0x1000, [(0x1234, 1)])['armortorso_matches'], 0)

    def test_unreachable_displacement_refused(self):
        reader = Reader(); reader.add(0x180, group=0)
        with self.assertRaises(subject.live.Refusal): subject.collect_table(reader, 0x1000)

    def test_duplicate_refused(self):
        reader = Reader(); reader.add(0x180); reader.add(0x180, slot=1)
        with self.assertRaises(subject.live.Refusal): subject.collect_table(reader, 0x1000)

    def test_moving_table_refused(self):
        reader = Reader(True); reader.add(0x180)
        with self.assertRaises(subject.live.Refusal): subject.collect_table(reader, 0x1000)

    def test_non_power_of_two_refused(self):
        reader = Reader(); reader.header = struct.pack('<IIQ', 3, 0, 0x2000)
        with self.assertRaises(subject.live.Refusal): subject.collect_table(reader, 0x1000)


if __name__ == '__main__': unittest.main()
