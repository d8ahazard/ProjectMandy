"""Invented memory and bindings only; no game data fixtures."""
import hashlib
import importlib.util
from pathlib import Path
import struct
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('transform', Path(__file__).resolve().parents[1] / 'tools/player_transform_qualification.py')
q = importlib.util.module_from_spec(spec)
spec.loader.exec_module(q)


class Reader:
    def __init__(self, body):
        self.body = body
        self.calls = 0
        self.unstable = False

    def read(self, address, size):
        self.calls += 1
        return self.body if not self.unstable or self.calls % 2 else b'!' * size


class QualificationTests(unittest.TestCase):
    def tls_fixture(self, index=18):
        title, rva, bank = 0x100000000, 0x1EBA830, 0xFFFF0000
        original = bytearray(b'\xcc' * 2109)
        original[0x205:0x20E] = b'\x65\x48\x8b\x14\x25\x58\x00\x00\x00'
        body = bytearray(original)
        body[0x205:0x20E] = b'\xe8' + struct.pack('<i', bank + 64 - (title + rva + 0x205 + 5)) + b'\x0f\x1f\x40\x00'
        thunks = bytearray()
        for reg in range(16):
            high, low = reg >> 3, reg & 7
            code = bytes((0x65, 0x48 | high << 2, 0x8b, low << 3 | 4, 0x25, 0x58, 0, 0, 0,
                          0x48 | high << 2 | high, 0x8d, 0x80 | low << 3 | low))
            if low == 4: code += b'\x24'
            thunks.extend((code + struct.pack('<I', index * 8) + b'\xc3').ljust(32, b'\0'))
        class Mapped:
            def __init__(self): self.code, self.bank, self.change = body, thunks, False; self.bank_reads = 0
            def read(self, at, size):
                if at == title + rva and size == 2109: return bytes(self.code)
                if at == bank and size == 512:
                    self.bank_reads += 1
                    return bytes(self.bank) if not self.change or self.bank_reads == 1 else b'!' * 512
                raise ValueError('Unexpected synthetic read')
        spans = (('player-actor-transfer', rva, None, 2109, hashlib.sha256(original).hexdigest()),)
        return title, bank, original, Mapped(), spans

    def test_complete_loader_tls_translation(self):
        title, _, original, reader, spans = self.tls_fixture()
        evidence = []
        with patch.object(q, 'RECREATION_SPANS', spans):
            self.assertEqual(q.verify_recreation(reader, title, {}, evidence=evidence), ['player-actor-transfer'])
        self.assertEqual(evidence[0]['tls_index'], 18)
        self.assertEqual(evidence[0]['verified_register_thunks'], 16)
        self.assertEqual(evidence[0]['original_span_sha256'], hashlib.sha256(original).hexdigest())
        self.assertNotIn('address', evidence[0])

    def test_tls_translation_cannot_hide_unrelated_edits(self):
        for offset in (0, 0x204, 0x20E, 2108):
            title, _, _, reader, spans = self.tls_fixture(); reader.code[offset] ^= 1
            with patch.object(q, 'RECREATION_SPANS', spans), self.assertRaisesRegex(ValueError, 'outside the proven TLS'):
                q.verify_recreation(reader, title, {})

    def test_corrupt_tls_register_index_opcode_and_padding(self):
        for offset in (0, 32 + 3, 64 + 12, 15 * 32 + 16, 31):
            title, _, _, reader, spans = self.tls_fixture(); reader.bank[offset] ^= 1
            with patch.object(q, 'RECREATION_SPANS', spans), self.assertRaisesRegex(ValueError, 'TLS'):
                q.verify_recreation(reader, title, {})
        for index in (0, 4096):
            title, _, _, reader, spans = self.tls_fixture(index)
            with patch.object(q, 'RECREATION_SPANS', spans), self.assertRaisesRegex(ValueError, 'TLS index'):
                q.verify_recreation(reader, title, {})

    def test_wrong_tls_call_register_and_changed_bank_rejected(self):
        title, _, _, reader, spans = self.tls_fixture()
        displacement = struct.unpack_from('<i', reader.code, 0x206)[0]
        struct.pack_into('<i', reader.code, 0x206, displacement - 32)
        with patch.object(q, 'RECREATION_SPANS', spans), self.assertRaisesRegex(ValueError, 'nearby allocation'):
            q.verify_recreation(reader, title, {})
        title, _, _, reader, spans = self.tls_fixture(); reader.change = True
        with patch.object(q, 'RECREATION_SPANS', spans), self.assertRaisesRegex(ValueError, 'bank changed'):
            q.verify_recreation(reader, title, {})

    def test_unmodified_recreation_and_exact_binding_remain_supported(self):
        title, _, original, reader, spans = self.tls_fixture(); reader.code = original
        with patch.object(q, 'RECREATION_SPANS', spans):
            self.assertEqual(q.verify_recreation(reader, title, {}), ['player-actor-transfer'])
        self.assertEqual(reader.bank_reads, 0)
        native = ('invented-native', spans[0][1], 6, 2109, spans[0][4])
        table = {'natives': {'invented-native': {'rva': hex(spans[0][1]), 'args': 5}}}
        with patch.object(q, 'RECREATION_SPANS', (native,)), self.assertRaisesRegex(ValueError, 'binding differs'):
            q.verify_recreation(reader, title, table)

    def test_named_recreation_binding_requires_exact_six_cell_contract(self):
        title, _, original, reader, spans = self.tls_fixture()
        reader.code = original
        native = ('_CHANGE_PLAYER_TO_PED', spans[0][1], 6, 2109, spans[0][4])
        table = {'natives': {'_CHANGE_PLAYER_TO_PED': {'rva': hex(spans[0][1]), 'args': 6}}}
        with patch.object(q, 'RECREATION_SPANS', (native,)):
            self.assertEqual(q.verify_recreation(reader, title, table), ['_CHANGE_PLAYER_TO_PED'])
            table['natives']['_CHANGE_PLAYER_TO_PED']['args'] = 5
            with self.assertRaisesRegex(ValueError, 'binding differs'):
                q.verify_recreation(reader, title, table)
        self.assertEqual(q.RECREATION_SPANS[0][0], '_CHANGE_PLAYER_TO_PED')

    def snapshot(self, count, tail, *, model=7, player=5, token=0x1FFFF, flag=0):
        raw = bytearray(396)
        struct.pack_into('<III', raw, 384, tail, 0, count)
        raw[tail * 24] = player
        struct.pack_into('<IQ', raw, tail * 24 + 4, token, model)
        raw[tail * 24 + 16] = flag
        return q.observe_queue(Reader(bytes(raw)), 65536)

    def test_retirement_two_loader_tls_sites_preserve_complete_body(self):
        title,bank,_,bank_reader,_=self.tls_fixture()
        rva=0x39a94d0;original=bytearray(b'\xcc'*143);body=bytearray(original)
        for offset,reg in ((0x0b,2),(0x2c,0)):
            original[offset:offset+9]=bytes((0x65,0x48,0x8b,(reg<<3)|4,0x25,0x58,0,0,0))
            body[offset:offset+9]=b'\xe8'+struct.pack('<i',bank+reg*32-(title+rva+offset+5))+b'\x0f\x1f\x40\x00'
        class Retired:
            def read(self,at,size):
                return bytes(body)if at==title+rva and size==143 else bank_reader.read(at,size)
        span=('replacement-old-kind-retire',rva,None,143,hashlib.sha256(original).hexdigest());evidence=[]
        with patch.object(q,'RECREATION_SPANS',(span,)):
            self.assertEqual(q.verify_recreation(Retired(),title,{},evidence=evidence),[span[0]])
            self.assertEqual([x['register']for x in evidence],['rdx','rax'])
            body[-1]^=1
            with self.assertRaisesRegex(ValueError,'outside the proven TLS'):q.verify_recreation(Retired(),title,{})

    def test_paired_enqueue_diagnostic_never_proves_completion(self):
        result = q.compare_submission(self.snapshot(0, 0), self.snapshot(1, 1), player_index=5, model=7)
        self.assertEqual(result['state'], 'matching_enqueue_observed')
        self.assertTrue(result['latest_matches_request'])
        for field in ('completion_authority', 'cancellation_authority', 'resubmission_authority'):
            self.assertFalse(result[field])
        result = q.compare_submission(self.snapshot(15, 15), self.snapshot(16, 0), player_index=5, model=7)
        self.assertEqual(result['state'], 'matching_enqueue_observed')

    def test_stale_echo_full_queue_and_concurrent_producers(self):
        stale = self.snapshot(1, 1)
        self.assertEqual(q.compare_submission(stale, stale, player_index=5, model=7)['state'], 'unchanged')
        full = self.snapshot(16, 0)
        self.assertEqual(q.compare_submission(full, full, player_index=5, model=7)['state'], 'full_queue_unchanged')
        for changed in (self.snapshot(2, 2), self.snapshot(2, 1), self.snapshot(1, 1, model=8), self.snapshot(1, 1, token=8), self.snapshot(1, 1, flag=1)):
            self.assertEqual(q.compare_submission(self.snapshot(0, 0), changed, player_index=5, model=7)['state'], 'concurrent_or_unresolved')
        self.assertEqual(q.compare_submission(full, self.snapshot(15, 0), player_index=5, model=7)['state'], 'queue_count_decreased')

    def test_diagnostic_arguments_are_bounded(self):
        snapshot = self.snapshot(0, 0)
        for player, model in ((True, 7), (256, 7), (5, True), (5, 0), (5, 1 << 64)):
            with self.assertRaises(ValueError):
                q.compare_submission(snapshot, snapshot, player_index=player, model=model)
        with self.assertRaises(ValueError):
            q.compare_submission({}, snapshot, player_index=5, model=7)

    def test_exact_binding_and_body(self):
        body = b'invented wrapper'
        spans = (('SET_PLAYER_MODEL', 256, 3, len(body), hashlib.sha256(body).hexdigest()),)
        table = {'natives': {'SET_PLAYER_MODEL': {'rva': '0x100', 'args': 3}}}
        with patch.object(q, 'SPANS', spans):
            self.assertEqual(q.verify(Reader(body), 65536, table), ['SET_PLAYER_MODEL'])
            table['natives']['SET_PLAYER_MODEL']['args'] = 2
            with self.assertRaisesRegex(ValueError, 'binding differs'):
                q.verify(Reader(body), 65536, table)

    def test_changed_body_refused(self):
        body = b'invented wrapper'
        spans = (('helper', 256, None, len(body), hashlib.sha256(body).hexdigest()),)
        with patch.object(q, 'SPANS', spans):
            with self.assertRaisesRegex(ValueError, 'body differs'):
                q.verify(Reader(b'x' * len(body)), 65536, {})
            reader = Reader(body)
            reader.unstable = True
            with self.assertRaisesRegex(ValueError, 'body changed'):
                q.verify(reader, 65536, {})

    def test_queue_observation_is_not_completion(self):
        raw = bytes(384) + struct.pack('<III', 5, 0xABCD, 2)
        result = q.observe_queue(Reader(raw), 65536)
        self.assertEqual(result['count'], 2)
        self.assertFalse(result['consumer_verified'])
        self.assertFalse(result['completion_authority'])
        self.assertNotIn('address', result)

    def test_queue_bounds_and_stability(self):
        for tail, count in ((16, 0), (0, 17)):
            with self.assertRaisesRegex(ValueError, 'bounds'):
                q.observe_queue(Reader(bytes(384) + struct.pack('<III', tail, 0, count)), 65536)
        reader = Reader(bytes(396))
        reader.unstable = True
        with self.assertRaisesRegex(ValueError, 'changed'):
            q.observe_queue(reader, 65536)


if __name__ == '__main__':
    unittest.main()
