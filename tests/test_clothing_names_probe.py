"""Synthetic ItemDB/native-pair joins; no process handles or game payloads."""
from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import clothing_names_probe as probe


class Memory:
    def __init__(self): self.parts = {}; self.mutate = None; self.calls = {}
    def put(self, at, data): self.parts[at] = bytes(data)
    def read(self, at, size):
        self.calls[at] = self.calls.get(at, 0) + 1
        for begin, data in self.parts.items():
            if begin <= at and at + size <= begin + len(data):
                value = data[at-begin:at-begin+size]
                return bytes([value[0] ^ 1]) + value[1:] if at == self.mutate and self.calls[at] > 1 else value
        raise probe.live.Refusal('Unavailable synthetic memory')


def fixture():
    memory = Memory(); title = 0x10000000
    memory.put(title + 0xabb75a0, struct.pack('<Q', 0x20000))
    memory.put(0x20110, struct.pack('<QH', 0x30000, 1) + bytes(6))
    row = bytearray(48); struct.pack_into('<I', row, 0, 7); struct.pack_into('<QH', row, 16, 0x40000, 2)
    memory.put(0x30000, row)
    groups = bytearray(48)
    for index, (kind, address) in enumerate(((0x1e32a1bb, 0x50000), (0x73186832, 0x50010))):
        struct.pack_into('<I', groups, index*24, kind); struct.pack_into('<QH', groups, index*24+8, address, 1)
    memory.put(0x40000, groups); memory.put(0x50000, struct.pack('<I', 9)); memory.put(0x50010, struct.pack('<I', 10))
    return memory, title


class ClothingNameProbe(unittest.TestCase):
    def test_exact_typed_metadata_and_stale_revalidation(self):
        memory, title = fixture()
        self.assertEqual(probe.label_metadata(memory, title, {7, 8}), {7: {0x1e32a1bb: 9, 0x73186832: 10}})
        memory, title = fixture(); memory.mutate = 0x50000
        with self.assertRaisesRegex(probe.live.Refusal, 'changed'):
            probe.label_metadata(memory, title, {7})
        with self.assertRaisesRegex(probe.live.Refusal, '384'):
            probe.label_metadata(memory, title, set(range(385)))

    def test_pair_alias_does_not_rename_other_states_and_conflicts_stay_ambiguous(self):
        bindings = [dict(key='0x1', category='0x2', native_item_id='0x7', state='0x3',
                         label_scope='exact_native_appearance_pair', native_binding_verified=True, native_owner=0)]
        labels = {7: {0x1e32a1bb: 9, 0x73186832: 10}}
        capture = {'text_qualified': True, 'nodes': [dict(key='0x9', text='Synthetic dress', text_qualified=True),
                                                    dict(key='0xa', text='Synthetic red', text_qualified=True)]}
        rows, missing, ambiguous = probe.resolved_rows(bindings, labels, capture)
        self.assertEqual((len(rows), len(missing), len(ambiguous)), (1, 0, 0))
        self.assertEqual(rows[0]['state'], '0x3'); self.assertFalse(rows[0]['visual_color_verified'])
        capture['nodes'].append(dict(key='0x9', text='Conflicting text', text_qualified=True))
        rows, missing, ambiguous = probe.resolved_rows(bindings, labels, capture)
        self.assertEqual((len(rows), len(missing), len(ambiguous)), (0, 0, 1))

    def test_missing_itemdb_name_remains_unresolved(self):
        binding = dict(key='0x1', category='0x2', native_item_id='0x7', label_scope='exact_item_key')
        rows, missing, ambiguous = probe.resolved_rows([binding], {}, {'text_qualified': True, 'nodes': []})
        self.assertEqual((len(rows), len(missing), len(ambiguous)), (0, 1, 0))


if __name__ == '__main__': unittest.main()
