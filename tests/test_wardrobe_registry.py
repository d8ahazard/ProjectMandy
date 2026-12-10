"""Synthetic registry/state/ancestry fixtures; no target process is opened."""
from pathlib import Path
import struct
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from appearance_live_probe import BudgetReader, Refusal
from projectmandy_wardrobe.registry import collect as raw_collect, item_definitions, _recheck_observed
from projectmandy_catalog import pedtype
POLICY=dict(schema="ProjectMandy.PedtypePolicy",version=1,read_only=True,no_native_calls=True,
    property_key="0x3a57a0fc",mode=0,guard_sha256=[row[2] for row in pedtype.GUARDS])
def collect(*args, **kwargs):return raw_collect(*args, pedtype_policy=POLICY, **kwargs)


class ReadbackBatchTests(unittest.TestCase):
    def reader(self, data=b'abcdefghijklmnop'):
        calls=[]
        class Reader:
            def read(self,address,size):
                calls.append((address,size))
                return data[address-0x10000:address-0x10000+size]
        return Reader(),calls

    def test_adjacent_ranges_share_one_read(self):
        reader,calls=self.reader()
        _recheck_observed(reader,{0x10000:b'abcd',0x10004:b'efgh',0x10008:b'ijkl'},'changed')
        self.assertEqual(calls,[(0x10000,12)])

    def test_gaps_never_read_unobserved_bytes(self):
        reader,calls=self.reader()
        _recheck_observed(reader,{0x10000:b'ab',0x10004:b'ef'},'changed')
        self.assertEqual(calls,[(0x10000,2),(0x10004,2)])

    def test_overlapping_consistent_bytes_share_one_read(self):
        reader,calls=self.reader()
        _recheck_observed(reader,{0x10000:b'abcdef',0x10004:b'efgh'},'changed')
        self.assertEqual(calls,[(0x10000,8)])

    def test_conflicting_overlap_is_rejected(self):
        reader,calls=self.reader()
        with self.assertRaisesRegex(ValueError,'changed'):
            _recheck_observed(reader,{0x10000:b'abcdef',0x10004:b'XXgh'},'changed')
        self.assertEqual(calls,[])

    def test_change_in_merged_range_is_not_hidden(self):
        reader,_=self.reader(b'abcdXfghijklmnop')
        with self.assertRaisesRegex(ValueError,'changed'):
            _recheck_observed(reader,{0x10000:b'abcd',0x10004:b'efgh'},'changed')

    def test_large_ranges_remain_bounded(self):
        reader,calls=self.reader()
        _recheck_observed(reader,{0x10000:b'abcdefghijklmnop'},'changed',chunk_bytes=8)
        self.assertEqual(calls,[(0x10000,8),(0x10008,8)])

    def test_empty_observations_need_no_read(self):
        reader,calls=self.reader()
        _recheck_observed(reader,{},'changed')
        self.assertEqual(calls,[])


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
                if 0x20000 <= address and address+size <= 0x20000+len(blocks[0x20000]):
                    return blocks[0x20000][address-0x20000:address-0x20000+size]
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

    def test_stale_bucket_is_rejected_before_following_flat_pointer(self):
        _, bucket, reader = self.fixture()
        reads = []
        original = reader.read
        reader.read = lambda address, size: (reads.append(address), original(address, size))[1]
        def changed():
            raise ValueError('Bucket changed during snapshot; discard graph')
        bucket.stable = changed
        with self.assertRaisesRegex(ValueError, 'Bucket changed'):
            collect(reader, bucket)
        self.assertEqual(reads, [])

    def test_concurrent_index_change_is_not_misreported_as_stable_layout_failure(self):
        blocks, bucket, reader = self.fixture()
        flat = bytearray(blocks[0x20000])
        struct.pack_into('<I', flat, 0, 0x999)
        blocks[0x20000] = bytes(flat)
        checks = []
        def changed_after_read():
            checks.append(True)
            if len(checks) > 1:
                raise ValueError('Hash index changed during snapshot; discard graph')
        bucket.stable = changed_after_read
        with self.assertRaisesRegex(ValueError, 'Hash index changed'):
            collect(reader, bucket)
        self.assertEqual(len(checks), 2)

    def test_stable_index_record_mismatch_remains_a_hard_failure(self):
        blocks, bucket, reader = self.fixture()
        flat = bytearray(blocks[0x20000])
        struct.pack_into('<I', flat, 0, 0x999)
        blocks[0x20000] = bytes(flat)
        with self.assertRaisesRegex(ValueError, 'Registry index/record identity mismatch'):
            collect(reader, bucket)

    def test_strict_record_change_is_rejected_before_following_copied_pointers(self):
        blocks,bucket,reader=self.fixture();original=reader.read;reads=[]
        def read(address,size):
            reads.append((address,size));raw=original(address,size)
            if address==0x20000 and size==264:
                changed=bytearray(blocks[0x20000]);struct.pack_into('<Q',changed,16,0x999999)
                blocks[0x20000]=bytes(changed)
            return raw
        reader.read=read
        with self.assertRaisesRegex(ValueError,'Leaf registry changed during enumeration'):
            collect(reader,bucket)
        self.assertNotIn((0x30000,184),reads)
        self.assertFalse(any(address==0x999999 for address,_ in reads))

    def test_stable_large_qualifier_count_remains_fatal_without_reading_payload(self):
        blocks,bucket,reader=self.fixture();original=reader.read;reads=[]
        blocks[0x41000]=struct.pack('<IIIIQ',0x3a57a0fc,0,0,911468818,0)
        def read(address,size):reads.append((address,size));return original(address,size)
        reader.read=read
        with self.assertRaisesRegex(ValueError,'Leaf qualifier values exceed the bounded list'):
            collect(reader,bucket,unavailable_qualifier_error=Refusal)
        self.assertFalse(any(size==911468818*4 for _,size in reads))

    def test_decode_failure_rechecks_observed_property_bytes_before_claiming_bad_layout(self):
        blocks,bucket,reader=self.fixture();original=reader.read
        blocks[0x41000]=struct.pack('<IIIIQ',0x3a57a0fc,0,0,911468818,0)
        def read(address,size):
            raw=original(address,size)
            if address==0x41000:
                blocks[address]=struct.pack('<IIIIQ',0x3a57a0fc,0,1,1,0x51000)
            return raw
        reader.read=read
        with self.assertRaisesRegex(ValueError,'Leaf state/tag metadata changed during enumeration'):
            collect(reader,bucket)

    def test_decode_failure_rechecks_current_record_before_claiming_bad_layout(self):
        blocks,bucket,reader=self.fixture();original=reader.read
        blocks[0x41000]=struct.pack('<IIIIQ',0x3a57a0fc,0,0,911468818,0)
        def read(address,size):
            raw=original(address,size)
            if address==0x41000:
                changed=bytearray(blocks[0x20000]);changed[88+8]^=1;blocks[0x20000]=bytes(changed)
            return raw
        reader.read=read
        with self.assertRaisesRegex(ValueError,'Leaf registry changed during enumeration'):
            collect(reader,bucket)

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

    def test_native_union_uses_membership_and_keeps_every_qualifier(self):
        blocks,bucket,reader=self.fixture()
        flat=bytearray(blocks[0x20000])
        struct.pack_into('<Q',flat,0x30,0x40000);struct.pack_into('<H',flat,0x38,2)
        blocks[0x20000]=bytes(flat)
        blocks[0x40000]=struct.pack('<IIIIQ',0x777,0,0,1,0x60000)+struct.pack('<IIIIQ',0x3a57a0fc,0,0,2,0x50000)
        blocks[0x50000]=struct.pack('<II',0x1c2b2213,123)
        blocks[0x60000]=struct.pack('<I',456)
        row=raw_collect(reader,bucket,pedtype_policy=POLICY,keys={0x100})[0]
        self.assertEqual(row['body'],'any')
        self.assertEqual(set(row['pedtype_values']),{'0x6d155a1b','0x1c2b2213','0x0000007b'})
        self.assertEqual(row['qualifier_ancestry'][0]['qualifiers']['0x00000777'],[456])
        self.assertFalse(row['compatible']);self.assertFalse(row['ownership_known'])
        nearest=raw_collect(reader,bucket,pedtype_policy=dict(POLICY,mode=1),keys={0x100})[0]
        self.assertEqual(nearest['body'],'male')
        self.assertEqual(raw_collect(reader,bucket,keys={0x100})[0]['body'],'unknown')

    def test_repeated_sorted_property_matches_native_first_record_and_preserves_all(self):
        blocks,bucket,reader=self.fixture();flat=bytearray(blocks[0x20000])
        struct.pack_into('<Q',flat,0x30,0x40000);struct.pack_into('<H',flat,0x38,2)
        blocks[0x20000]=bytes(flat)
        blocks[0x40000]=struct.pack('<IIIIQ',0x3a57a0fc,0,0,1,0x50000)+struct.pack('<IIIIQ',0x3a57a0fc,0,0,1,0x60000)
        blocks[0x50000]=struct.pack('<I',0x6d155a1b);blocks[0x60000]=struct.pack('<I',0x1c2b2213)
        row=raw_collect(reader,bucket,pedtype_policy=POLICY,keys={0x100})[0]
        self.assertEqual(row['body'],'female')
        self.assertTrue(row['qualifier_lookup_verified'])
        records=row['qualifier_ancestry'][0]['qualifier_records']
        self.assertEqual([record['values']for record in records],[[0x6d155a1b],[0x1c2b2213]])
        self.assertEqual([record['ordinal']for record in records],[0,1])
        self.assertFalse(row['compatible']);self.assertFalse(row['ownership_known'])

    def test_non_list_storage_is_preserved_without_null_dereference_or_guessed_value(self):
        blocks,bucket,reader=self.fixture();flat=bytearray(blocks[0x20000])
        struct.pack_into('<Q',flat,0x30,0x40000);struct.pack_into('<H',flat,0x38,1);blocks[0x20000]=bytes(flat)
        blocks[0x40000]=struct.pack('<IIIIQ',0x123,1,0x3f000000,1,0)
        original=reader.read;reads=[]
        def read(address,size):reads.append((address,size));return original(address,size)
        reader.read=read;row=collect(reader,bucket,keys={0x100})[0]
        self.assertEqual(row['body'],'female') # independently proven parent pedtype
        self.assertFalse(row['metadata_complete']);self.assertEqual(len(row['metadata_errors']),1)
        record=row['qualifier_ancestry'][0]['qualifier_records'][0]
        self.assertEqual(record['storage_kind'],1);self.assertIsNone(record['values'])
        self.assertNotIn('raw_payload',record)
        self.assertEqual(len(record['payload_sha256']),64)
        self.assertNotIn((0,4),reads);self.assertNotIn('0x00000123',row['qualifier_ancestry'][0]['qualifiers'])
        self.assertFalse(row['compatible']);self.assertFalse(row['ownership_known'])

    def test_unknown_pedtype_storage_cannot_fall_back_to_parent_permission(self):
        blocks,bucket,reader=self.fixture();flat=bytearray(blocks[0x20000])
        struct.pack_into('<Q',flat,0x30,0x40000);struct.pack_into('<H',flat,0x38,1);blocks[0x20000]=bytes(flat)
        blocks[0x40000]=struct.pack('<IIIIQ',0x3a57a0fc,1,0x6d155a1b,1,0)
        row=collect(reader,bucket,keys={0x100})[0]
        self.assertEqual(row['body'],'unknown');self.assertFalse(row['qualifier_lookup_verified'])
        self.assertFalse(row['metadata_complete']);self.assertFalse(row['supported_body_excluded'])

    def test_preparation_opt_in_accounts_invalid_qualifier_and_descendants_without_granting_body(self):
        blocks,bucket,reader=self.fixture()
        blocks[0x41000]=struct.pack('<IIIIQ',0x3a57a0fc,0,1,1,0)
        bounded=BudgetReader(reader.read)
        with self.assertRaisesRegex(Refusal,'Noncanonical/null'):
            collect(bounded,bucket)
        rows={row['key']:row for row in collect(BudgetReader(reader.read),bucket,
            unavailable_qualifier_error=Refusal)}
        self.assertEqual(set(rows),{'0x00000100','0x00000101','0x00000102'})
        for ident in ('0x00000100','0x00000101'):
            row=rows[ident]
            self.assertTrue(row['snapshot_complete']);self.assertTrue(row['record_snapshot_verified'])
            self.assertFalse(row['metadata_complete']);self.assertFalse(row['qualifier_lookup_verified'])
            self.assertEqual(row['body'],'unknown');self.assertFalse(row['supported_body_excluded'])
            self.assertFalse(row['compatible']);self.assertFalse(row['ownership_known'])
            self.assertEqual(row['metadata_errors'][0]['reason'],'unavailable-qualifier-payload')
            self.assertEqual(row['metadata_errors'][0]['source_leaf'],'0x00000101')
        record=rows['0x00000101']['qualifier_ancestry'][0]['qualifier_records'][0]
        self.assertIsNone(record['values']);self.assertNotIn('pointer',record)
        self.assertTrue(rows['0x00000102']['metadata_complete'])
        self.assertEqual(rows['0x00000102']['body'],'male')

    def test_unavailable_qualifier_opt_in_does_not_swallow_other_reader_failures(self):
        for error in (Refusal('Read budget exhausted'),Refusal('ReadProcessMemory failed: 5'),
                      Refusal('PID identity mismatch'),ValueError('Catalog metadata changed during enumeration'),
                      ValueError('Noncanonical/null pointer or invalid size')):
            with self.subTest(error=str(error)):
                _,bucket,reader=self.fixture();original=reader.read
                def read(address,size):
                    if address==0x51000:raise error
                    return original(address,size)
                reader.read=read
                with self.assertRaises(type(error)):
                    collect(reader,bucket,unavailable_qualifier_error=Refusal)

    def test_unresolved_qualifier_still_requires_stable_container_generation(self):
        blocks,bucket,reader=self.fixture();original=reader.read;reads=[]
        blocks[0x41000]=struct.pack('<IIIIQ',0x3a57a0fc,0,1,1,0)
        def read(address,size):
            raw=original(address,size)
            if address==0x41000:
                reads.append(True)
                if len(reads)>1:return bytes(size)
            return raw
        with self.assertRaisesRegex(ValueError,'metadata changed'):
            collect(BudgetReader(read),bucket,unavailable_qualifier_error=Refusal)

    def test_optional_runtime_snapshot_does_not_claim_one_complete_generation(self):
        _,bucket,reader=self.fixture();checks=[]
        def initial_census_only():
            checks.append(True)
            if len(checks)>2:self.fail('runtime mode cannot require globally simultaneous registry after initial census')
        bucket.stable=initial_census_only
        rows=collect(reader,bucket,allow_partial=True)
        self.assertEqual(len(checks),2)
        self.assertEqual(len(rows),3);self.assertTrue(all(row['record_snapshot_verified']for row in rows))
        self.assertTrue(all(not row['snapshot_complete']and not row['compatible']and not row['ownership_known']for row in rows))

    def test_partial_snapshot_accounts_bad_row_and_dependants_without_dropping_other_rows(self):
        blocks,bucket,reader=self.fixture()
        blocks[0x41000]=struct.pack('<IIIIQ',0x3a57a0fc,0,1,257,0)
        rows={row['key']:row for row in collect(reader,bucket,allow_partial=True)}
        self.assertEqual(len(rows),3);bad=rows['0x00000101']
        self.assertFalse(bad['record_snapshot_verified']);self.assertFalse(bad['metadata_complete'])
        self.assertEqual(bad['body'],'unknown');self.assertEqual(bad['metadata_errors'][0]['reason'],'runtime-record-unresolved')
        self.assertEqual(bad['metadata_errors'][0]['stage'],'state-or-qualifier')
        self.assertEqual(rows['0x00000100']['body'],'unknown');self.assertFalse(rows['0x00000100']['ancestry_complete'])
        self.assertEqual(rows['0x00000102']['body'],'male');self.assertTrue(rows['0x00000102']['record_snapshot_verified'])
        with self.assertRaisesRegex(ValueError,'Leaf qualifier values exceed the bounded list'):collect(reader,bucket)

    def test_partial_initial_census_requires_stable_index_before_payload_reads(self):
        _,bucket,reader=self.fixture();checks=[];reads=[];original=reader.read
        def stable():
            checks.append(True)
            if len(checks)==2:raise Refusal('Hash index changed during snapshot; discard graph')
        bucket.stable=stable
        def read(address,size):reads.append(address);return original(address,size)
        reader.read=read
        with self.assertRaisesRegex(Refusal,'Hash index changed'):
            collect(reader,bucket,allow_partial=True)
        self.assertEqual(reads,[0x20000])

    def test_partial_mode_never_swallows_infrastructure_or_unexpected_reader_errors(self):
        for error in (PermissionError('access denied'),OSError('read failed'),TimeoutError('deadline'),
                      Refusal('ReadProcessMemory failed: 5'),Refusal('PID identity mismatch'),
                      Refusal('Noncanonical/null pointer or invalid size'),KeyError('reader defect'),
                      ValueError('unexpected catalog defect')):
            with self.subTest(error=type(error).__name__):
                _,bucket,reader=self.fixture();original=reader.read
                def read(address,size):
                    if address==0x30000:raise error
                    return original(address,size)
                reader.read=read
                with self.assertRaises(type(error)):
                    collect(reader,bucket,allow_partial=True)

    def test_partial_global_state_budget_remains_fatal(self):
        _,bucket,reader=self.fixture()
        with self.assertRaisesRegex(ValueError,'State/tag enumeration budget exhausted'):
            collect(reader,bucket,allow_partial=True,max_states=1)

    def test_partial_bad_row_count_does_not_poison_later_valid_rows(self):
        blocks,bucket,reader=self.fixture();flat=bytearray(blocks[0x20000])
        struct.pack_into('<I',flat,12,911468818);blocks[0x20000]=bytes(flat)
        rows={row['key']:row for row in collect(reader,bucket,allow_partial=True)}
        self.assertFalse(rows['0x00000100']['record_snapshot_verified'])
        self.assertEqual(rows['0x00000101']['body'],'female')
        self.assertEqual(rows['0x00000102']['body'],'male')

    def test_partial_row_eviction_during_payload_read_is_not_published_as_verified(self):
        blocks,bucket,reader=self.fixture();original=reader.read
        def read(address,size):
            data=original(address,size)
            if address==0x30000:
                changed=bytearray(blocks[0x20000]);struct.pack_into('<I',changed,0,0x999);blocks[0x20000]=bytes(changed)
            return data
        reader.read=read;rows={row['key']:row for row in collect(reader,bucket,allow_partial=True)}
        self.assertEqual(set(rows),{'0x00000100','0x00000101','0x00000102'})
        self.assertFalse(rows['0x00000100']['record_snapshot_verified']);self.assertEqual(rows['0x00000100']['body'],'unknown')

    def test_partial_mode_keeps_global_read_budget_fatal(self):
        _,bucket,reader=self.fixture();original=reader.read
        def read(address,size):
            if address==0x30000:raise RuntimeError('Read budget exhausted')
            return original(address,size)
        reader.read=read
        with self.assertRaisesRegex(RuntimeError,'budget exhausted'):collect(reader,bucket,allow_partial=True)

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
