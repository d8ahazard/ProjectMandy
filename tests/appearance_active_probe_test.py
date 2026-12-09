"""Original selected-kit memory fixtures; no game or SDK inputs."""
import importlib.util
from pathlib import Path
import struct
import sys
import unittest

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
spec = importlib.util.spec_from_file_location('active_probe', TOOLS / 'appearance_active_probe.py')
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class Memory:
    def __init__(self):
        self.parts = {}
        self.mutate_address = None
        self.calls = {}

    def put(self, address, value):
        self.parts[address] = bytes(value)

    def read(self, address, size):
        self.calls[address] = self.calls.get(address, 0) + 1
        for start, value in self.parts.items():
            if start <= address and address + size <= start + len(value):
                data = value[address - start:address - start + size]
                if address == self.mutate_address and self.calls[address] > 1:
                    return bytes([data[0] ^ 1]) + data[1:]
                return data
        raise probe.live.Refusal('Unmapped synthetic memory')


def fixture(count=4):
    memory = Memory()
    title, pg, ped, indices, pool, component = (0x10000000, 0x20000000, 0x30000000,
                                               0x40000000, 0x50000000, 0x60000000)
    memory.put(pg, struct.pack('<Q', ped))
    memory.put(ped + 0x9c, struct.pack('<I', 0x60001))
    memory.put(title + 0xabbeecc, struct.pack('<I', 8))
    memory.put(title + 0xabbeed8, struct.pack('<Q', indices))
    memory.put(title + 0xabbeee8, struct.pack('<Q', pool))
    memory.put(indices + 30, struct.pack('<H', 0))
    memory.put(pool + 0x70, struct.pack('<QQ', component, 0x400))
    memory.put(component + 0x160, struct.pack('<I', count))
    chunks = []
    for group in range((count + 2) // 3):
        address = 0x70000000 + group * 0x1000
        chunks.append(address)
        chunk = bytearray(120)
        for slot in range(3):
            obj = 0x80000000 + (group * 3 + slot) * 0x100
            struct.pack_into('<Q', chunk, slot * 40 + 8, obj)
            memory.put(obj, struct.pack('<IIII', group * 3 + slot + 10, 0, 123, 0))
        memory.put(address, chunk)
    if chunks:
        memory.put(component + 0x168, struct.pack('<' + 'Q' * len(chunks), *chunks))
    return memory, title, pg, ped, component


class ActiveProbeTest(unittest.TestCase):
    def resolved_fixture(self):
        memory, title, pg, ped, component = fixture()
        model = 0x90000000
        memory.put(ped + 0x20, struct.pack('<Q', model))
        memory.put(model + 0x60, struct.pack('<I', 17))
        for slot in range(4):
            chunk_address = 0x70000000 + (slot // 3) * 0x1000
            chunk = bytearray(memory.parts[chunk_address])
            definition = 0x91000000 + slot * 0x100
            struct.pack_into('<Q', chunk, (slot % 3) * 40, definition)
            memory.put(chunk_address, chunk)
            data = bytearray(128)
            struct.pack_into('<I', data, 0x3c, 123)
            struct.pack_into('<II', data, 0x50, slot + 10, 50 + slot)
            memory.put(definition, data)
        return memory, title, pg, ped, component

    def test_optional_definitions_return_actual_category_and_model(self):
        memory, title, pg, _, _ = self.resolved_fixture()
        result = probe.selected_kits(memory, title, pg, include_definitions=True)
        self.assertEqual(result['model'], '0x00000011')
        self.assertEqual([row['category'] for row in result['selected_kits']],
                         ['0x00000032', '0x00000033', '0x00000034', '0x00000035'])

    def test_definition_object_mismatch_is_refused(self):
        memory, title, pg, _, _ = self.resolved_fixture()
        data = bytearray(memory.parts[0x91000000])
        struct.pack_into('<I', data, 0x3c, 999)
        memory.put(0x91000000, data)
        with self.assertRaisesRegex(probe.live.Refusal, 'definition disagree'):
            probe.selected_kits(memory, title, pg, include_definitions=True)

    def test_definition_and_model_change_during_read_is_refused(self):
        for address in (0x91000000, 0x30000020, 0x90000060):
            memory, title, pg, _, _ = self.resolved_fixture()
            memory.mutate_address = address
            with self.subTest(address=address), self.assertRaisesRegex(probe.live.Refusal, 'changed'):
                probe.selected_kits(memory, title, pg, include_definitions=True)

    def test_segmented_selected_state(self):
        memory, title, pg, _, _ = fixture()
        result = probe.selected_kits(memory, title, pg)
        self.assertEqual([row['key'] for row in result['selected_kits']],
                         ['0x0000000a', '0x0000000b', '0x0000000c', '0x0000000d'])
        self.assertTrue(all(row['selected_state'] == '0x0000007b' for row in result['selected_kits']))

    def test_zero_count(self):
        memory, title, pg, _, _ = fixture(0)
        self.assertEqual(probe.selected_kits(memory, title, pg)['selected_kits'], [])

    def test_invalid_ecs_class(self):
        memory, title, pg, ped, _ = fixture()
        memory.put(ped + 0x9c, struct.pack('<I', 0x20001))
        with self.assertRaisesRegex(probe.live.Refusal, 'ECS class'):
            probe.selected_kits(memory, title, pg)

    def test_absent_component(self):
        memory, title, pg, _, _ = fixture()
        memory.put(0x40000000 + 30, struct.pack('<H', 65535))
        with self.assertRaisesRegex(probe.live.Refusal, 'no appearance'):
            probe.selected_kits(memory, title, pg)

    def test_count_guard_before_table_read(self):
        memory, title, pg, _, component = fixture()
        memory.put(component + 0x160, struct.pack('<I', 129))
        with self.assertRaisesRegex(probe.live.Refusal, 'count exceeds'):
            probe.selected_kits(memory, title, pg)

    def test_identity_chunk_and_object_changes_refused(self):
        for address in (0x20000000, 0x3000009c, 0x70000000, 0x80000000):
            memory, title, pg, _, _ = fixture()
            memory.mutate_address = address
            with self.subTest(address=address), self.assertRaisesRegex(probe.live.Refusal, 'changed'):
                probe.selected_kits(memory, title, pg)


if __name__ == '__main__':
    unittest.main()
