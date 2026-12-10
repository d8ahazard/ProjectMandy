"""Invented ItemDB/text fixtures only; no game process, resources or fixtures."""
import copy
from pathlib import Path
import sys
import unittest
from unittest import mock
ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'python'), str(ROOT / 'tools')]
from projectmandy_catalog import garments
from projectmandy_catalog.prepared_garment_names import (
    label_requirements, prepare_snapshot, validate_snapshot, labels_from_snapshot,
    verified_name_source, MAX_LABEL_KEYS)
import wardrobe_names_probe as probe

TITLE = 'a' * 64
LOCALE = 'en-US'


def item(ident=1, primary=11, qualifier=12, *, owner=0):
    return dict(item_key=f'0x{ident:x}', primary_label_key=f'0x{primary:x}' if primary else None,
        primary_label_keys=[f'0x{primary:x}'] if primary else [],
        qualifier_labels={'0x73186832': [f'0x{qualifier:x}']} if qualifier else {},
        label_definition_present=bool(primary or qualifier),
        appearance_pairs=[dict(native_owner=owner, native_key='0x100', state='0x101')])


def database(items=None):
    return dict(schema='ProjectMandy.ItemDefinitions', version=1, complete=True,
        read_only=True, no_native_calls=True, title_sha256=TITLE,
        items=items if items is not None else [item(), item(2, None, None), item(3, 13, 14, owner=1)])


def raw_report(db=None):
    db = db or database()
    return dict(schema=1, status='runtime_garment_display_names', read_only=True, no_native_calls=True,
        title_sha256=TITLE, locale=LOCALE,
        item_projection_sha256=label_requirements(db)['item_projection_sha256'],
        producer_evidence={name: 'b' * 64 for name in
            ('accessor_profile_sha256', 'text_controls_sha256', 'bank_generation_sha256')},
        rows=[dict(label_key='0xb', display_name='Invented top', runtime_text_verified=True),
              dict(label_key='0xc', display_name='Blue', runtime_text_verified=True)],
        unresolved_keys=[], ambiguous_keys=[])


def snapshot(db=None):
    db = db or database()
    return prepare_snapshot(raw_report(db), db, locale=LOCALE, title_sha256=TITLE)


def capture(keys, *, bank=1, conflicts=False):
    nodes = [dict(key=f'0x{k:x}', text=f'Invented label {k}', text_qualified=True) for k in keys]
    if conflicts: nodes.append(dict(nodes[0], text='Another exact-bank value'))
    return dict(bank_tokens=[dict(bank_index=bank, observed_handle=hex(bank), layers=1)],
        default_handle='0x123', resource_pool_capacity=16, text_qualified=True, nodes=nodes)


