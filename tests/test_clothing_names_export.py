"""Synthetic item/qualifier provenance, no recovered names or process reads."""
import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import clothing_names_export as probe


class ClothingNamesExport(unittest.TestCase):
    def fixture(self):
        base = dict(schema=1, status='runtime_item_display_names', read_only=True,
                    title_sha256=probe.live.TITLE_SHA256, pid=7, creation_filetime='8',
                    provenance=[{'sha256': 'synthetic'}], rows=[dict(key='0x1', category='0x2',
                    item_name_text='Synthetic dress', runtime_text_verified=True)])
        capture = dict(read_only=True, no_native_calls=True, pid=7, creation_filetime='8',
                       rows=[dict(key='0x1', category='0x2', item_name_text='Synthetic dress',
                         qualifier_text='Synthetic blue', runtime_text_verified=True,
                         label_types=[{'type_key': '0x73186832', 'values': ['0x3']}])])
        return base, capture

    def test_exact_pinned_qualifier_preserves_original_and_item_semantics(self):
        base, capture = self.fixture(); before = copy.deepcopy(base)
        out = probe.enrich_report(base, [(capture, 'synthetic')])
        self.assertEqual(base, before)
        self.assertEqual(out['rows'][0]['qualifier_text'], 'Synthetic blue')
        self.assertTrue(out['rows'][0]['item_qualifier_verified'])
        self.assertFalse(out['rows'][0]['state_specific_label_verified'])
        self.assertFalse(out['qualifier_enrichment']['state_color_authority'])

    def test_modified_or_other_process_or_conflicting_captures_refuse(self):
        base, capture = self.fixture()
        for change, digest in [({}, 'wrong'), ({'pid': 9}, 'synthetic'),
                               ({'no_native_calls': False}, 'synthetic')]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                probe.enrich_report(base, [({**capture, **change}, digest)])
        conflict = copy.deepcopy(capture); conflict['rows'][0]['qualifier_text'] = 'Other color'
        with self.assertRaisesRegex(ValueError, 'conflicting'):
            probe.enrich_report(base, [(capture, 'synthetic'), (conflict, 'synthetic')])

    def test_category_and_name_are_exact_not_similarity_matches(self):
        base, capture = self.fixture()
        capture['rows'][0]['category'] = '0x3'
        out = probe.enrich_report(base, [(capture, 'synthetic')])
        self.assertNotIn('qualifier_text', out['rows'][0])
        capture['rows'][0]['category'] = '0x2'; capture['rows'][0]['item_name_text'] = 'Guess'
        with self.assertRaisesRegex(ValueError, 'conflicts'):
            probe.enrich_report(base, [(capture, 'synthetic')])

    def test_pinned_utf8_text_repairs_only_reversible_old_encoding_error(self):
        base, capture = self.fixture()
        correct = 'Synthetic café'
        base['rows'][0]['item_name_text'] = correct.encode('utf-8').decode('cp1252')
        capture['rows'][0]['item_name_text'] = correct
        out = probe.enrich_report(base, [(capture, 'synthetic')])
        self.assertEqual(out['rows'][0]['item_name_text'], correct)
        self.assertEqual(out['qualifier_enrichment']['exact_encoding_repairs'], 1)


if __name__ == '__main__': unittest.main()
