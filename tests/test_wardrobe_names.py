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


if __name__ == '__main__':
    unittest.main()
