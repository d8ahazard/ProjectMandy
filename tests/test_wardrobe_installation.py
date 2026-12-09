"""Invented installation records; no recovered assets, tables or game fixtures."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe import service, index


class InstallationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name); self.path = self.root / 'installation.json'
        self.report = dict(schema='ProjectMandy.InstallationCatalog', version=1, generation='synthetic-generation',
                           title_sha256='synthetic-title', locale='en-US', coverage_complete=True,
                           domains={name: dict(discovered=0, resolved=0, unresolved=0, non_player=0)
                                    for name in ('wardrobe', 'weapons', 'vehicles')}, items=[])
        for ident, state, variant in [('coat.blue', 11, 'Blue'), ('coat.red', 12, 'Red')]:
            self.report['items'].append(dict(id=ident, domain='wardrobe', disposition='selectable',
                label='Invented Coat', internal_name='invented_coat', category='Tops',
                native_key='0x101', state=state, slot='0x201', body='female',
                label_source=dict(kind='localized', key='synthetic.label', archive='invented.rpf', entry='0/1'),
                family_id='synthetic.coat', variant_id=variant.lower(), variant_label=variant,
                proof=dict(definition_link=True, category_link=True, state_link=True, body_link=True,
                           family_link=True, variant_link=True)))
        self.report['domains']['wardrobe'].update(discovered=2, resolved=2)
        self.context = dict(installation_catalog=str(self.path), catalog_inputs=[],
                            game_identity=dict(title_sha256='synthetic-title'))
        self.write()

    def write(self): self.path.write_text(json.dumps(self.report))

    def query(self, **extra):
        return service.dispatch(dict(self.context, id='synthetic', op='catalog',
                                     source='full_compatible_catalog', body='current', **extra))

    def test_exact_names_pairs_families_without_runtime_authority(self):
        reply = self.query(); self.assertTrue(reply['ok']); result = reply['result']
        self.assertTrue(result['catalog_complete']); self.assertEqual(len(result['items']), 2)
        for item in result['items']:
            self.assertEqual(item['label'], 'Invented Coat'); self.assertEqual(item['category'], '0x00000201')
            self.assertTrue(item['application_mapped']); self.assertTrue(item['family_verified'])
            self.assertTrue(item['variant_verified']); self.assertFalse(item['compatible'])
            self.assertFalse(item['ownership_known'])
            self.assertNotIn('runtime_mapping_pid', item)
        self.assertEqual({row['variant_label'] for row in result['items']}, {'Red', 'Blue'})

    def test_missing_state_relationship_fails_not_guessing_same_key(self):
        self.report['items'][0]['proof']['state_link'] = False; self.write()
        self.assertFalse(self.query()['ok'])

    def test_unresolved_definition_blocks_even_if_other_items_are_readable(self):
        self.report['items'].append(dict(id='broken', domain='vehicles', disposition='unresolved'))
        self.report['domains']['vehicles'].update(discovered=1, unresolved=1); self.write()
        reply = self.query(); self.assertFalse(reply['ok']); self.assertIn('unresolved', str(reply['error']))

    def test_false_counts_or_coverage_fail(self):
        self.report['domains']['wardrobe']['discovered'] = 1; self.write(); self.assertFalse(self.query()['ok'])
        self.report['domains']['wardrobe']['discovered'] = 2; self.report['coverage_complete'] = False
        self.write(); self.assertFalse(self.query()['ok'])

    def test_normal_prepared_browse_has_no_fit_authority_and_keeps_partial_scope(self):
        self.context['catalog_mode']='prepared'
        self.report.update(catalog_mode='prepared',status='prepared',prepared_metadata_only=True,coverage_complete=False,trainer_ready=False)
        for row in self.report['items']:row['application_mapped']=True
        self.report['items'].append(dict(id='unresolved',domain='vehicles',disposition='unresolved',blockers=['Missing model name']))
        self.report['domains']['vehicles'].update(discovered=1,unresolved=1);self.write()
        result=self.query();self.assertTrue(result['ok']);self.assertEqual(len(result['result']['items']),2)
        self.assertFalse(result['result']['catalog_complete']);self.assertFalse(result['result']['trainer_ready'])
        self.assertTrue(all(not row['compatible'] for row in result['result']['items']))
        self.context['catalog_mode']='installation';self.assertFalse(self.query()['ok'])

    def test_no_cross_build_index(self):
        self.report['title_sha256'] = 'another-title'; self.write(); self.assertFalse(self.query()['ok'])

    def test_no_invented_internal_name_fallback(self):
        row = self.report['items'][0]; row['label_source']['kind'] = 'internal_name'
        self.write(); self.assertFalse(self.query()['ok'])
        row['label'] = row['internal_name']; self.write(); self.assertTrue(self.query()['ok'])

    def test_index_works_without_legacy_reports_and_reuses_generation(self):
        context, first = index.prepare(self.context, self.root / 'indexes')
        self.assertEqual(first['item_count'], 2); self.assertFalse(first['reused'])
        again, second = index.prepare(self.context, self.root / 'indexes'); self.assertTrue(second['reused'])
        result = service.query(dict(context, source='full_compatible_catalog', body='current', limit=1))
        self.assertEqual(result['total'], 2); self.assertEqual(len(result['items']), 1)
        self.assertFalse(result['items'][0]['compatible'])
        self.report['items'][0]['variant_label'] = 'Navy'; self.write()
        _, changed = index.prepare(context, self.root / 'indexes')
        self.assertNotEqual(first['fingerprint'], changed['fingerprint']); self.assertFalse(changed['reused'])

    def test_unproven_family_or_variant_never_becomes_ui_group(self):
        self.report['items'][0]['proof']['family_link'] = False; self.write()
        row = self.query()['result']['items'][0]
        self.assertNotIn('family_id', row); self.assertNotIn('variant_id', row)

    def test_styles_require_actual_names_and_relationships(self):
        row = self.report['items'][0]; row['proof']['style_link'] = True; row['style_id'] = 'collection.garden'
        self.write(); self.assertFalse(self.query()['ok'])
        row['style_label'] = 'Invented Garden Collection'; self.write()
        result = self.query(); self.assertTrue(result['ok']); item = result['result']['items'][0]
        self.assertEqual(item['style_label'], row['style_label']); self.assertTrue(item['style_verified'])
        other = self.report['items'][1]; other['proof']['style_link'] = True; other['style_id'] = row['style_id']; other['style_label'] = 'Conflicting collection'
        self.write(); self.assertFalse(self.query()['ok'])


if __name__ == '__main__': unittest.main()
