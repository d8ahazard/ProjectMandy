"""Original synthetic memory fixtures; no title data or live process required."""
import importlib.util
from pathlib import Path
import struct
import unittest

spec = importlib.util.spec_from_file_location('probe', Path(__file__).resolve().parents[1] / 'tools/appearance_live_probe.py')
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class Memory:
    def __init__(self):
        self.parts = {}

    def put(self, address, value):
        self.parts[address] = bytes(value)

    def read(self, address, size):
        for start, value in self.parts.items():
            if start <= address and address + size <= start + len(value):
                return value[address - start:address - start + size]
        raise probe.Refusal('Synthetic unmapped range')


def fixture():
    memory, base = Memory(), 0x10000000
    memory.put(base + probe.PRESET_ROOT, struct.pack('<Q', 0x30000000))
    memory.put(base + probe.LEAF_ROOT, struct.pack('<Q', 0x40000000))
    for owner in (0, 1):
        for root, stride, records in [(0x30000000, 80, [11, 22]), (0x40000000, 88, [33])]:
            group = root + 0x1000 + owner * 0x1000
            flat = root + 0x10000 + owner * 0x10000
            header = bytearray(48)
            struct.pack_into('<II', header, 8, len(records), len(records))
            struct.pack_into('<QIQ', header, 0x10, flat, 1, group)
            # +20 pointer is aligned independently, not packed at +1c.
            struct.pack_into('<Q', header, 0x20, group)
            header[0x28] = 1
            memory.put(root + owner * 48, header)
            groups = bytearray(b'\x80' * 16 + b'\x00' * 192)
            data = bytearray(stride * len(records))
            for index, key in enumerate(records):
                groups[index] = key & 0x7f
                struct.pack_into('<II', groups, 16 + index * 12, key, index)
                struct.pack_into('<I', data, index * stride, key)
                if stride == 80:
                    struct.pack_into('<IQ', data, index * stride + 0x3c, 1, flat + 0x1000 + index * 8)
            memory.put(group, groups)
            memory.put(flat, data)
            if stride == 80:
                memory.put(flat + 0x1000, struct.pack('<IIII', 22, 0, 33, 0))
    return memory, base


def model_fixture(filtered=False):
    memory, base = Memory(), 0x10000000
    pool = bytearray(48)
    struct.pack_into('<QII', pool, 0, 0x70000000, 8, 16)
    struct.pack_into('<Q', pool, 40, 0x71000000)
    memory.put(base + 0x76d5c98, pool)
    buckets = bytearray(3 * 88)
    struct.pack_into('<I', buckets, 4, 3)
    struct.pack_into('<I', buckets, 12, 1)
    struct.pack_into('<Q', buckets, 16, 0x72000000)
    struct.pack_into('<Q', buckets, 32, 0x73000000)
    if filtered:
        struct.pack_into('<I', buckets, 44, 1)
        struct.pack_into('<Q', buckets, 48, 0x74000000)
        memory.put(0x74000000, struct.pack('<I', 5))
    memory.put(base + 0x76d5cd0, buckets)
    memory.put(0x72000000, struct.pack('<Q', 123))
    memory.put(0x73000000, struct.pack('<I', 5))
    slots = bytearray(16 * 8)
    struct.pack_into('<Q', slots, 5 * 8, 0x75000000)
    memory.put(0x70000000, slots)
    memory.put(0x71000000, bytes([1 << 5, 0]))
    record = bytearray(0x220)
    record[0x99] = 0x86
    struct.pack_into('<Q', record, 0x60, 123)
    struct.pack_into('<I', record, 0x21c, 456)
    memory.put(0x75000000, record)
    return memory, base


