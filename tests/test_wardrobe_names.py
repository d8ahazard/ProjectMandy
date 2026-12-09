"""Synthetic name overlays cannot grant wardrobe permissions or change item IDs."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe import service as w


class WardrobeNamesTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'names.json'
        self.category = w.key(w.codec.signed_joaat(b'shoes'))
        self.meta = {'leaves': {0x12340001: {self.category}}}
        self.row = {'key': '0x12340001', 'category': w.hx(self.category),
                    'item_name_text': 'Sample Sneakers', 'runtime_text_verified': True,
                    'state_specific_label_verified': False}

    def write(self, rows, **changes):
        report = {'schema': 1, 'status': 'runtime_item_display_names', 'read_only': True,
                  'title_sha256': 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',
                  'rows': rows}
        report.update(changes)
        self.path.write_text(json.dumps(report))
        return self.path

    def test_names_do_not_override_identity_fit_or_ownership(self):
        item = {'id': 'synthetic:variant', 'key': '0x12340001', 'state': '0x11223344',
                'category': w.hx(self.category), 'label': 'Kit identifier',
                'compatible': False, 'owned': False, 'ownership_known': False,
                'identity_protected': True, 'body': 'unknown'}
        before = copy.deepcopy(item)
        malicious = dict(self.row, owned=True, compatible=True, identity_protected=False,
                         qualifier_text='Red', state='0x99999999')
        receipt, matched = w.apply_display_names([item], self.meta, self.write([malicious]))
        self.assertEqual(matched, 1)
        self.assertEqual(item['label'], 'Sample Sneakers')
        self.assertNotIn('Red', item['label'])
        for field, value in before.items():
            if field != 'label': self.assertEqual(item[field], value)
        self.assertEqual(len(receipt['sha256']), 64)

    def test_names_outside_frozen_key_category_are_not_applied(self):
        item = {'key': '0x12340001', 'category': w.hx(self.category), 'label': 'Unidentified'}
        rows = [dict(self.row, category='0x12340002'), dict(self.row, key='0x12340003')]
        _, matched = w.apply_display_names([item], self.meta, self.write(rows))
        self.assertEqual(matched, 0)
        self.assertEqual(item['label'], 'Unidentified')

    def test_conflicting_or_unverified_text_refuses(self):
        with self.assertRaisesRegex(ValueError, 'conflicting'):
            w.apply_display_names([], self.meta,
                self.write([self.row, dict(self.row, item_name_text='Different Sneakers')]))
        with self.assertRaisesRegex(ValueError, 'unverified'):
            w.apply_display_names([], self.meta,
                self.write([dict(self.row, runtime_text_verified=False)]))
        with self.assertRaisesRegex(ValueError, 'provenance'):
            w.apply_display_names([], self.meta, self.write([self.row], title_sha256='wrong'))

    def test_inventory_hash_alone_does_not_pick_an_ambiguous_category(self):
        second = w.key(w.codec.signed_joaat(b'hats'))
        meta = {'leaves': {0x12340001: {self.category, second}}}
        item = {'item_hash': '0x12340001', 'category': 'inventory:unmapped', 'label': 'Unidentified'}
        _, matched = w.apply_display_names([item], meta,
            self.write([self.row, dict(self.row, category=w.hx(second), item_name_text='Sample Hat')]))
        self.assertEqual(matched, 0)
        self.assertEqual(item['label'], 'Unidentified')

    def test_typed_item_qualifier_labels_without_claiming_state_color(self):
        item = {'id': 'kit:a:b', 'key': '0x12340001', 'state': '0x11223344',
                'category': w.hx(self.category), 'category_label': 'Shoes', 'label': 'Kit identifier',
                'compatible': False, 'ownership_known': False}
        row = dict(self.row, qualifier_text='Dark teal', item_qualifier_verified=True,
                   qualifier_label_type='0x73186832')
        w.apply_display_names([item], self.meta, self.write([row]))
        result, dropped = w.readable_labels([item], self.meta)
        self.assertEqual(result[0]['label'], 'Sample Sneakers — Dark teal')
        self.assertEqual(dropped, 0)
        self.assertFalse(result[0]['compatible']); self.assertFalse(result[0]['ownership_known'])
        self.assertNotIn('state_specific_label_verified', result[0])
        with self.assertRaisesRegex(ValueError, 'typed'):
            w.apply_display_names([], self.meta, self.write([dict(row, qualifier_label_type='0x1')]))

    def test_exact_dedup_keeps_same_named_items_and_all_states(self):
        def item(ident, state, suffix):
            return {'id': suffix, 'key': ident, 'state': state,
                    'category': w.hx(self.category), 'category_label': 'Shoes',
                    'label': 'Sample Sneakers', 'item_name': 'Sample Sneakers',
                    'compatible': False, 'ownership_known': False}
        base = w.key(w.codec.signed_joaat(b'base'))
        meta = {'states': {1: {base, 99}, 2: {base}}}
        rows = [item('1', w.hx(base), 'b'), item('1', w.hx(base), 'a'),
                item('1', '63', 'c'), item('2', w.hx(base), 'd')]
        shown, merged = w.readable_labels(rows, meta)
        self.assertEqual(merged, 1)
        self.assertEqual([x['id'] for x in shown], ['a', 'c', 'd'])
        self.assertEqual(len({x['label'] for x in shown}), 3)
        self.assertTrue(shown[0]['label'].endswith('Base'))
        self.assertNotIn('Base', shown[2]['label'])

    def test_unknowns_hide_identifiers_and_dedup_never_merges_owned_guids(self):
        def item(guid):
            return {'id': guid, 'guid': guid, 'key': '1', 'state': '2',
                    'category': w.hx(self.category), 'category_label': 'Shoes',
                    'label': 'Kit 0x00000001 / 0x00000002', 'owned': True}
        rows, merged = w.readable_labels([item('owned-A'), item('owned-B')], {})
        self.assertEqual(merged, 0)
        self.assertTrue(all('0x' not in row['label'] for row in rows))
        self.assertTrue(all(row['label'].startswith('Unlabeled shoes') for row in rows))
        self.assertTrue(all('preview' in row['label_status'] for row in rows))

    def test_native_itemid_alias_applies_only_to_exact_registered_state(self):
        meta = {**self.meta, 'states': {0x12340001: {1, 2}}}
        items = [dict(id=str(state), key='0x12340001', state=w.hx(state), category=w.hx(self.category),
                      label='Unidentified', compatible=False) for state in (1, 2)]
        row = dict(self.row, label_scope='exact_native_appearance_pair', native_binding_verified=True,
                   native_owner=0, native_item_id='0x98760001', state='0x1')
        _, matched = w.apply_display_names(items, meta, self.write([row]))
        self.assertEqual(matched, 1)
        self.assertEqual(items[0]['label'], 'Sample Sneakers')
        self.assertEqual(items[1]['label'], 'Unidentified')
        self.assertFalse(items[0]['compatible'])
        with self.assertRaisesRegex(ValueError, 'binding'):
            w.apply_display_names([], meta, self.write([dict(row, native_owner=1)]))


if __name__ == '__main__':
    unittest.main()
