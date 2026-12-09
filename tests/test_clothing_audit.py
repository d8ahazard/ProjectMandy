"""Synthetic audit transactions; no game files, native process or input calls."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import clothing_audit as audit

STATE = {'pid': 7, 'identity': {'image': 'invented.exe', 'created': 9}}


def catalog():
    return {'schema': 'ProjectMandy.PreparedWardrobe', 'version': 1, 'status': 'available',
            'title_sha256': audit.live.TITLE_SHA256, 'catalog_id': 'synthetic-generation',
            'total_items': 2, 'offset': 0, 'has_more': False,
            'categories': [{'id': '0x10', 'label': 'Invented shirts', 'kind': 'clothing'}],
            'items': [{'id': name, 'label': 'Invented ' + name, 'key': hex(key), 'state': '0x1',
                       'category': '0x10', 'body': 'female', 'application_mapped': True}
                      for name, key in [('original', 1), ('candidate', 2)]]}


def snapshot(key=1, protected=99, actor=1):
    return {'actor': {'ped': actor, 'model': 'invented-model'},
            'parts': [{'key': hex(key), 'selected_state': '0x1', 'category': '0x10'},
                      {'key': hex(protected), 'selected_state': '0x1', 'category': '0x90'}]}


def idle():
    return {'wardrobe_gameplay': {'pending': False, 'resources_held': False, 'provider_pending': False},
            'wardrobe_flow': {'active': False, 'recovery_pending': False}}


class FakeTransport:
    def __init__(self, report):
        self.report, self.actual, self.requests = report, snapshot(), []
        self.failed_restore = self.changed_protected = self.timeout_apply = False
        self.actor_handoff = self.held_after_apply = False
        self.fail_apply = False

    def save(self):
        pass

    def begin(self, action, value='', number=None, context=None):
        if self.report['pending']:
            raise audit.Pending('already pending')
        self.requests.append((action, value))
        self.report['pending'] = {'context': context, 'request': {'action': action, 'value': value}}

    def resolve(self, seconds):
        pending = self.report['pending']
        context = pending['context']
        if context['kind'] == 'status':
            status = idle()
            if self.held_after_apply and self.actual != snapshot():
                status['wardrobe_gameplay']['resources_held'] = True
            return {'id': 'status', 'ok': True, 'result': status}
        if context['kind'] == 'apply' and self.timeout_apply:
            raise audit.Pending('synthetic uncertain operation')
        restore = context['kind'] == 'restore'
        okay = not (self.failed_restore if restore else self.fail_apply)
        if okay:
            self.actual = snapshot(1 if restore else 2, 100 if self.changed_protected else 99)
            if self.actor_handoff:
                self.actual['actor']['ped'] = 2
        return {'id': 'ui-' + context['kind'], 'job_id': 'original-' + context['kind'],
                'ok': okay, 'audit_wardrobe_result': {'completed': True, 'source_resources_held': False}}


class ClothingAuditTests(unittest.TestCase):
    def setup_auditor(self):
        report = audit.new_report(STATE, catalog(), 'invented-sha')
        transport = FakeTransport(report)
        return audit.Auditor(transport, lambda: copy.deepcopy(transport.actual)), transport

    def test_dry_plan_retains_every_definition_and_never_claims_fit(self):
        report = audit.new_report(STATE, catalog(), 'sha')
        self.assertEqual(len(report['rows']), 2)
        self.assertTrue(all(row['physical_fit_verified'] is False for row in report['rows']))
        self.assertTrue(all(row['action'] == 'wardrobe.wear.' + row['id'] for row in report['rows']))

    def test_complete_apply_cleanup_and_exact_restoration(self):
        runner, transport = self.setup_auditor()
        result = runner.run(1, ['candidate'])
        row = runner.report['rows'][1]
        self.assertEqual(result['attempted_this_run'], 1)
        self.assertEqual(row['outcome'], 'selected-state-confirmed')
        self.assertTrue(row['restored'])
        self.assertEqual(transport.actual, snapshot())
        self.assertEqual([value for action, value in transport.requests if action == 'activate'],
                         ['wardrobe.wear.candidate', 'wardrobe.wear.original'])

    def test_timeout_resume_only_resolves_original_no_repeat_apply(self):
        runner, transport = self.setup_auditor()
        transport.timeout_apply = True
        with self.assertRaises(audit.Pending):
            runner.run(1, ['candidate'])
        self.assertEqual(runner.report['pending']['context']['kind'], 'apply')
        with self.assertRaises(audit.Pending):
            runner.run(1, ['candidate'])
        self.assertEqual(sum(action == 'activate' for action, _ in transport.requests), 1)
        transport.timeout_apply = False
        runner.run(1, ['candidate'])
        self.assertEqual(sum(value == 'wardrobe.wear.candidate' for _, value in transport.requests), 1)
        self.assertTrue(runner.report['rows'][1]['restored'])

    def test_journaled_boundary_without_request_is_never_resent(self):
        runner, transport = self.setup_auditor()
        runner.report['rows'][1]['phase'] = 'apply_wait'
        with self.assertRaises(audit.Pending):
            runner.run(1, ['candidate'])
        self.assertFalse(any(action == 'activate' for action, _ in transport.requests))

    def test_hair_or_unknown_change_stops_before_restore_or_next_item(self):
        runner, transport = self.setup_auditor()
        transport.changed_protected = True
        with self.assertRaisesRegex(audit.Refused, 'Unrelated clothing'):
            runner.run(2, ['candidate'])
        self.assertEqual(sum(action == 'activate' for action, _ in transport.requests), 1)

    def test_restore_failure_stops_and_remains_reconcilable(self):
        runner, transport = self.setup_auditor()
        transport.failed_restore = True
        with self.assertRaisesRegex(audit.Refused, 'not restored exactly'):
            runner.run(2, ['candidate'])
        self.assertEqual(runner.report['rows'][1]['phase'], 'verify_restore')
        before = len(transport.requests)
        with self.assertRaises(audit.Refused):
            runner.run(2, ['candidate'])
        self.assertFalse(any(action == 'activate' for action, _ in transport.requests[before:]))

    def test_actor_handoff_never_restores_old_clothes_on_new_actor(self):
        runner, transport = self.setup_auditor()
        runner.report['baseline'] = snapshot()
        transport.actual = snapshot(actor=2)
        with self.assertRaisesRegex(audit.Refused, 'Actor/model changed'):
            runner.run(1, ['candidate'])
        self.assertFalse(any(action == 'activate' for action, _ in transport.requests))

    def test_actor_handoff_after_apply_stops_before_restoration(self):
        runner, transport = self.setup_auditor()
        transport.actor_handoff = True
        with self.assertRaisesRegex(audit.Refused, 'Actor/model changed'):
            runner.run(1, ['candidate'])
        self.assertEqual(sum(action == 'activate' for action, _ in transport.requests), 1)

    def test_resource_lease_after_completed_reply_blocks_readback_and_restore(self):
        runner, transport = self.setup_auditor()
        transport.held_after_apply = True
        with self.assertRaisesRegex(audit.Pending, 'Cleanup not yet complete'):
            runner.run(1, ['candidate'])
        self.assertEqual(runner.report['rows'][1]['phase'], 'verify_apply')
        self.assertEqual(sum(action == 'activate' for action, _ in transport.requests), 1)

    def test_unknown_category_is_protected_instead_of_silently_omitted(self):
        before, after = snapshot(), snapshot(2)
        before['parts'][1]['category'] = after['parts'][1]['category'] = '0x0'
        self.assertTrue(audit.apply_observation(before, after, {'category': '0x00000010', 'key': '0x00000002', 'state': '0x00000001'}))
        after['parts'][1]['key'] = '0x64'
        with self.assertRaises(audit.Refused):
            audit.apply_observation(before, after, {'category': '0x00000010', 'key': '0x00000002', 'state': '0x00000001'})

    def test_typo_in_item_id_is_refused_before_any_request(self):
        runner, transport = self.setup_auditor()
        with self.assertRaisesRegex(audit.Refused, 'absent'):
            runner.run(1, ['not-a-real-id'])
        self.assertEqual(transport.requests, [])

    def test_layered_or_empty_original_category_explicitly_blocked(self):
        for parts in ([], [snapshot()['parts'][0], {'key': '0x3', 'state': '0x1', 'category': '0x10'}]):
            runner, transport = self.setup_auditor()
            transport.actual['parts'] = parts
            runner.run(1, ['candidate'])
            self.assertEqual(runner.report['rows'][1]['outcome'], 'blocked-no-exact-single-item-restoration')
            self.assertFalse(any(action == 'activate' for action, _ in transport.requests))

    def test_unmapped_original_item_is_not_guessed_from_key(self):
        runner, transport = self.setup_auditor()
        runner.report['rows'][0]['outcome'] = 'blocked-unresolved-prepared-mapping'
        runner.run(1, ['candidate'])
        self.assertEqual(runner.report['rows'][1]['outcome'], 'blocked-no-exact-single-item-restoration')

    def test_readiness_and_ownership_are_required_after_completion(self):
        for group, flag in [('wardrobe_gameplay', 'pending'), ('wardrobe_flow', 'recovery_pending'),
                            ('appearance_persistence', 'provider_resources_held'), ('body_detail', 'child_lease_held')]:
            status = idle()
            status.setdefault(group, {})[flag] = True
            with self.subTest(group=group), self.assertRaises(audit.Pending):
                audit.require_idle(status)
        with self.assertRaises(audit.Refused):
            audit.require_idle({})

    def test_duplicate_or_incomplete_prepared_catalog_refused(self):
        value = catalog()
        value['items'][1]['id'] = 'original'
        with self.assertRaises(audit.Refused):
            audit.new_report(STATE, value, 'sha')

    def registered_reply(self):
        value = catalog()
        return {'source': 'full_compatible_catalog', 'body': 'current', 'status': 'partial',
                'catalog_id': 'invented-current-generation', 'categories': value['categories'],
                'items': [dict(row, runtime_mapping_pid=7, runtime_mapping_creation='9',
                               ancestry_complete=True, identity_protected=False,
                               compatible=False, item_name_verified=True)
                          for row in value['items']],
                'pagination': {'offset': 0, 'has_more': False, 'total_items': 2}}

    def test_current_registered_reply_is_candidate_not_fit_or_ownership_authority(self):
        report = audit.registered_reply_report(STATE, self.registered_reply(), 'invented-sha')
        self.assertFalse(report['game_catalog_complete'])
        self.assertTrue(all(row['phase'] == 'ready' for row in report['rows']))
        self.assertTrue(all(row['physical_fit_verified'] is False for row in report['rows']))
        self.assertIn('not trainer-ready', report['input_scope'])

    def test_historical_registered_rows_are_not_current_mutation_authority(self):
        value = self.registered_reply()
        value['items'][1]['runtime_mapping_creation'] = '8'
        with self.assertRaisesRegex(audit.Refused, 'historical'):
            audit.registered_reply_report(STATE, value, 'invented-sha')

    def test_unresolved_registered_name_is_exact_fallback_not_guessed(self):
        value = self.registered_reply()
        value['items'][1]['item_name_verified'] = False
        report = audit.registered_reply_report(STATE, value, 'invented-sha')
        self.assertEqual(report['rows'][1]['label'], 'Unidentified 0x00000002/0x00000001')
        self.assertFalse(report['rows'][1]['name_verified'])

    def test_registered_protected_items_accounted_out_of_scope(self):
        value = self.registered_reply()
        value['items'][1]['identity_protected'] = True
        report = audit.registered_reply_report(STATE, value, 'invented-sha')
        self.assertEqual(len(report['rows']), 1)
        self.assertEqual(len(report['out_of_scope']), 1)

    def test_partial_registered_page_cannot_masquerade_as_complete_supplied_snapshot(self):
        value = self.registered_reply()
        value['pagination']['has_more'] = True
        with self.assertRaises(audit.Refused):
            audit.registered_reply_report(STATE, value, 'invented-sha')

    def test_existing_registered_export_adapter_reads_metadata_without_builders_or_processes(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
        from projectmandy_wardrobe import service
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            category = service.hx(service.codec.signed_joaat(b'shirts'))
            header = {'schema': 1, 'status': 'runtime_wardrobe_catalogue', 'read_only': True,
                      'pid': 7, 'identity': STATE['identity'], 'registry_owner': 0,
                      'registered_registry_complete': True, 'title_sha256': audit.live.TITLE_SHA256}
            shard = folder / 'invented-shard.json'
            shard.write_text(json.dumps(dict(header, rows=[{'key': '0x1', 'category': category,
                'state_keys': ['0x2'], 'pedtype_values': ['0x6d155a1b'], 'ancestry_complete': True}])))
            manifest = folder / 'invented-manifest.json'
            manifest.write_text(json.dumps(dict(header, leaves=1, variants=1, catalog_inputs=[str(shard)])))
            context = folder / 'invented-context.json'
            context.write_text('{}')
            with (patch.object(service, 'query', side_effect=AssertionError('No builders')),
                  patch.object(service, 'recovered_item_names', side_effect=AssertionError('No dependency processes'))):
                report = audit.registered_source(STATE, context, manifest)
            self.assertEqual(report['rows'][0]['action'], 'wardrobe.wear.kit:0x00000001:0x00000002')
            self.assertFalse(report['rows'][0]['name_verified'])
            self.assertEqual(report['registered_definition_count'], 1)
        value = catalog()
        value['has_more'] = True
        with self.assertRaises(audit.Refused):
            audit.new_report(STATE, value, 'sha')

    def test_transport_correlates_original_wardrobe_job_and_ignores_other_final(self):
        clock = [0.]
        with tempfile.TemporaryDirectory() as directory, patch.object(audit.weapon_audit, 'identity', return_value=STATE['identity']):
            home = Path(directory)
            report = {'pending': None}
            transport = audit.AuditTransport(STATE, home, report, home / 'journal.json',
                                             clock=lambda: clock[0], sleep=lambda t: clock.__setitem__(0, clock[0] + t))
            transport.begin('activate', 'wardrobe.wear.candidate', context={'kind': 'apply'})
            request = report['pending']['request']
            (home / 'ui_reply.json').write_text(json.dumps({'id': request['id'], 'ok': True, 'pending': True,
                'result': {'wardrobe_gameplay': {'pending': True, 'id': 'exact-job'}}}))
            (home / 'wardrobe_gameplay_reply.json').write_text(json.dumps({'id': 'other-job', 'completed': True, 'ok': True}))
            with self.assertRaises(audit.Pending):
                transport.resolve(.2)
            with self.assertRaises(audit.Pending):
                transport.begin('activate', 'wardrobe.wear.candidate')
            (home / 'wardrobe_gameplay_reply.json').write_text(json.dumps({'id': 'exact-job', 'completed': True, 'ok': True,
                                                                          'source_resources_held': False}))
            self.assertEqual(transport.resolve(.2)['job_id'], 'exact-job')
            self.assertEqual(json.loads((home / 'ui_request.json').read_text())['id'], request['id'])

    def test_accepted_mutation_without_original_job_stays_pending(self):
        clock = [0.]
        with tempfile.TemporaryDirectory() as directory, patch.object(audit.weapon_audit, 'identity', return_value=STATE['identity']):
            home = Path(directory)
            report = {'pending': None}
            transport = audit.AuditTransport(STATE, home, report, home / 'journal.json',
                                             clock=lambda: clock[0], sleep=lambda t: clock.__setitem__(0, clock[0] + t))
            transport.begin('activate', 'wardrobe.wear.candidate')
            (home / 'ui_reply.json').write_text(json.dumps({'id': report['pending']['request']['id'], 'ok': True, 'pending': False}))
            with self.assertRaises(audit.Pending):
                transport.resolve(.2)
            self.assertIsNotNone(report['pending'])


if __name__ == '__main__':
    unittest.main()
