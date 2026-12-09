from pathlib import Path
import json
import os
import random
import struct
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_save import codec, worker


def jsav(raws, keys=None):
    keys = keys or list(range(1, len(raws) + 1))
    doc = b'{"CodeSaveBlocks":[' + b','.join(raws) + b'],"ScriptSaveBlocks":[]}'
    index_end = 16 + 20 * len(raws)
    start = (index_end + 15) & ~15
    header = bytearray(start)
    struct.pack_into('<4sIII', header, 0, b'JSAV', 3, len(raws), 0)
    position = len(b'{"CodeSaveBlocks":[')
    for i, (key, raw) in enumerate(zip(keys, raws)):
        struct.pack_into('<IIIII', header, 16 + i * 20, key, 1, 0, start + position, len(raw))
        position += len(raw) + 1
    result = bytes(header) + doc
    return result + b'\0' * ((-len(result)) % 16)


def container(root, body, flags=0):
    packed = codec.encode_lz4(body)
    head = bytearray(codec.HEADER)
    struct.pack_into('<4s7I', head, 0, b'ASAV', 2, 1, 3, flags, codec.HEADER,
                     codec.HEADER + len(packed), codec.HEADER + len(body))
    title = 'Synthetic test'.encode('utf-16le')
    head[0x28:0x28 + len(title)] = title
    head[0x128:0x131] = b'SARC0001\0'
    struct.pack_into('<Q', head, 0x168, codec.HEADER + len(packed))
    struct.pack_into('<I', head, 0x160, codec.signed_joaat(head, 0x4bf672ed))
    data = bytes(head) + packed
    metadata = bytearray(296)
    struct.pack_into('<III', metadata, 0, 6, len(data), codec.signed_joaat(data))
    struct.pack_into('<II', metadata, 0x1c, len(data), codec.HEADER + len(body))
    struct.pack_into('<I', metadata, 12, codec.metadata_hash(metadata))
    root.mkdir(parents=True)
    (root / '0').write_bytes(data)
    (root / '1').write_bytes(metadata)
    (root / 'manifest').write_bytes(b'synthetic manifest')
    return root / '0'


