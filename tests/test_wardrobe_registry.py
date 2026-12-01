"""Synthetic registry/state/ancestry fixtures; no target process is opened."""
from pathlib import Path
import struct
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe.registry import collect, item_definitions


class RegistryTests(unittest.TestCase):
    def fixture(self):
        blocks = {}; flat = bytearray(264); groups = bytearray(b'\x80' * 208)
        for index, (key, parent, states, pedtype) in enumerate((
                (0x100, 0x101, [0x200], None), (0x101, 0, [0x201], 0x6d155a1b),
                (0x102, 0, [], 0x1c2b2213))):
            row = memoryview(flat)[index * 88:(index + 1) * 88]
            struct.pack_into('<IIIIQ', row, 0, key, parent, 0, len(states), 0x30000 + index * 0x1000)
            struct.pack_into('<I', row, 0x18, 0x400)
            data = bytearray(len(states) * 184)
            for i, state in enumerate(states): struct.pack_into('<I', data, i * 184, state)
            if states: blocks[0x30000 + index * 0x1000] = bytes(data)
            if pedtype is not None:
                struct.pack_into('<Q', row, 0x30, 0x40000 + index * 0x1000)
                struct.pack_into('<H', row, 0x38, 1)
                blocks[0x40000 + index * 0x1000] = struct.pack('<IIIIQ', 0x3a57a0fc, 0, 0, 1, 0x50000 + index * 0x1000)
                blocks[0x50000 + index * 0x1000] = struct.pack('<I', pedtype)
            groups[index] = key & 127
            struct.pack_into('<III', groups, 16 + index * 12, key, index, 0)
        blocks[0x20000] = bytes(flat)
        header = bytearray(48); struct.pack_into('<Q', header, 16, 0x20000)
        bucket = SimpleNamespace(stride=88, records=3, count=1, groups=groups, header=header, stable=lambda: None)
        class Reader:
            def read(self, address, size):
                raw = blocks[address]
                if len(raw) != size: raise ValueError('Synthetic incorrect read span')
                return raw
        return blocks, bucket, Reader()

    def test_inherited_states_and_gender_do_not_claim_fit_or_ownership(self):
        _, bucket, reader = self.fixture()
        rows = {r['key']: r for r in collect(reader, bucket)}
        row = rows['0x00000100']
        self.assertEqual(row['body'], 'female')
        self.assertEqual(row['state_keys'], ['0x00000200', '0x00000201'])
        self.assertEqual(row['state_sources']['0x00000201'], '0x00000101')
        self.assertTrue(row['ancestry_complete'])
        self.assertFalse(row['compatible']); self.assertFalse(row['ownership_known'])
        self.assertEqual(rows['0x00000102']['body'], 'male')

    def test_unresolved_parent_is_explicit_not_fabricated(self):
        blocks, bucket, reader = self.fixture()
        flat = bytearray(blocks[0x20000]); struct.pack_into('<I', flat, 4, 0x999)
        blocks[0x20000] = bytes(flat)
        row = collect(reader, bucket)[0]
        self.assertFalse(row['ancestry_complete']); self.assertEqual(row['body'], 'unknown')

    def test_requested_subset_keeps_inherited_state_proof(self):
        _, bucket, reader = self.fixture()
        rows = collect(reader, bucket, keys={0x100})
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]['state_keys'], ['0x00000200', '0x00000201'])
        self.assertEqual(rows[0]['body'], 'female')

    def test_item_definition_maps_distinct_inventory_and_kit_keys(self):
        base = 0x100000; header = struct.pack('<IIQ', 1, 0, 0x20000)
        group = bytearray(b'\x80' * 528); group[0] = 0x123 & 127
        struct.pack_into('<I', group, 16, 0x123)
        group[28] = 1
        struct.pack_into('<II', group, 32, 0x999, 0x777)
        blocks = {base + 0xab567b8: header, 0x20000: bytes(group)}
        reader = SimpleNamespace(read=lambda address, size: blocks[address] if len(blocks[address]) == size else b'')
        rows = item_definitions(reader, base, {0x123, 0x456})
        self.assertEqual(rows[0x123], {'item_hash': '0x00000123', 'native_owner': 0,
            'runtime_key': '0x00000999', 'runtime_state': '0x00000777'})
        self.assertIsNone(rows[0x456])

    def test_changed_item_definition_table_is_rejected(self):
        base = 0x100000; header = struct.pack('<IIQ', 1, 0, 0x20000)
        reads = 0
        def read(address, size):
            nonlocal reads
            if address == base + 0xab567b8: return header
            reads += 1
            return b'\x80' * size if reads == 1 else b'\x81' * size
        with self.assertRaisesRegex(ValueError, 'changed'):
            item_definitions(SimpleNamespace(read=read), base, {0x123})

    def test_cycle_and_ambiguous_index_are_rejected(self):
        blocks, bucket, reader = self.fixture()
        flat = bytearray(blocks[0x20000]); struct.pack_into('<I', flat, 4, 0x100)
        blocks[0x20000] = bytes(flat)
        with self.assertRaisesRegex(ValueError, 'Cyclic'): collect(reader, bucket)
        _, bucket, reader = self.fixture()
        struct.pack_into('<I', bucket.groups, 20, 100)
        with self.assertRaisesRegex(ValueError, 'invalid'): collect(reader, bucket)

    def test_changes_and_unbounded_states_are_rejected(self):
        blocks, bucket, reader = self.fixture()
        reads = 0; original = reader.read
        def changed(address, size):
            nonlocal reads
            if address == 0x20000:
                reads += 1
                if reads == 2: return bytes(size)
            return original(address, size)
        reader.read = changed
        with self.assertRaisesRegex(ValueError, 'registry changed'): collect(reader, bucket)
        blocks, bucket, reader = self.fixture()
        flat = bytearray(blocks[0x20000]); struct.pack_into('<I', flat, 12, 129)
        blocks[0x20000] = bytes(flat)
        with self.assertRaisesRegex(ValueError, 'bounds'): collect(reader, bucket)


if __name__ == '__main__': unittest.main()
