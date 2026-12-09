"""Synthetic installation relationships; no recovered game fixtures."""
from pathlib import Path
import importlib.util
import unittest

spec = importlib.util.spec_from_file_location('installation_vehicles', Path(__file__).resolve().parents[1] / 'python/projectmandy_catalog/vehicles.py')
vehicles = importlib.util.module_from_spec(spec)
spec.loader.exec_module(vehicles)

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


if __name__ == '__main__': unittest.main()
