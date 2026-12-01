"""Original synthetic ItemDef composite and inherited-state fixtures."""
import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import feature_inventory_armor_expansion as subject


def leaf(key, parent=0, category=0):
    raw = bytearray(88); struct.pack_into('<II', raw, 0, key, parent)
    struct.pack_into('<I', raw, 0x18, category); return raw


def definition(key, state=0):
    return dict(item_id='0x01020304', native_owner=0, runtime_key=f'0x{key:08X}', runtime_state=f'0x{state:08X}')


class Tests(unittest.TestCase):
    def test_compiled_preset_reaches_armor_inherited_state(self):
        rows = subject.expand([definition(10)], {10: b''},
                              {20: leaf(20, 21, 0xf8bb65be), 21: leaf(21)},
                              lambda _: [(20, 0)], lambda k: {0x44e21c90} if k == 21 else set())
        self.assertEqual(rows[0]['root_kind'], 'preset')
        self.assertEqual(rows[0]['armor_leaves'][0]['state'], '0x44E21C90')
        self.assertTrue(rows[0]['armor_leaves'][0]['state_available'])

    def test_ambiguous_leaf_and_preset_refuses(self):
        with self.assertRaises(subject.live.Refusal):
            subject.expand([definition(10, 77)], {10: b''}, {10: leaf(10, category=0xf8bb65be)},
                           lambda _: [], lambda _: {77})

    def test_unavailable_state_does_not_become_valid(self):
        rows = subject.expand([definition(10, 88)], {}, {10: leaf(10, category=0xf8bb65be)}, lambda _: [], lambda _: {77})
        self.assertFalse(rows[0]['armor_leaves'][0]['state_available'])
        self.assertEqual(len(rows[0]['invalid_states']), 1)

    def test_missing_child_is_explicit_unresolved(self):
        rows = subject.expand([definition(10)], {10: b''}, {}, lambda _: [(90, 0)], lambda _: set())
        self.assertEqual(rows[0]['unresolved'], ['0x0000005A'])

    def test_preset_cycle_refuses(self):
        with self.assertRaises(subject.live.Refusal):
            subject.expand([definition(10)], {10: b'', 20: b''}, {}, lambda k: [(20 if k == 10 else 10, 0)], lambda _: set())

    def test_leaf_parent_cycle_refuses(self):
        with self.assertRaises(subject.live.Refusal):
            subject.expand([definition(10)], {}, {10: leaf(10, 20), 20: leaf(20, 10)}, lambda _: [], lambda _: set())


if __name__ == '__main__': unittest.main()
