"""Invented memory layouts for the original preparation metadata exporter."""
import json
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_catalog.itemdb import collect, MetadataInvalid, MetadataNotReady


TITLE = 0x140000000


class Memory:
    def __init__(self):
        self.parts = {}; self.calls = []; self.change_root = False
        self.root = 0x20000; self.labels = 0x21000; self.groups = 0x22000
        self.values = 0x23000; self.table = 0x24000
        self.put(TITLE + 0xabb75a0, struct.pack('<Q', self.root))
        self.put(self.root + 0x110, struct.pack('<QH6x', self.labels, 1))
        rows = bytearray(48); struct.pack_into('<I', rows, 0, 0x201)
        struct.pack_into('<QH', rows, 16, self.groups, 2); self.put(self.labels, rows)
        groups = bytearray(48)
        struct.pack_into('<I4xQH', groups, 0, 0x1e32a1bb, self.values, 1)
        struct.pack_into('<I4xQH', groups, 24, 0x73186832, self.values + 4, 2)
        self.put(self.groups, groups); self.put(self.values, struct.pack('<III', 0xabc123, 0xdef456, 0xfed321))
        self.put(TITLE + 0xab567b8, struct.pack('<I4xQ', 2, self.table))
        table = bytearray(1056); table[:16] = b'\x80' * 16; table[528:544] = b'\x80' * 16
        table[0] = 1; struct.pack_into('<I', table, 16, 0x201)
        table[28] = 1; struct.pack_into('<II', table, 32, 0x456789, 0x987654)
        self.put(self.table, table)

    def put(self, address, raw): self.parts[address] = bytes(raw)

    def read(self, address, size):
        if self.change_root and address == TITLE + 0xabb75a0 and self.calls:
            return struct.pack('<Q', self.root + 8)
        self.calls.append((address, size))
        for start, raw in self.parts.items():
            if start <= address and address + size <= start + len(raw):
                return raw[address-start:address-start+size]
        raise AssertionError(f'Unexpected synthetic memory read {address:x}+{size:x}')


class ItemDefinitionsTests(unittest.TestCase):
    def test_complete_exact_mapping_preserves_distinct_item_and_garment_keys(self):
        memory = Memory(); result = collect(memory, TITLE)
        self.assertTrue(result['complete']); self.assertEqual(len(result['items']), 1)
        item = result['items'][0]
        self.assertEqual(item['item_key'], '0x00000201')
        self.assertEqual(item['primary_label_key'], '0x00abc123')
        self.assertEqual(item['qualifier_labels']['0x73186832'], ['0x00def456', '0x00fed321'])
        self.assertEqual(item['appearance_pairs'], [dict(native_key='0x00456789', state='0x00987654',
            native_owner=0, source='registered_item_definition')])
        self.assertNotEqual(item['item_key'], item['appearance_pairs'][0]['native_key'])
        self.assertNotIn('compatible', json.dumps(result))
        self.assertNotIn('address', json.dumps(result)); self.assertNotIn('pid', json.dumps(result))

    def test_null_root_is_bounded_readiness_not_successful_empty_catalog(self):
        memory = Memory(); memory.put(TITLE + 0xabb75a0, bytes(8))
        with self.assertRaises(MetadataNotReady): collect(memory, TITLE)
        self.assertEqual(len(memory.calls), 1)

    def test_missing_appearance_registration_is_not_ready(self):
        memory = Memory(); memory.put(TITLE + 0xab567b8, bytes(16))
        with self.assertRaises(MetadataNotReady): collect(memory, TITLE)

    def test_stale_root_discards_entire_generation(self):
        memory = Memory(); memory.change_root = True
        with self.assertRaisesRegex(MetadataInvalid, 'changed'): collect(memory, TITLE)

    def test_duplicate_label_type_rejected(self):
        memory = Memory(); groups = bytearray(memory.parts[memory.groups])
        struct.pack_into('<I', groups, 24, 0x1e32a1bb); memory.put(memory.groups, groups)
        with self.assertRaisesRegex(MetadataInvalid, 'duplicate'): collect(memory, TITLE)

    def test_unbounded_label_values_rejected(self):
        memory = Memory(); groups = bytearray(memory.parts[memory.groups])
        struct.pack_into('<H', groups, 16, 257); memory.put(memory.groups, groups)
        with self.assertRaisesRegex(MetadataInvalid, 'unbounded'): collect(memory, TITLE)

    def test_non_power_of_two_appearance_capacity_rejected(self):
        memory = Memory(); memory.put(TITLE + 0xab567b8, struct.pack('<I4xQ', 3, memory.table))
        with self.assertRaisesRegex(MetadataInvalid, 'power-of-two'): collect(memory, TITLE)

    def test_wrong_control_or_duplicate_item_refused(self):
        memory = Memory(); table = bytearray(memory.parts[memory.table]); table[0] = 7
        memory.put(memory.table, table)
        with self.assertRaisesRegex(MetadataInvalid, 'ambiguous or invalid'): collect(memory, TITLE)

    def test_unreachable_displaced_item_refused(self):
        memory = Memory(); table = bytearray(memory.parts[memory.table])
        table[0] = 128; table[528] = 1; table[544:576] = table[16:48]
        memory.put(memory.table, table)
        with self.assertRaisesRegex(MetadataInvalid, 'not reachable'): collect(memory, TITLE)

    def test_budget_and_incomplete_reads_refuse_publication(self):
        with self.assertRaisesRegex(MetadataInvalid, 'budget'): collect(Memory(), TITLE, byte_limit=16)
        with self.assertRaisesRegex(MetadataInvalid, 'incomplete'): collect(lambda a, n: b'', TITLE)

    def test_label_only_rows_do_not_acquire_appearance_or_ownership(self):
        memory = Memory(); table = bytearray(memory.parts[memory.table]); table[0] = 2
        struct.pack_into('<I', table, 16, 0x202)
        memory.put(memory.table, table); result = collect(memory, TITLE)
        self.assertEqual(result['items'][0]['appearance_pairs'], [])
        self.assertFalse(result['items'][1]['label_definition_present'])
        self.assertEqual(result['counts']['appearance_definitions'], 1)

    def test_allocated_but_empty_appearance_table_is_not_ready(self):
        memory = Memory(); table = bytearray(memory.parts[memory.table]); table[:16] = b'\x80' * 16
        memory.put(memory.table, table)
        with self.assertRaisesRegex(MetadataNotReady, 'allocated'): collect(memory, TITLE)


if __name__ == '__main__': unittest.main()
