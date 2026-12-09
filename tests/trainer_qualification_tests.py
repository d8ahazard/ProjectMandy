"""Synthetic qualification-profile checks; never opens a process or game file."""
import hashlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import qualify_trainer as subject


class QualificationTests(unittest.TestCase):
    def setUp(self):
        self.header, self.record, self.parent = bytearray(0x150), bytearray(136), bytearray(136)
        self.wrapper = bytes(range(32))
        for offset, value in [(0x10, subject.PROGRAM), (0xF8, 0x30528), (0x2C, 0xFBC)]:
            struct.pack_into('<I', self.header, offset, value)
        struct.pack_into('<H', self.header, 0x18, 111)
        self.header[0x111] = 1
        for offset, value in [(0x18, 0x2E391C0B), (0x1C, 0xF80), (0x34, 0x8000002F), (0x70, 0x04030020)]:
            struct.pack_into('<I', self.record, offset, value)
        struct.pack_into('<I', self.parent, 0x18, 0x478E07D0)
        struct.pack_into('<I', self.parent, 0x1C, 0x8000002E)
        self.fingerprint = patch.object(subject, 'WRAPPER_SHA', hashlib.sha256(self.wrapper).hexdigest())
        self.fingerprint.start()
        self.addCleanup(self.fingerprint.stop)

    def validate(self):
        subject.validate_snapshot(self.header, self.wrapper, self.record, self.parent)

    def test_exact_supported_snapshot(self):
        self.validate()

    def test_changed_wrapper_refused(self):
        self.wrapper = self.wrapper[:-1] + b'\xff'
        with self.assertRaises(subject.live.Refusal):
            self.validate()

    def test_task_metadata_and_base_refused_independently(self):
        for block, offset in [(self.record, 0x18), (self.record, 0x1C), (self.record, 0x34),
                              (self.record, 0x70), (self.parent, 0x18), (self.parent, 0x1C)]:
            with self.subTest(offset=offset, base=block is self.parent):
                block[offset] ^= 1
                with self.assertRaises(subject.live.Refusal):
                    self.validate()
                block[offset] ^= 1

    def test_program_profile_refused_independently(self):
        for offset in [0x10, 0x18, 0xF8, 0x2C, 0x111]:
            with self.subTest(offset=offset):
                self.header[offset] ^= 1
                with self.assertRaises(subject.live.Refusal):
                    self.validate()
                self.header[offset] ^= 1

    def fake_snapshot(self, folder):
        program, code, types, base = 0x200000, 0x300000, 0x400000, 0x600000
        struct.pack_into('<Q', self.header, 0xE8, code)
        struct.pack_into('<Q', self.header, 0x30, types)
        struct.pack_into('<Q', self.record, 0x20, base)
        kind = types + 0xF80 * 136
        fields = {0x100800: struct.pack('<Q', 0x100000), program: bytes(self.header),
                  code + subject.ENTRY: self.wrapper, code + subject.KIT_ENTRY: bytes(range(133)), kind: bytes(self.record), base: bytes(self.parent)}
        home = Path(folder) / 'shvi'
        home.mkdir()
        (home / 'shvi.log').write_text('script linked 200000 name 0x48391B87\nnative base global 100800\n')
        state = Path(folder) / 'state.json'
        class Process:
            verified = 0
            def verify(self):
                self.verified += 1
        return fields, state, Process(), kind

    def test_complete_readonly_snapshot_and_identity_recheck(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(subject.live, 'find_title', return_value=0x100000):
            fields, state, process, kind = self.fake_snapshot(folder)
            reader = subject.live.BudgetReader(lambda address, size: fields[address][:size])
            self.assertEqual(subject.inspect(reader, process, state, 0x1000000, []), (kind, False))
            self.assertEqual(process.verified, 1)

    def test_selective_prepare_fingerprint_is_separate(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(subject.live, 'find_title', return_value=0x100000), patch.object(subject, 'KIT_WRAPPER_SHA', hashlib.sha256(bytes(range(133))).hexdigest()):
            fields, state, process, kind = self.fake_snapshot(folder)
            reader = subject.live.BudgetReader(lambda address, size: fields[address][:size])
            self.assertEqual(subject.inspect(reader, process, state, 0x1000000, []), (kind, True))

    def test_matching_prepare_wrapper_never_enables_failed_merge(self):
        for prepare in (False, True):
            with self.subTest(prepare=prepare):
                receipt = subject.qualification_receipt(123, 456, 0x20000, prepare)
                self.assertTrue(receipt['qualified'])
                self.assertEqual(receipt['kit_prepare_qualified'], prepare)
                self.assertFalse(receipt['kit_apply_qualified'])
                self.assertFalse(receipt['kit_qualified'])
                self.assertFalse(receipt['kit_merge_candidate'])

    def test_owner_budget_keeps_separate_identity_candidate_disabled(self):
        for prepare in (False, True):
            receipt = subject.qualification_receipt(123, 456, 0x20000, prepare, True)
            self.assertFalse(receipt['kit_merge_candidate'])
            self.assertFalse(receipt['kit_apply_qualified'])
            self.assertFalse(receipt['kit_qualified'])

    def test_clothing_candidate_has_independent_preparation_gate(self):
        for prepare in (False, True):
            receipt = subject.qualification_receipt(123, 456, 0x20000, prepare, False, True)
            self.assertEqual(receipt['wardrobe_candidate'],prepare)
            self.assertFalse(receipt['kit_merge_candidate'])

    def test_duplicate_linked_program_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            fields, state, process, _ = self.fake_snapshot(folder)
            with (state.parent / 'shvi/shvi.log').open('a') as file:
                file.write('script linked 210000 name 0x48391B87\n')
            with self.assertRaises(subject.live.Refusal):
                subject.inspect(subject.live.BudgetReader(lambda address, size: fields[address][:size]), process, state, 0x1000000, [])

    def test_changing_snapshot_refused(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(subject.live, 'find_title', return_value=0x100000):
            fields, state, process, _ = self.fake_snapshot(folder)
            calls = 0
            def read(address, size):
                nonlocal calls
                if address == 0x300000 + subject.ENTRY:
                    calls += 1
                    if calls == 2:
                        return b'\xff' * size
                return fields[address][:size]
            with self.assertRaises(subject.live.Refusal):
                subject.inspect(subject.live.BudgetReader(read), process, state, 0x1000000, [])
            self.assertEqual(process.verified, 0)

    def test_startup_provenance_waits_for_complete_unique_lines(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'shvi.log'
            poller = subject.LinkProvenance()
            self.assertFalse(poller.poll(path))
            path.write_bytes(b'native base global 100800\nscript linked 200000 name 0x48391B87')
            self.assertFalse(poller.poll(path))
            with path.open('ab') as file:
                file.write(b'\n')
            self.assertTrue(poller.poll(path))
            with path.open('ab') as file:
                file.write(b'script linked 210000 name 0x48391B87\n')
            with self.assertRaises(subject.live.Refusal):
                poller.poll(path)

    def test_startup_log_read_is_incrementally_bounded(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'shvi.log'
            path.write_bytes(b'benign\n' * 45000 + b'native base global 100800\nscript linked 200000 name 0x48391B87\n')
            poller = subject.LinkProvenance()
            self.assertFalse(poller.poll(path))
            self.assertEqual(poller.offset, 256 << 10)
            self.assertTrue(poller.poll(path))

    def test_no_vm_handle_or_title_hash_before_link_evidence(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'state.json'
            home = Path(folder) / 'shvi'
            home.mkdir()
            path.write_text(json.dumps({'pid': 123, 'identity': {'image': 'fake.exe', 'created': 456}}))
            with patch.object(sys, 'argv', ['qualify_trainer.py', '--state', str(path), '--exe','invented.exe','--wait-seconds', '0']), patch.object(subject, 'verify_owned_identity') as identity, patch.object(subject.live, 'Process') as vm_process, patch.object(subject.live, 'profile') as profile:
                with self.assertRaises(subject.live.Refusal):
                    subject.main()
                identity.assert_called()
                vm_process.assert_not_called()
                profile.assert_not_called()
            receipt = json.loads((home / 'appearance_qualification.json').read_text())
            self.assertFalse(receipt['qualified'])
            self.assertIn('no VM handle', receipt['reason'])

    def test_heavy_qualification_follows_link_barrier(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'state.json'
            (Path(folder) / 'shvi').mkdir()
            path.write_text(json.dumps({'pid': 123, 'identity': {'image': 'fake.exe', 'created': 456}}))
            events = []
            class Process:
                pid = 123
                def verify(self):
                    pass
                def read(self, address, size):
                    return bytes(size)
                def close(self):
                    events.append('close')
            def profile(_):
                events.append('title-hash')
                return 0x1000000, []
            def process(_):
                events.append('VM-handle')
                return Process()
            with patch.object(sys, 'argv', ['qualify_trainer.py', '--state', str(path), '--exe','invented.exe','--wait-seconds', '0']), patch.object(subject, 'verify_owned_identity'), patch.object(subject, 'wait_for_link', side_effect=lambda *args: events.append('link-ready')), patch.object(subject.live, 'profile', side_effect=profile), patch.object(subject.live, 'Process', side_effect=process), patch.object(subject, 'inspect', return_value=(0x20000, True)), patch.object(sys, 'stdout', io.StringIO()):
                self.assertEqual(subject.main(), 0)
            self.assertEqual(events, ['link-ready', 'title-hash', 'VM-handle', 'close'])


if __name__ == '__main__':
    unittest.main()
