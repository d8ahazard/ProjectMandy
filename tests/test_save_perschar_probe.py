"""Synthetic table layouts only; these tests never open a process."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from save_perschar_probe import locate_record


class PersistenceProbeTests(unittest.TestCase):
    def fixture(self, pointer=0x90000, outfit=0):
        table, count, key = 0x10000, 512, 0xd058819f
        address = table + ((key >> 7) & (count - 1)) * 0x110
        bucket = bytearray(0x110)
        bucket[:16] = b'\x80' * 16
        bucket[0] = key & 0x7f
        struct.pack_into('<IIQ', bucket, 0x10, key, 0, pointer)
        record = bytearray(0x20)
        struct.pack_into('<I', record, 0x14, outfit)
        blocks = {address: bytes(bucket), pointer: bytes(record)}
        return lambda a, n: blocks[a][:n], table, count, key, blocks, address

    def test_existing_zero_outfit_is_not_a_missing_record(self):
        read, table, count, key, _, _ = self.fixture()
        result = locate_record(read, count, table, key)
        self.assertEqual(result['status'], 'record_found')
        self.assertTrue(result['record_found'])
        self.assertEqual(result['outfit_hash'], '0x00000000')

    def test_null_record_is_reported_separately(self):
        read, table, count, key, _, _ = self.fixture(pointer=0)
        self.assertEqual(locate_record(read, count, table, key)['status'], 'key_found_null_record')

    def test_empty_control_proves_key_absent_in_this_snapshot(self):
        read, table, count, key, blocks, address = self.fixture()
        blocks[address] = b'\x80' * 16 + bytes(0x100)
        self.assertEqual(locate_record(read, count, table, key)['status'], 'key_absent')

    def test_deleted_control_does_not_mean_empty_and_probe_limit_is_explicit(self):
        read, table, count, key, blocks, address = self.fixture()
        blocks[address] = b'\xfe' * 16 + bytes(0x100)
        result = locate_record(read, count, table, key, max_buckets=1)
        self.assertEqual(result['status'], 'probe_limit')
        self.assertFalse(result['absence_proven'])

    def test_changed_bucket_refuses_a_stale_presence_answer(self):
        read, table, count, key, _, address = self.fixture()
        calls = 0
        def changing(a, n):
            nonlocal calls
            data = read(a, n)
            calls += 1
            return data if calls == 1 else bytes(n)
        with self.assertRaisesRegex(ValueError, 'changed during observation'):
            locate_record(changing, count, table, key)


if __name__ == '__main__':
    unittest.main()
