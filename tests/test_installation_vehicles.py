"""Synthetic installation relationships; no recovered game fixtures."""
from pathlib import Path
import sys
import unittest
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog import vehicles

KEY = 0xabc1230000000123
SOURCE = dict(archive='invented.rpf', entry='7')


def definition(name='invented_sedan', label=123, category=6):
    return {'_struct': vehicles.DEFINITION, vehicles.MODEL_NAME: name,
            vehicles.GAME_NAME: label, vehicles.VEHICLE_CLASS: category}


def binding(key=KEY, name='invented_sedan', label=123, category=6):
    return dict(model_key=key, model_name=name, model_type=5,
                game_name_key=label, class_value=category, class_enum=vehicles.CLASS_ENUM,
                source=dict(path='synthetic-preparation.json', record='1'))


def classes():
    return {6: dict(enum=vehicles.CLASS_ENUM, text='Synthetic road vehicles', source=SOURCE)}


class VehicleTests(unittest.TestCase):
    def browser_reports(self):
        from projectmandy_catalog.model_names import model_key
        key=model_key('invented_sedan')
        registry=dict(schema='ProjectMandy.RegisteredVehicles',version=1,title_sha256='a'*64,
            registered_complete=True,read_only=True,no_native_calls=True,
            items=[dict(model_key=f'0x{key:016x}',model_type=5)])
        names=dict(rows=[dict(key=f'0x{key:016x}',internal_name='invented_sedan',sources=[SOURCE])],unresolved=[])
        return key,registry,names

    def test_browser_requires_identity_but_not_unused_class_relationship(self):
        key,registry,names=self.browser_reports()
        rows=vehicles.browser_candidates(registry,names,title_sha256='a'*64)
        self.assertEqual(len(rows),1);self.assertEqual(rows[0]['key'],f'0x{key:016X}')
        self.assertEqual(rows[0]['category'],'Unclassified vehicles')
        self.assertFalse(rows[0]['category_verified']);self.assertTrue(rows[0]['requires_runtime_qualification'])
        self.assertNotIn('application_mapped',rows[0]);self.assertNotIn('vehicle_class',rows[0])

    def test_browser_drops_unnamed_unregistered_and_explicitly_unresolved(self):
        from projectmandy_catalog.model_names import model_key
        key,registry,names=self.browser_reports()
        registry['items'].append(dict(model_key=f'0x{model_key("invented_unnamed"):016x}',model_type=5))
        names['rows'].append(dict(key=f'0x{model_key("invented_unregistered"):016x}',internal_name='invented_unregistered',sources=[SOURCE]))
        self.assertEqual(len(vehicles.browser_candidates(registry,names,title_sha256='a'*64)),1)
        names['unresolved']=[dict(key=f'0x{key:016x}',reason='Conflicting installed names')]
        self.assertEqual(vehicles.browser_candidates(registry,names,title_sha256='a'*64),[])

    def test_browser_never_accepts_nonvehicle_or_wrong_name_hash(self):
        _,registry,names=self.browser_reports()
        registry['items'][0]['model_type']=6
        with self.assertRaises(ValueError):vehicles.browser_candidates(registry,names,title_sha256='a'*64)
        registry['items'][0]['model_type']=5;names['rows'][0]['internal_name']='invented_other'
        with self.assertRaisesRegex(ValueError,'full64 identity'):vehicles.browser_candidates(registry,names,title_sha256='a'*64)

    def test_browser_ambiguous_exact_names_are_not_selected(self):
        key,registry,names=self.browser_reports()
        names['rows'].append(dict(key=f'0x{key:016x}',internal_name='invented_collision',sources=[SOURCE]))
        with mock.patch('projectmandy_catalog.model_names.model_key',return_value=key):
            self.assertEqual(vehicles.browser_candidates(registry,names,title_sha256='a'*64),[])

    def test_browser_rejects_stale_title_and_duplicate_registry(self):
        _,registry,names=self.browser_reports()
        with self.assertRaises(ValueError):vehicles.browser_candidates(registry,names,title_sha256='b'*64)
        registry['items'].append(dict(registry['items'][0]))
        with self.assertRaises(ValueError):vehicles.browser_candidates(registry,names,title_sha256='a'*64)

    def test_bundle_fills_missing_local_names_only_for_registered_models(self):
        from projectmandy_catalog.model_names import model_key
        key,registry,names=self.browser_reports();names=dict(rows=[],unresolved=[dict(key=f'0x{key:016x}',reason='No exact installed model reference')])
        bundle=[dict(key=f'0x{key:016x}',name='invented_sedan'),dict(key=f'0x{model_key("invented_unregistered"):016x}',name='invented_unregistered')]
        with mock.patch('projectmandy_catalog.bundled.load',return_value=bundle):
            rows=vehicles.browser_candidates(registry,names,title_sha256='a'*64)
        self.assertEqual(len(rows),1);self.assertEqual(rows[0]['key'],f'0x{key:016X}')
        self.assertEqual(rows[0]['name_origin'],'bundled');self.assertTrue(rows[0]['requires_runtime_qualification'])

    def test_bundle_never_overrides_verified_local_name_or_local_conflict(self):
        key,registry,names=self.browser_reports()
        with mock.patch('projectmandy_catalog.bundled.load',return_value=[dict(key=f'0x{key:016x}',name='wrong_bundled_name')]):
            self.assertEqual(vehicles.browser_candidates(registry,names,title_sha256='a'*64)[0]['name_origin'],'installation')
            names=dict(rows=[],unresolved=[dict(key=f'0x{key:016x}',reason='Conflicting exact installed names')])
            self.assertEqual(vehicles.browser_candidates(registry,names,title_sha256='a'*64),[])

    def test_reviewed_vehicle_table_projects_all_named_models_into_broad_groups(self):
        from projectmandy_catalog.bundled import load
        title='e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'
        table=load('vehicles',title_sha256=title)
        registry=dict(schema='ProjectMandy.RegisteredVehicles',version=1,title_sha256=title,
                      registered_complete=True,read_only=True,no_native_calls=True,
                      items=[dict(model_key=row['key'],model_type=5)for row in table])
        rows=vehicles.browser_candidates(registry,None,title_sha256=title)
        self.assertEqual(len(rows),319)
        expected={'Cars & ground vehicles':226,'Boats':32,'Motorcycles':20,'Planes':11,
                  'Helicopters':11,'Trains':9,'Bicycles':7,'Special ground vehicles':3}
        from collections import Counter
        self.assertEqual(dict(Counter(row['category']for row in rows)),expected)
        self.assertTrue(all(row['category_verified']and row['requires_runtime_qualification']for row in rows))
        self.assertTrue(all(row['category_scope']=='model-kind'for row in rows))

    def test_measured_grouping_applies_to_local_name_without_weakening_spawn_guard(self):
        key,registry,names=self.browser_reports()
        bundle=[dict(key=f'0x{key:016x}',name='invented_sedan',category='Synthetic ground vehicles',
                     model_kind=0,category_basis='Synthetic measured model-kind predicate')]
        with mock.patch('projectmandy_catalog.bundled.load',return_value=bundle):
            row=vehicles.browser_candidates(registry,names,title_sha256='a'*64)[0]
        self.assertEqual(row['name_origin'],'installation')
        self.assertEqual(row['category'],'Synthetic ground vehicles')
        self.assertEqual(row['category_scope'],'model-kind')
        self.assertTrue(row['requires_runtime_qualification'])
        self.assertTrue(row['category_verified'])
        registry['items']=[]
        with mock.patch('projectmandy_catalog.bundled.load',return_value=bundle):
            self.assertEqual(vehicles.browser_candidates(registry,names,title_sha256='a'*64),[])

    def test_grouping_requires_exact_name_and_typed_kind(self):
        key,registry,names=self.browser_reports()
        for kind in (True,None,'0',-1):
            bundle=[dict(key=f'0x{key:016x}',name='invented_sedan',category='Ground',
                         model_kind=kind,category_basis='Synthetic predicate')]
            with mock.patch('projectmandy_catalog.bundled.load',return_value=bundle):
                with self.assertRaises(ValueError):vehicles.browser_candidates(registry,names,title_sha256='a'*64)
        bundle=[dict(key=f'0x{key:016x}',name='wrong_name',category='Boat',model_kind=9,category_basis='Synthetic')]
        with mock.patch('projectmandy_catalog.bundled.load',return_value=bundle):
            row=vehicles.browser_candidates(registry,names,title_sha256='a'*64)[0]
        self.assertFalse(row['category_verified'])
        self.assertEqual(row['category'],'Unclassified vehicles')

    def test_bundle_rechecks_full64_name_hash_before_becoming_candidate(self):
        key,registry,_=self.browser_reports()
        with mock.patch('projectmandy_catalog.bundled.load',return_value=[dict(key=f'0x{key:016x}',name='wrong_bundled_name')]):
            with self.assertRaisesRegex(ValueError,'Bundled vehicle name'):
                vehicles.browser_candidates(registry,None,title_sha256='a'*64)

    def test_new_pso_block_identity_uses_its_declared_low32_schema(self):
        record={'_struct':vehicles.MODEL_REFERENCE,vehicles.MODEL_NAME:f'{KEY:016x}'}
        rows=vehicles.collect(dict(objects={'12345678'+vehicles.MODEL_REFERENCE:[record]}),SOURCE)
        self.assertEqual(len(rows),1)
        self.assertEqual(int(rows[0]['model_key'],16),KEY)
        self.assertEqual(vehicles.collect(dict(objects={'unproved-'+vehicles.MODEL_REFERENCE:[record]}),SOURCE),[])

    def test_collects_only_reviewed_structures_and_object_blocks_once(self):
        leaf = definition()
        document = dict(root=dict(rows=[leaf]), objects={vehicles.DEFINITION: [leaf], 'other': [leaf,
            {'_struct': 'd0bedcfa', '4249e6ce': 6}, {'_struct': '37adf737', 'fb5833a9': 'not_a_vehicle'}]})
        rows = vehicles.collect(document, SOURCE)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]['kind'], 'definition')

    def test_null_reference_is_accounted_without_becoming_a_player_item(self):
        rows = vehicles.collect(dict(objects={vehicles.MODEL_REFERENCE: [
            {'_struct': vehicles.MODEL_REFERENCE, vehicles.MODEL_NAME: '0000000000000000'}]}), SOURCE)
        result = vehicles.resolve(rows, {})
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['disposition'], 'non_player')
        self.assertFalse(result[0]['application_mapped'])

    def test_full_mapping_needs_localized_name_exact_model_and_class(self):
        rows = vehicles.collect(dict(root=definition()), SOURCE)
        result = vehicles.resolve(rows, {123: dict(text='Invented Sedan', source=SOURCE)},
                                  model_bindings=[binding()], class_names=classes())
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['disposition'], 'selectable')
        self.assertEqual(result[0]['model_key'], KEY)
        self.assertEqual(result[0]['label'], 'Invented Sedan')
        self.assertTrue(result[0]['application_mapped'])

    def test_no_zero_extension_or_class_order_guess(self):
        rows = vehicles.collect(dict(root=definition()), SOURCE)
        result = vehicles.resolve(rows, {123: dict(text='Named', source=SOURCE)})[0]
        self.assertEqual(result['disposition'], 'unresolved')
        self.assertNotIn('model_key', result)
        self.assertNotIn('category', result)
        self.assertFalse(result['application_mapped'])

    def test_registry_census_accounts_for_unmatched_full_keys(self):
        report = dict(status='registered_vehicle_census', registered_complete=True,
                      rows=[dict(key=f'0x{KEY:016x}', model_type=5), dict(key=f'0x{KEY+1:016x}', model_type=5)])
        result = vehicles.resolve([], {}, model_registry=report)
        self.assertEqual({row['model_key'] for row in result}, {KEY, KEY+1})
        self.assertTrue(all(row['disposition'] == 'unresolved' for row in result))
        self.assertTrue(all(row['proof']['model_link'] for row in result))
        self.assertTrue(all(not row['proof']['definition_link'] for row in result))

    def test_reference_and_registry_join_without_inventing_definition(self):
        records = vehicles.collect(dict(objects={vehicles.MODEL_REFERENCE: [
            {'_struct': vehicles.MODEL_REFERENCE, vehicles.MODEL_NAME: f'{KEY:016x}'}]}), SOURCE)
        report = dict(status='registered_vehicle_census', registered_complete=True,
                      rows=[dict(key=f'0x{KEY:016x}', model_type=5)])
        result = vehicles.resolve(records, {}, model_registry=report)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['model_key'], KEY)
        self.assertEqual(result[0]['disposition'], 'unresolved')
        self.assertNotIn('label', result[0])

    def test_conflicting_definitions_or_category_provenance_block(self):
        records = vehicles.collect(dict(root=[definition(), definition(label=999)]), SOURCE)
        result = vehicles.resolve(records, {}, model_bindings=[binding()], class_names=classes())[0]
        self.assertEqual(result['disposition'], 'unresolved')
        self.assertFalse(result['proof']['definition_link'])
        records = vehicles.collect(dict(root=definition()), SOURCE)
        result = vehicles.resolve(records, {123: dict(text='Named', source=SOURCE)}, model_bindings=[binding()],
                                  class_names={6: dict(enum='wrong', text='Guessed', source=SOURCE)})[0]
        self.assertEqual(result['disposition'], 'unresolved')
        self.assertNotIn('category', result)

    def test_absent_primary_label_is_different_from_missing_bank(self):
        records = vehicles.collect(dict(root=definition(label=0)), SOURCE)
        result = vehicles.resolve(records, {}, model_bindings=[binding(label=0)], class_names=classes())[0]
        self.assertEqual(result['disposition'], 'selectable')
        self.assertEqual(result['label'], 'invented sedan')
        records = vehicles.collect(dict(root=definition()), SOURCE)
        result = vehicles.resolve(records, {}, model_bindings=[binding()], class_names=classes())[0]
        self.assertEqual(result['disposition'], 'unresolved')
        self.assertNotIn('label', result)

    def test_proven_nonvehicle_is_explicitly_accounted(self):
        wrong = binding(); wrong['model_type'] = 2
        result = vehicles.resolve([], {}, model_bindings=[wrong])[0]
        self.assertEqual(result['disposition'], 'non_player')
        self.assertFalse(result['application_mapped'])

    def test_sources_never_persist_process_authority(self):
        row = binding(); row['source'].update(address='0xdead', pid=10, process={'token': 99})
        result = vehicles.resolve([], {}, model_bindings=[row], class_names=classes())[0]
        self.assertTrue(all(not set(source) & {'address', 'pid', 'process'} for source in result['sources']))

    def test_incomplete_registry_and_invalid_identity_fail_bounded(self):
        with self.assertRaises(ValueError): vehicles.resolve([], {}, model_registry=dict(status='registered_vehicle_census', registered_complete=False, rows=[]))
        wrong = binding(); wrong['model_key'] = True
        with self.assertRaises(ValueError): vehicles.resolve([], {}, model_bindings=[wrong])

    def test_definition_joins_its_registered_name_hash_and_merges_duplicates(self):
        from projectmandy_catalog.model_names import model_key
        key = model_key('invented_sedan')
        census = lambda keys: dict(status='registered_vehicle_census', registered_complete=True,
                                   rows=[dict(key=f'0x{k:016x}', model_type=5) for k in keys])
        records = vehicles.collect(dict(objects={vehicles.DEFINITION: [definition(), definition()]}), SOURCE)
        result = vehicles.resolve(records, {123: dict(text='Invented Sedan', source=SOURCE)},
                                  model_registry=census([key]), class_names=classes())
        self.assertEqual(len(result), 1)
        self.assertEqual((result[0]['model_key'], result[0]['disposition'], result[0]['category']),
                         (key, 'selectable', 'Synthetic road vehicles'))
        unregistered = vehicles.resolve(records, {}, model_registry=census([KEY]), class_names=classes())
        self.assertTrue(all(row.get('model_key') != key for row in unregistered))

    def test_class_labels_come_only_from_installed_class_text(self):
        from projectmandy_catalog.weapons import joaat
        labels = {joaat('veh_class_6'): dict(text='Sports', source=SOURCE), joaat('veh_class_pickup'): dict(text='Pickup', source=SOURCE)}
        self.assertEqual({value: row['text'] for value, row in vehicles.class_labels(labels).items()}, {6: 'Sports'})
        self.assertEqual(vehicles.class_labels({}), {})


if __name__ == '__main__': unittest.main()
