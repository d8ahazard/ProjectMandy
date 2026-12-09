"""Synthetic read-only wardrobe contracts; no process/native access or game data."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe import service as w


class WardrobeServiceTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.shoes = w.codec.signed_joaat(b'shoes')
        self.hair = w.codec.signed_joaat(b'hair')
        self.graph = self.write('graph.json', {'nodes': [
            {'owner': 0, 'key': '0x12340001', 'category': w.hx(self.shoes), 'kind': 'leaf-kit'},
            {'owner': 0, 'key': w.hx(w.MANDY_IDENTITY[0]), 'category': w.hx(self.hair), 'kind': 'leaf-kit'},
            {'included_kits': [{'key': '0x12340001', 'state': '0x11223344'}]},
        ]})
        self.scene = self.write('scene.json', {'status': 'snapshot', 'read_only': True,
            'pid': 1234, 'identity': {'image': 'synthetic.exe', 'created': 134404854881012839},
            'count': 2, 'selected_kits': [
                {'key': '0x12340001', 'selected_state': '0x11223344'},
                {'key': w.hx(w.MANDY_IDENTITY[0]), 'selected_state': '0x44e21c90'},
            ]})

    def write(self, name, value):
        path = self.root / name
        path.write_text(json.dumps(value))
        return str(path)

    def scene_request(self, **values):
        return dict({'id': 'synthetic-1', 'op': 'catalog', 'source': 'scene', 'body': 'current',
                     'scene_input': self.scene, 'catalog_inputs': [self.graph]}, **values)

    def test_scene_category_protection_without_ownership_or_gender_inference(self):
        reply = w.dispatch(self.scene_request())
        self.assertTrue(reply['ok'])
        self.assertEqual(reply['id'], 'synthetic-1')
        result = reply['result']
        kinds = {row['id']: row['kind'] for row in result['categories']}
        self.assertEqual(kinds[w.hx(self.hair)], 'identity')
        self.assertEqual(kinds[w.hx(self.shoes)], 'clothing')
        for row in result['items']:
            self.assertTrue(row['scene'])
            self.assertFalse(row['ownership_known'])
            self.assertFalse(row['owned'])
            self.assertFalse(row['compatible'])
            self.assertEqual(row['body'], 'unknown')
        self.assertFalse(result['caps']['apply'])
        self.assertFalse(result['caps']['restore_scene'])

    def test_scene_snapshot_has_provenance_and_does_not_mutate_input(self):
        before = Path(self.scene).read_bytes()
        reply = w.dispatch(self.scene_request(op='scene_snapshot', output_dir=str(self.root / 'captured'),
            expected_pid=1234, expected_creation='134404854881012839', scene_origin='synthetic original scene'))
        self.assertTrue(reply['ok'])
        out = Path(reply['result']['snapshot']['path'])
        capture = json.loads(out.read_text())
        self.assertEqual(capture['count'], 2)
        self.assertEqual(len(capture['protected_mandy_identity']), len(w.MANDY_IDENTITY))
        self.assertEqual(capture['source_receipt']['sha256'], hashlib.sha256(before).hexdigest())
        self.assertFalse(capture['mutation_performed'])
        self.assertFalse(capture['restore_supported'])
        self.assertEqual(Path(self.scene).read_bytes(), before)

    def test_scene_identity_mismatch_and_empty_snapshot_refuse(self):
        self.assertFalse(w.dispatch(self.scene_request(expected_pid=99))['ok'])
        empty = self.write('empty.json', {'status': 'snapshot', 'read_only': True, 'count': 0, 'selected_kits': []})
        self.assertFalse(w.dispatch(self.scene_request(scene_input=empty))['ok'])

    def test_ambiguous_category_is_unknown_and_protected(self):
        report = self.write('ambiguous.json', {'nodes': [
            {'key': '0x12340001', 'category': w.hx(self.hair)},
            {'key': '0x12340001', 'category': w.hx(self.shoes)}]})
        reply = w.dispatch(self.scene_request(catalog_inputs=[report]))
        item = next(row for row in reply['result']['items'] if row['kit'] == '0x12340001')
        self.assertEqual(item['category_kind'], 'unknown')
        self.assertTrue(item['identity_protected'])

    def test_duplicate_json_and_definition_mismatch_refuse(self):
        bad = self.root / 'duplicate.json'
        bad.write_text('{"nodes":[],"nodes":[]}')
        self.assertFalse(w.dispatch(self.scene_request(catalog_inputs=[str(bad)]))['ok'])
        mismatch = self.write('mismatch.json', {'rows': [{'key': '0x00000001',
            'definition_key': '0x00000002', 'definition_category': w.hx(self.shoes)}]})
        self.assertFalse(w.dispatch(self.scene_request(catalog_inputs=[mismatch]))['ok'])

    def test_full_catalog_is_partial_and_never_means_owned(self):
        reply = w.dispatch({'op': 'catalog', 'source': 'full_compatible_catalog', 'body': 'current',
                            'catalog_inputs': [self.graph]})
        self.assertTrue(reply['ok'])
        self.assertEqual(reply['result']['status'], 'partial')
        self.assertFalse(reply['result']['catalog_complete'])
        for row in reply['result']['items']:
            self.assertFalse(row['ownership_known'])
            self.assertFalse(row['compatible'])

    def pedtype_policy(self):
        from projectmandy_catalog import pedtype
        return dict(schema='ProjectMandy.PedtypePolicy',version=1,read_only=True,no_native_calls=True,
            property_key='0x3a57a0fc',mode=0,guard_sha256=[row[2] for row in pedtype.GUARDS])

    def test_registered_catalog_uses_exact_states_and_pedtype_without_fit_claim(self):
        path = self.write('registered.json', {'status': 'runtime_wardrobe_catalogue',
            'schema': 1, 'read_only': True, 'registry_owner': 0, 'pid': 123,
            'identity': {'created': '999'},
            'title_sha256': 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',
            'rows': [{'key': '0x123', 'category': w.hx(self.shoes),
                'state_keys': ['0x567', '0x568'], 'pedtype_values': ['0x6d155a1b'],
                'body': 'male', 'ancestry_complete': True, 'qualifier_lookup_verified':True,
                'pedtype_policy': self.pedtype_policy()}]})
        with patch.object(w, 'recovered_item_names', return_value=({}, {})):
            result = w.dispatch({'op': 'catalog', 'source': 'full_compatible_catalog',
                'body': 'female', 'catalog_inputs': [path]})['result']
        self.assertEqual(result['pagination']['total_items'], 2)
        self.assertEqual({r['state'] for r in result['items']}, {'0x00000567', '0x00000568'})
        self.assertTrue(all(r['body'] == 'female' for r in result['items']))
        self.assertTrue(all(not r['compatible'] and not r['ownership_known'] for r in result['items']))
        self.assertFalse(result['caps']['apply'])
        report=json.loads(Path(path).read_text());report['rows'][0]['qualifier_lookup_verified']=False;Path(path).write_text(json.dumps(report))
        with patch.object(w,'recovered_item_names',return_value=({},{})):
            blocked=w.dispatch({'op':'catalog','source':'full_compatible_catalog','body':'female','catalog_inputs':[path]})['result']
        self.assertEqual(blocked['pagination']['total_items'],0)

    def test_registered_category_filter_builds_only_matching_items_but_keeps_categories(self):
        hat = w.codec.signed_joaat(b'hats')
        path = self.write('filtered-registered.json', {'status': 'runtime_wardrobe_catalogue',
            'schema': 1, 'read_only': True, 'registry_owner': 0, 'pid': 123,
            'identity': {'created': '999'},
            'title_sha256': 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',
            'rows': [{'key': '0x123', 'category': w.hx(self.shoes),
                'state_keys': ['0x567', '0x568'], 'pedtype_values': ['0x6d155a1b'],
                'ancestry_complete': True}, {'key': '0x124', 'category': w.hx(hat),
                'state_keys': ['0x777', '0x778'], 'pedtype_values': ['0x1c2b2213'],
                'ancestry_complete': True}]})
        with patch.object(w, 'recovered_item_names', return_value=({}, {})), \
             patch.object(w, 'kit_item', wraps=w.kit_item) as create:
            result = w.dispatch({'op': 'catalog', 'source': 'full_compatible_catalog',
                'category': w.hx(self.shoes), 'catalog_inputs': [path]})['result']
        self.assertEqual(create.call_count, 2)
        self.assertEqual(result['total'], 2)
        self.assertEqual({r['id'] for r in result['categories']}, {w.hx(self.shoes), w.hx(hat)})

    def test_named_scene_clothes_and_bodyhair_nails_remain_separate(self):
        for name in ('hoodies', 'basebottoms', 'socks', 'tanktops'):
            self.assertEqual(w.category_info(w.codec.signed_joaat(name.encode()))['kind'], 'clothing')
        for name in ('bodyhair', 'haircolor', 'browscolor', 'fingernails', 'toenails', 'nails', 'bodynipples', 'bodygenitals'):
            self.assertEqual(w.category_info(w.codec.signed_joaat(name.encode()))['kind'], 'identity')
        row = w.dispatch(self.scene_request())['result']['items'][0]
        self.assertEqual(row['key'], row['kit'])
        self.assertEqual(row['state'], '0x11223344')

    def test_gender_filter_excludes_unknown_without_claiming_empty_catalog(self):
        for body in ('female', 'male'):
            reply = w.dispatch(self.scene_request(body=body))
            self.assertFalse(reply['ok'])
            self.assertEqual(reply['result']['status'], 'partial')
            self.assertEqual(reply['result']['pagination']['total_items'], 0)
            self.assertTrue(any('unknown body classification' in line for line in reply['result']['summary']))
        self.assertTrue(w.dispatch(self.scene_request(body='current'))['ok'])

    def test_pagination_is_bounded_and_complete(self):
        graph = self.write('many.json', {'nodes': [{'key': hex(0x20000000 + i),
            'category': w.hx(self.shoes), 'kind': 'leaf-kit'} for i in range(125)]})
        ids = []
        catalog_ids = set()
        for offset, count, more in ((0, 50, True), (50, 50, True), (100, 25, False)):
            reply = w.dispatch({'op': 'catalog', 'source': 'full_compatible_catalog', 'body': 'current',
                'catalog_inputs': [graph], 'offset': offset, 'limit': 50})
            self.assertTrue(reply['ok'])
            self.assertEqual(len(reply['result']['items']), count)
            self.assertEqual(reply['result']['pagination']['total_items'], 125)
            self.assertEqual(reply['result']['pagination']['has_more'], more)
            self.assertLess(len(json.dumps(reply).encode()), 65536)
            catalog_ids.add(reply['result']['catalog_id'])
            ids.extend(row['id'] for row in reply['result']['items'])
        self.assertEqual(len(set(ids)), 125)
        self.assertEqual(len(catalog_ids), 1)
        self.assertFalse(w.dispatch({'op': 'catalog', 'source': 'full_compatible_catalog',
            'catalog_inputs': [graph], 'limit': 51})['ok'])

    def inventory(self, rows):
        graph = {'c0000002': rows, 'c0000003': {'999': self.row(0x9876)}}
        return patch.multiple(w, _inventory_graph=lambda _, list_key=None: graph,
                              recovered_item_names=lambda: ({0x1234: 'garment_s01_pants_test_fr1_001'}, {'synthetic': True}))

    @staticmethod
    def row(item, quantity=1):
        return {'item': item, 'quantity': quantity, 'equipped': False, 'parent_guid': '18446744073709551615'}

    def test_owned_inventory_is_actual_owner_guid_and_quantity(self):
        save = SimpleNamespace(document=None, raw=b'synthetic', path=Path('synthetic-save'))
        with self.inventory({'18446744073709551614': self.row(0x1234), '2': self.row(0x9876, 0)}), \
             patch.object(w.codec, 'read_save', return_value=save):
            reply = w.dispatch({'id': 4, 'op': 'catalog', 'source': 'owned', 'body': 'female',
                                'owner': 'lucia', 'save_input': 'synthetic-save'})
        self.assertTrue(reply['ok'])
        item = reply['result']['items'][0]
        self.assertEqual(item['guid'], '18446744073709551614')
        self.assertEqual(item['inventory_id'], '0xc0000002')
        self.assertTrue(item['ownership_known'] and item['owned'])
        self.assertFalse(item['compatible'])
        self.assertEqual(item['body'], 'female')
        self.assertIn('unverified', item['compatibility_status'])

    def test_wardrobe_parser_selects_secondary_list_and_preserves_guid(self):
        def rows(item):
            return {'$0xb4bfeab1': {'$data': [18446744073709551614]},
                    '$0xc5730137': {'$data': [0]}, '$0xbe8e255c': {'$data': [item]},
                    '$0x12ae4287': {'$data': [123]}, '$0xe3fead7a': {'$data': [1]}, '$0x63b44f39': [False]}
        payload = {'$0x7a47cb05': {'$0xd3f59a5e': {'$0x789bdd41': [
            {'$0x3e226822': 0xc0000002, '$0xfc8f2620': rows(111), '$0x9098d12e': rows(222),
             '$0xd558e4da': {'$data': [18446744073709551615]}},
            {'$0x3e226822': 0xb0000001, '$0xfc8f2620': rows(333),
             '$0xd558e4da': {'$data': [18446744073709551615]}}]}}}
        document = SimpleNamespace(blocks=[SimpleNamespace(key='code:d3f59a5e',
            value=w.codec.parse_json(json.dumps(payload).encode()))])
        main = w._inventory_graph(document)
        wardrobe = w._inventory_graph(document, list_key='$0x9098d12e')
        self.assertEqual(main['c0000002']['18446744073709551614']['item'], 111)
        self.assertEqual(wardrobe['c0000002']['18446744073709551614']['item'], 222)
        self.assertNotIn('b0000001', wardrobe)

    def test_owned_runtime_mapping_requires_exact_save_guid_leaf_and_selection(self):
        name = 'synthetic_garment'; ident = w.codec.signed_joaat(name.encode())
        row = {'guid': '18446744073709551614', 'item_hash': w.hx(ident)}
        proof = {'status': 'ownership_mapping', 'read_only': True, 'pid': 1234,
                 'identity': {'created': '134404854881012839'},
                 'source_save_sha256': 'synthetic-sha', 'inventory_id': '0xc0000002',
                 'runtime_ownership_links': [{'guid': row['guid'], 'item_hash': w.hx(ident),
                     'key': w.hx(ident), 'name': name, 'state': '0x11223344',
                     'category': w.hx(self.shoes), 'runtime_kind': 'leaf-kit', 'selected_state_verified': True}]}
        receipt = {'sha256': 'synthetic-sha', 'inventory_id': '0xc0000002'}
        meta = {'reports': [[], proof], 'protected': set()}
        other = dict(row, guid='18446744073709551613')
        w.annotate_owned_runtime([row, other], receipt, meta)
        self.assertEqual(row['runtime_key'], w.hx(ident))
        self.assertEqual(row['runtime_state'], '0x11223344')
        self.assertNotIn('runtime_key', other)
        wrongsave = dict(row); wrongsave.pop('runtime_key')
        w.annotate_owned_runtime([wrongsave], dict(receipt, sha256='other-save'), meta)
        self.assertNotIn('runtime_key', wrongsave)
        proof['runtime_ownership_links'][0]['selected_state_verified'] = False
        with self.assertRaises(ValueError): w.annotate_owned_runtime([row], receipt, meta)

    def test_native_item_definition_mapping_can_prove_distinct_runtime_key(self):
        row = {'guid': '18446744073709551614', 'item_hash': '0x12345678'}
        proof = {'status': 'ownership_item_mapping', 'schema': 1, 'read_only': True,
            'pid': 1234, 'identity': {'created': '134404854881012839'},
            'title_sha256': 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',
            'source_save_sha256': 'synthetic-sha', 'inventory_id': '0xc0000002',
            'runtime_item_links': [{'guid': row['guid'], 'item_hash': row['item_hash'],
                'native_owner': 0, 'runtime_kind': 'leaf-kit', 'state_registered': True,
                'runtime_key': '0x87654321', 'runtime_state': '0x55555555',
                'runtime_category': w.hx(self.shoes)}]}
        receipt = {'sha256': 'synthetic-sha', 'inventory_id': '0xc0000002'}
        w.annotate_owned_runtime([row], receipt, {'reports': [proof], 'protected': set()})
        self.assertEqual(row['runtime_key'], '0x87654321')
        self.assertIn('selected state and target fit unverified', row['runtime_mapping_status'])
        for field, value in (('native_owner', 1), ('state_registered', False), ('runtime_category', w.hx(self.hair))):
            entry = proof['runtime_item_links'][0]; before = entry[field]; entry[field] = value
            unmapped = {'guid': row['guid'], 'item_hash': row['item_hash']}
            w.annotate_owned_runtime([unmapped], receipt, {'reports': [proof], 'protected': set()})
            self.assertNotIn('runtime_key', unmapped)
            entry[field] = before

    def test_new_session_native_mapping_replaces_stale_selected_pid(self):
        name = 'synthetic_garment'; ident = w.codec.signed_joaat(name.encode()); guid = '18446744073709551614'
        old = {'status': 'ownership_mapping', 'read_only': True, 'pid': 1,
            'identity': {'created': '999'}, 'source_save_sha256': 'same-save', 'inventory_id': '0xc0000002',
            'runtime_ownership_links': [{'guid': guid, 'item_hash': w.hx(ident), 'key': w.hx(ident),
                'name': name, 'state': '0x111', 'category': w.hx(self.shoes),
                'runtime_kind': 'leaf-kit', 'selected_state_verified': True}]}
        fresh = {'status': 'ownership_item_mapping', 'schema': 1, 'read_only': True, 'pid': 2,
            'identity': {'created': '1000'}, 'source_save_sha256': 'same-save', 'inventory_id': '0xc0000002',
            'title_sha256': 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',
            'runtime_item_links': [{'guid': guid, 'item_hash': w.hx(ident), 'native_owner': 0,
                'runtime_kind': 'leaf-kit', 'state_registered': True, 'runtime_key': '0x222',
                'runtime_state': '0x333', 'runtime_category': w.hx(self.shoes)}]}
        item = {'guid': guid, 'item_hash': w.hx(ident)}
        w.annotate_owned_runtime([item], {'sha256': 'same-save', 'inventory_id': '0xc0000002'},
                                {'reports': [old, fresh], 'protected': set()})
        self.assertEqual(item['runtime_mapping_pid'], 2)
        self.assertEqual(item['runtime_mapping_creation'], '1000')
        self.assertEqual(item['runtime_key'], '0x00000222')

    def test_owned_catalog_variants_are_explicit_candidates_not_verified_mappings(self):
        item = {'id': 'inventory:0xc0000002:999999999999999999', 'guid': '999999999999999999',
                'item_hash': '0x1234', 'label': 'Saved garment', 'ownership_known': True,
                'owned': True, 'body': 'unknown', 'compatible': False}
        proof = {'status': 'ownership_catalog_candidates', 'schema': 1, 'read_only': True,
            'projection': 'experimental_same_key_catalog', 'pid': 1234, 'identity': {'created': '999'},
            'title_sha256': 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',
            'source_save_sha256': 'same-save', 'inventory_id': '0xc0000002',
            'runtime_catalog_candidates': [{'guid': item['guid'], 'item_hash': item['item_hash'],
                'candidate_available': True, 'candidate_key': item['item_hash'],
                'runtime_kind': 'leaf-kit', 'candidate_category': w.hx(self.shoes),
                'candidate_states': ['0x111', '0x222'], 'candidate_body': 'female'}]}
        receipt = {'sha256': 'same-save', 'inventory_id': '0xc0000002'}
        meta = {'reports': [proof], 'protected': set()}
        variants = w.expand_owned_candidates([item], receipt, meta)
        self.assertEqual(len(variants), 2); self.assertEqual(len({v['id'] for v in variants}), 2)
        self.assertEqual({v['runtime_candidate_state'] for v in variants}, {'0x00000111', '0x00000222'})
        for variant in variants:
            self.assertTrue(variant['runtime_candidate_available'] and variant['owned'])
            self.assertFalse(variant['compatible']); self.assertFalse(variant['variant_ownership_known'])
            self.assertNotIn('runtime_mapping_verified', variant)
            self.assertNotIn('runtime_key', variant)
            self.assertEqual(variant['runtime_candidate_pid'], 1234)
            self.assertIn(' / catalog ', variant['label'])
        self.assertNotIn('runtime_candidate_available', item)
        self.assertEqual(w.expand_owned_candidates([item], dict(receipt, sha256='other'), meta), [item])
        proof['runtime_catalog_candidates'][0]['candidate_category'] = w.hx(self.hair)
        with self.assertRaises(ValueError): w.expand_owned_candidates([item], receipt, meta)

    def test_model_outfit_report_array_can_coexist_with_registry_catalog(self):
        report = self.write('model-array.json', [{'key': '0x123', 'who': 'Lucia', 'slots': 1,
            'rows': [{'key0': '0x456', 'index': 0}]}])
        reply = w.dispatch({'op': 'catalog', 'source': 'full_compatible_catalog',
                            'catalog_inputs': [report, self.graph]})
        self.assertTrue(reply['ok'])
        self.assertTrue(any(item['id'].startswith('outfit:') for item in reply['result']['items']))

    def test_empty_inventory_differs_from_zero_quantity_or_missing_owner(self):
        save = SimpleNamespace(document=None, raw=b'synthetic', path=Path('synthetic-save'))
        for graph, expected in (({'c0000002': {}}, 'verified_empty'),
                                ({'c0000002': {'1': self.row(1, 0)}}, 'partial'), ({}, 'unavailable')):
            with patch.object(w.codec, 'read_save', return_value=save), \
                 patch.object(w, '_inventory_graph', return_value=graph), \
                 patch.object(w, 'recovered_item_names', return_value=({}, {})):
                reply = w.dispatch({'op': 'catalog', 'source': 'owned', 'save_input': 'synthetic-save'})
            self.assertEqual(reply['result']['status'], expected)
            self.assertEqual(reply['ok'], expected == 'verified_empty')

    def test_mutations_and_absent_catalog_are_explicitly_unavailable(self):
        for op in ('preview', 'apply', 'remove', 'restore_scene'):
            reply = w.dispatch({'id': op, 'op': op})
            self.assertFalse(reply['ok'])
            self.assertEqual(reply['id'], op)
            self.assertFalse(any(reply['result']['caps'].values()))
        reply = w.dispatch({'op': 'catalog', 'source': 'full_compatible_catalog'})
        self.assertFalse(reply['ok'])
        self.assertEqual(reply['result']['status'], 'unavailable')


if __name__ == '__main__': unittest.main()