class PreparedGarmentNamesTests(unittest.TestCase):
    def test_only_exact_alias_primary_and_qualifier_keys_no_fallback(self):
        result = label_requirements(database())
        self.assertEqual(result['keys'], {11, 12})
        self.assertEqual(result['counts'], dict(alias_items=2, primary_label_definitions=1,
            missing_primary_relationships=1, exact_label_keys=2))
        self.assertEqual(result['items'][1]['primary_label_key'], None)
        self.assertNotIn(2, result['keys'])
        self.assertNotIn(13, result['keys'])

    def test_snapshot_is_address_free_and_relationship_bound(self):
        report = raw_report(); report.update(pid=987, address='0xdead')
        value = prepare_snapshot(report, database(), locale=LOCALE, title_sha256=TITLE)
        self.assertNotIn('pid', value); self.assertNotIn('address', value)
        self.assertEqual(value['counts']['missing_primary_relationships'], 1)
        self.assertEqual(validate_snapshot(value, database(), locale=LOCALE, title_sha256=TITLE), value)
        changed = database(); changed['items'][0]['primary_label_key'] = '0x99'; changed['items'][0]['primary_label_keys'] = ['0x99']
        with self.assertRaisesRegex(ValueError, 'relationships changed'):
            validate_snapshot(value, changed, locale=LOCALE, title_sha256=TITLE)

    def test_title_locale_producer_and_unverified_outcomes_refuse(self):
        for field, replacement in [('locale', 'fr-FR'), ('title_sha256', 'c' * 64),
                ('producer_evidence', {}), ('read_only', False), ('no_native_calls', False)]:
            report = raw_report(); report[field] = replacement
            with self.subTest(field=field), self.assertRaises(ValueError):
                prepare_snapshot(report, database(), locale=LOCALE, title_sha256=TITLE)
        report = raw_report(); report['rows'][0]['runtime_text_verified'] = False
        with self.assertRaises(ValueError): prepare_snapshot(report, database(), locale=LOCALE, title_sha256=TITLE)
        value = snapshot(); value['producer_sha256'] = 'c' * 64
        with self.assertRaises(ValueError): validate_snapshot(value, database(), locale=LOCALE, title_sha256=TITLE)

    def test_every_label_has_one_explicit_outcome(self):
        for replacement in [[], [raw_report()['rows'][0]] * 2,
                [dict(raw_report()['rows'][0], label_key='0xff')]]:
            report = raw_report(); report['rows'] = replacement
            with self.subTest(rows=replacement), self.assertRaises(ValueError):
                prepare_snapshot(report, database(), locale=LOCALE, title_sha256=TITLE)
        report = raw_report(); report['rows'] = []; report['unresolved_keys'] = ['0xb']; report['ambiguous_keys'] = ['0xc']
        value = prepare_snapshot(report, database(), locale=LOCALE, title_sha256=TITLE)
        self.assertEqual(value['unresolved_keys'], ['0x0000000b'])
        self.assertEqual(value['ambiguous_keys'], ['0x0000000c'])
        report['ambiguous_keys'] = ['0xb']
        with self.assertRaises(ValueError): prepare_snapshot(report, database(), locale=LOCALE, title_sha256=TITLE)

    def test_name_source_needs_exact_label_title_locale_and_domain(self):
        labels = labels_from_snapshot(snapshot(), database(), locale=LOCALE, title_sha256=TITLE)
        source = labels[11]['source']
        self.assertTrue(verified_name_source(source, title_sha256=TITLE, locale=LOCALE, label_key=11))
        self.assertNotIn('archive', source)
        for field, replacement in [('key', 12), ('locale', 'fr-FR'), ('title_sha256', 'c' * 64),
                ('domain', 'weapon'), ('runtime_text_verified', False), ('producer_sha256', 'bad')]:
            bad = dict(source); bad[field] = replacement
            with self.subTest(field=field):
                self.assertFalse(verified_name_source(bad, title_sha256=TITLE, locale=LOCALE, label_key=11))

    def test_finalize_accepts_only_proven_runtime_text_without_loosening_application(self):
        labels = labels_from_snapshot(snapshot(), database(), locale=LOCALE, title_sha256=TITLE)
        leaves = [dict(key=0x100, category=7, state_keys=[0x101], body='female', ancestry_complete=True)]
        info = lambda _: dict(kind='clothing', label='Tops')
        result = garments.finalize(leaves, database(), labels, info, title_sha256=TITLE, locale=LOCALE)
        row = next(row for row in result['items'] if row['native_item_id'] == '0x00000001')
        self.assertEqual(row['label'], 'Invented top — Blue')
        self.assertEqual(row['disposition'], 'selectable')
        self.assertEqual(row['label_source']['key'], 11)
        # Another alias has no exact ItemDB label relationship and stays unresolved.
        other = next(row for row in result['items'] if row['native_item_id'] == '0x00000002')
        self.assertEqual(other['disposition'], 'unresolved'); self.assertIsNone(other['label'])
        legacy = garments.finalize(leaves, database(), labels, info)
        self.assertTrue(all(row['disposition'] == 'unresolved' for row in legacy['items']))
        bad_leaves = copy.deepcopy(leaves); bad_leaves[0]['body'] = 'unknown'
        bad = garments.finalize(bad_leaves, database(), labels, info, title_sha256=TITLE, locale=LOCALE)
        self.assertTrue(all(row['disposition'] == 'unresolved' for row in bad['items']))

    def test_budget_is_explicit_no_truncation_or_duplicate_items(self):
        with self.assertRaisesRegex(ValueError, 'no keys were truncated'):
            label_requirements(database([item(i, i + 10000, None) for i in range(1, MAX_LABEL_KEYS + 2)]))
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            label_requirements(database([item(), item()]))
        broken = database(); broken['items'][0]['primary_label_keys'] = ['0xff']
        with self.assertRaises(ValueError): label_requirements(broken)

    def test_collector_reuses_qualified_reader_for_exact_keys_only(self):
        calls = []
        def collect(reader, title, keys, anchors):
            calls.append(set(keys)); return capture(keys)
        with (mock.patch.object(probe, 'TITLE_SHA256', TITLE), mock.patch.object(probe, 'check_profiles', return_value=[]) as profiles,
                mock.patch.object(probe, 'collect_text', side_effect=collect)):
            result = probe.collect_wardrobe_display_names(object(), 0x10000, database(), LOCALE,
                anchors={91: 'Control A', 92: 'Control B'})
        self.assertEqual(calls, [{11, 12, 91, 92}]); self.assertEqual(profiles.call_count, 2)
        self.assertEqual(len(result['rows']), 2)
        self.assertEqual(result['schema'], 'ProjectMandy.PreparedGarmentNames')

    def test_collector_conflicts_and_misses_are_not_guessed(self):
        def collect(reader, title, keys, anchors):
            value = capture([11], conflicts=True); return value
        with (mock.patch.object(probe, 'TITLE_SHA256', TITLE), mock.patch.object(probe, 'check_profiles', return_value=[]),
                mock.patch.object(probe, 'collect_text', side_effect=collect)):
            result = probe.collect_wardrobe_display_names(object(), 0x10000, database(), LOCALE,
                anchors={91: 'Control A', 92: 'Control B'})
        self.assertEqual(result['rows'], [])
        self.assertEqual(result['ambiguous_keys'], ['0x0000000b'])
        self.assertEqual(result['unresolved_keys'], ['0x0000000c'])

    def test_collector_rejects_generation_changes_across_bounded_batches(self):
        db = database([item(i, i + 10000, None) for i in range(1, 258)])
        calls = []
        def collect(reader, title, keys, anchors):
            calls.append(keys); return capture(keys, bank=len(calls))
        with (mock.patch.object(probe, 'TITLE_SHA256', TITLE), mock.patch.object(probe, 'check_profiles', return_value=[]),
                mock.patch.object(probe, 'collect_text', side_effect=collect)):
            with self.assertRaisesRegex(ValueError, 'generation changed'):
                probe.collect_wardrobe_display_names(object(), 0x10000, db, LOCALE,
                    anchors={91: 'Control A', 92: 'Control B'})
        self.assertEqual(len(calls), 2); self.assertTrue(all(len(keys) <= 258 for keys in calls))


if __name__ == '__main__': unittest.main()