class CodecTests(unittest.TestCase):
    def test_inventory_diff_joins_exact_guids_and_parent_identity(self):
        g1, g2 = 18446744073709550001, 18446744073709550002
        def inventory(reverse=False):
            rows = [(g1, 0, 55, 11, 10, False), (g2, 1, 66, 22, 20, True)]
            if reverse:
                rows = [(g2, 0, 66, 22, 20, True), (g1, 1, 55, 11, 10, False)]
            keys = ['$0xb4bfeab1', '$0xc5730137', '$0xbe8e255c', '$0x12ae4287', '$0xe3fead7a', '$0x63b44f39']
            main = {k: {'$data': list(col)} for k, col in zip(keys, zip(*rows))}
            inv = {'$0x3e226822': -1073741822, '$0xfc8f2620': main,
                   '$0xd558e4da': {'$data': [g1, 0] if reverse else [0, g1]}}
            return json.dumps({'$0x7a47cb05': {'$0xd3f59a5e': {'$0x789bdd41': [inv]}}}).encode()
        a = codec.parse_jsav(jsav([inventory()], [0xd3f59a5e]))
        b = codec.parse_jsav(jsav([inventory(True)], [0xd3f59a5e]))
        self.assertEqual(worker._inventory_graph(a), worker._inventory_graph(b))
        self.assertEqual(worker._inventory_owners(a)[0]['owner_inventory_id'], '0xc0000002')

    def test_reordered_writer_ownership_is_refused_before_engine_call(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = container(Path(temporary) / 'source', jsav([b'{"health":100}']))
            with mock.patch.object(worker, '_inventory_owners', return_value={0: {'character': 'jason'}, 1: {'character': 'lucia'}}):
                with mock.patch.object(worker, 'engine') as external:
                    with self.assertRaisesRegex(codec.SaveError, 'Owner layout differs'):
                        worker.edit(codec.read_save(path), Path(temporary) / 'new', {'ammo': [{}]})
                    external.assert_not_called()

    def test_money_selection_uses_owner_not_inventory_order(self):
        view = {'reader_errors': [], 'money': [
            {'inv': 0, 'idx': 4, 'kind': 'cash', 'value': 100, 'max': 20000, 'character': 'jason'},
            {'inv': 7, 'idx': 9, 'kind': 'cash', 'value': 200, 'max': 20000, 'character': 'lucia'}]}
        with mock.patch.object(worker, 'inspect', return_value=view), mock.patch.object(worker, 'edit', return_value={}) as write:
            worker.money_request(None, 'cash', 'lucia', 1234, 'unused')
            self.assertEqual(write.call_args.args[2], {'money': [{'inv': 7, 'idx': 9, 'value': 200, 'newValue': 1234}]})
            with self.assertRaisesRegex(codec.SaveError, 'supported limit'):
                worker.money_request(None, 'cash', 'lucia', 999999, 'unused')

    def test_lz4_literal_match_overlap_and_random_roundtrip(self):
        rng = random.Random(42)
        for data in [b'', b'A', b'0123456789' * 10000, b'A' * 100001,
                     rng.randbytes(30000), bytes(range(256)) * 400]:
            self.assertEqual(codec.decode_lz4(codec.encode_lz4(data), len(data)), data)

    def test_lz4_refuses_corrupt_ranges_and_size_bombs(self):
        for raw, size in [(b'\xf0', 4), (b'\x00\x00\x00', 4), (b'\x10A\x02\x00', 5),
                          (b'\x20A', 2), (b'\x10A', codec.MAX_BYTES + 1)]:
            with self.assertRaises(codec.SaveError):
                codec.decode_lz4(raw, size)

    def test_duplicate_members_and_wide_guid_remain_exact(self):
        raw = b'{"name":1,"name":2,"guid":18446744073709551615}'
        parsed = codec.parse_jsav(jsav([raw]))
        value = parsed.blocks[0].value
        self.assertEqual([v for k, v in value if k == 'name'], [1, 2])
        self.assertEqual(codec.member(value, 'guid'), 18446744073709551615)
        with self.assertRaises(codec.SaveError):
            codec.member(value, 'name')
        self.assertEqual(codec.json_stats(value)['types']['wide_integer_tokens'], 1)

    def test_index_must_match_document_and_cannot_overlap(self):
        body = bytearray(jsav([b'{"x":1}', b'{"y":2}']))
        struct.pack_into('<I', body, 16 + 20 + 12, struct.unpack_from('<I', body, 16 + 12)[0])
        with self.assertRaises(codec.SaveError):
            codec.parse_jsav(bytes(body))
        body = bytearray(jsav([b'{"x":1}']))
        struct.pack_into('<I', body, 16 + 16, 2)
        with self.assertRaises(codec.SaveError):
            codec.parse_jsav(bytes(body))

    def test_nonfinite_json_is_refused(self):
        with self.assertRaises(codec.SaveError):
            codec.parse_jsav(jsav([b'{"x":NaN}']))

    def test_container_checksums_and_exact_noop(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = container(Path(temporary) / 'source', jsav([b'{"health":100}']))
            save = codec.read_save(path)
            self.assertEqual(codec.rebuild_plain(save, save.document.raw),
                             (path.read_bytes(), path.with_name('1').read_bytes(), path.with_name('manifest').read_bytes()))
            bad = bytearray(path.with_name('1').read_bytes())
            bad[8] ^= 1
            path.with_name('1').write_bytes(bad)
            with self.assertRaises(codec.SaveError):
                codec.read_save(path)

    def test_encrypted_container_is_explicitly_refused(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = container(Path(temporary) / 'source', jsav([b'{"health":100}']), flags=0x180)
            with self.assertRaisesRegex(codec.SaveError, 'Encrypted'):
                codec.read_save(path)

    def test_rebuilt_plain_container_reparses_and_preserves_duplicates(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = container(Path(temporary) / 'source', jsav([b'{"health":100,"x":1,"x":2}']))
            save = codec.read_save(path)
            body = save.document.raw.replace(b'100', b'200')
            data, metadata, manifest = codec.rebuild_plain(save, body)
            out = Path(temporary) / 'out'; out.mkdir()
            for name, content in [('0', data), ('1', metadata), ('manifest', manifest)]:
                (out / name).write_bytes(content)
            checked = codec.read_save(out / '0')
            self.assertEqual(checked.document.raw, body)
            self.assertEqual([v for k, v in checked.document.blocks[0].value if k == 'x'], [1, 2])

    def test_rebuild_updates_both_native_size_mirrors(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = container(Path(temporary) / 'source', jsav([b'{"health":100}']))
            original = codec.read_save(path)
            body = jsav([b'{"text":"' + b'abcdefghijklmno' * 100 + b'"}'])
            data, metadata, manifest = codec.rebuild_plain(original, body)
            self.assertNotEqual(len(data), len(original.raw))
            self.assertNotEqual(len(body), len(original.document.raw))
            self.assertEqual(codec.u32(metadata, 4), len(data))
            self.assertEqual(codec.u32(metadata, 0x1c), codec.u32(data, 0x18))
            self.assertEqual(codec.u32(metadata, 0x20), codec.u32(data, 0x1c))
            self.assertEqual(codec.u32(metadata, 0x20), codec.HEADER + len(body))
            self.assertEqual(codec.u32(metadata, 12), codec.metadata_hash(metadata))
            target = Path(temporary) / 'out'; target.mkdir()
            for name, value in [('0', data), ('1', metadata), ('manifest', manifest)]:
                (target / name).write_bytes(value)
            self.assertEqual(codec.read_save(target).document.raw, body)

    def test_stale_native_size_mirrors_rejected_even_with_valid_checksums(self):
        for offset in (0x1c, 0x20):
            with self.subTest(offset=offset), tempfile.TemporaryDirectory() as temporary:
                path = container(Path(temporary) / 'source', jsav([b'{"health":100}']))
                metadata = bytearray(path.with_name('1').read_bytes())
                struct.pack_into('<I', metadata, offset, codec.u32(metadata, offset) + 4096)
                struct.pack_into('<I', metadata, 12, codec.metadata_hash(metadata))
                path.with_name('1').write_bytes(metadata)
                with self.assertRaisesRegex(codec.SaveError, 'compressed/expanded sizes'):
                    codec.read_save(path)

    def test_worker_echoes_id_and_errors_without_traceback(self):
        response = worker.dispatch({'id': 'req-17', 'op': 'unknown'})
        self.assertEqual(response['id'], 'req-17')
        self.assertFalse(response['ok'])
        self.assertEqual(response['error']['type'], 'SaveError')

    def test_edit_stages_new_container_and_never_changes_source(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            path = container(root / 'source', jsav([b'{"health":100}']))
            original = {p.name: p.read_bytes() for p in path.parent.iterdir()}
            dependency = root / 'external' / 'story-workbench'; dependency.mkdir(parents=True)
            for name in ('LICENSE', 'NOTICE', 'CREDITS.md'):
                (dependency / name).write_text('Synthetic engine notice', encoding='utf-8')
            class Engine:
                def apply(self, body, edits):
                    return body.replace(b'100', b'200'), [{'what': 'synthetic health'}]
            with mock.patch.object(worker, 'engine', return_value=(None, Engine(), dependency.parent)):
                result = worker.edit(codec.read_save(path), root / 'edited', {'world': {'health': 200}})
                self.assertFalse(result['runtime_qualified'])
                self.assertTrue(result['requires_reload_validation'])
                self.assertIn(b'200', codec.read_save(result['input_for_reload']).document.raw)
                self.assertEqual({p.name: p.read_bytes() for p in path.parent.iterdir()}, original)
                with self.assertRaisesRegex(codec.SaveError, 'NEW directory'):
                    worker.edit(codec.read_save(path), root / 'edited', {})
                with self.assertRaisesRegex(codec.SaveError, 'original save folder'):
                    worker.edit(codec.read_save(path), path.parent / 'bad', {})


if __name__ == '__main__':
    unittest.main()