class GraphTests(unittest.TestCase):
    def test_nested_graph_and_leaf(self):
        memory, base = fixture()
        report = probe.graph(probe.BudgetReader(memory.read), base, [11])
        self.assertEqual([node['kind'] for node in report['nodes']], ['compiled-preset', 'compiled-preset', 'leaf-kit'] * 2)

    def test_node_and_depth_budgets(self):
        for kwargs in ({'max_nodes': 1}, {'max_depth': 1}):
            memory, base = fixture()
            with self.assertRaises(probe.Refusal):
                probe.graph(probe.BudgetReader(memory.read), base, [11], **kwargs)

    def test_read_budget_and_pointer_guards(self):
        memory, base = fixture()
        with self.assertRaises(probe.Refusal):
            probe.graph(probe.BudgetReader(memory.read, budget=64), base, [11])
        with self.assertRaises(probe.Refusal):
            probe.BudgetReader(memory.read).read(0, 8)

    def test_cycle_is_bounded(self):
        memory, base = fixture()
        memory.put(0x30011000, struct.pack('<IIII', 22, 0, 11, 0))
        result = probe.graph(probe.BudgetReader(memory.read), base, [11], owners=(0,))
        self.assertEqual(len(result['nodes']), 2)

    def test_invalid_flat_record_is_rejected(self):
        memory, base = fixture()
        memory.put(0x30010000, bytes(160))
        with self.assertRaisesRegex(probe.Refusal, 'record ID'):
            probe.graph(probe.BudgetReader(memory.read), base, [11])

    def test_root_mutation_discards_snapshot(self):
        memory, base = fixture()
        count = 0
        def mutating(address, size):
            nonlocal count
            if address == base + probe.PRESET_ROOT:
                count += 1
                if count > 1:
                    return struct.pack('<Q', 0x50000000)
            return memory.read(address, size)
        with self.assertRaisesRegex(probe.Refusal, 'Root pointer changed'):
            probe.graph(probe.BudgetReader(mutating), base, [11])

    def test_nonpower_two_group_count_rejected(self):
        memory, base = fixture()
        data = bytearray(memory.parts[0x30000000])
        struct.pack_into('<I', data, 0x18, 3)
        memory.put(0x30000000, data)
        with self.assertRaisesRegex(probe.Refusal, 'group count'):
            probe.graph(probe.BudgetReader(memory.read), base, [11])

    def test_out_of_range_flat_index_rejected_before_read(self):
        memory, base = fixture()
        data = bytearray(memory.parts[0x30001000])
        struct.pack_into('<I', data, 20, 100)
        memory.put(0x30001000, data)
        with self.assertRaisesRegex(probe.Refusal, 'flat index'):
            probe.graph(probe.BudgetReader(memory.read), base, [11])

    def test_hash_mutation_without_header_change_rejected(self):
        memory, base = fixture()
        count = 0
        def mutating(address, size):
            nonlocal count
            value = memory.read(address, size)
            if address == 0x30001000:
                count += 1
                if count > 1:
                    return bytes(len(value))
            return value
        with self.assertRaisesRegex(probe.Refusal, 'Hash index changed'):
            probe.graph(probe.BudgetReader(mutating), base, [11])

    def test_catalogue_collision_and_resource_index(self):
        memory, base = fixture()
        header = bytearray(32)
        struct.pack_into('<Q', header, 0, 0x50000000)
        struct.pack_into('<QI', header, 16, 0x60000000, 1)
        memory.put(base + 0x98d4a60, header)
        memory.put(0x60000000, struct.pack('<I', 0))
        memory.put(0x50000000, struct.pack('<IIIIII', 11, 123, 1, 22, 456, 0xffffffff))
        result = probe.catalogue_index(probe.BudgetReader(memory.read), base, [22, 33])
        self.assertTrue(result['keys'][0]['found'])
        self.assertEqual(result['keys'][0]['resource_index'], 456)
        self.assertFalse(result['keys'][1]['found'])

    def test_catalogue_chain_cycle_rejected(self):
        memory, base = fixture()
        header = bytearray(32)
        struct.pack_into('<Q', header, 0, 0x50000000)
        struct.pack_into('<QI', header, 16, 0x60000000, 1)
        memory.put(base + 0x98d4a60, header)
        memory.put(0x60000000, struct.pack('<I', 0))
        memory.put(0x50000000, struct.pack('<III', 11, 123, 0))
        with self.assertRaisesRegex(probe.Refusal, 'cyclic'):
            probe.catalogue_index(probe.BudgetReader(memory.read), base, [22])

    def test_raw_model_type_and_absent_key(self):
        memory, base = model_fixture()
        result = probe.model_registry(probe.BudgetReader(memory.read), base, [123, 126])
        self.assertEqual(result['keys'][0]['model_type'], 6)
        self.assertEqual(result['keys'][0]['ped_model_name'], '0x000001c8')
        self.assertFalse(result['keys'][1]['found'])

    def test_model_mode0_exclusions_do_not_hide_raw_type(self):
        memory, base = model_fixture(filtered=True)
        result = probe.model_registry(probe.BudgetReader(memory.read), base, [123])['keys'][0]
        self.assertTrue(result['mode0_filtered'])
        self.assertFalse(result['raw_mode0_nonnull'])
        self.assertEqual(result['model_type'], 6)

    def test_resident_name_census(self):
        memory, base = model_fixture()
        result = probe.find_ped_model_names(probe.BudgetReader(memory.read), base, {456})
        self.assertEqual(result['resident_slots'], 1)
        self.assertEqual(result['hits'][0]['key'], '0x000000000000007b')

    def test_name_census_occupancy_mutation_refused(self):
        memory, base = model_fixture()
        reads = 0
        def mutating(address, size):
            nonlocal reads
            if address == 0x71000000:
                reads += 1
                if reads > 1:
                    return bytes(size)
            return memory.read(address, size)
        with self.assertRaisesRegex(probe.Refusal, 'pool changed'):
            probe.find_ped_model_names(probe.BudgetReader(mutating), base, {456})


if __name__ == '__main__':
    unittest.main()
