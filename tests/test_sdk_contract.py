"""Original synthetic contract regressions. No game data or live process."""
from pathlib import Path
import copy
import json
import sys
import threading
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_sdk import (API_VERSION, SDK_VERSION, REGISTRY, Client, EntityRef,
                             SDKError, capability_spec, export_registry,
                             normalize_receipt, run_recipe, validate_arguments,
                             validate_recipe, validate_request)


def session(**changes):
    return dict(api_version=1, session_id='synthetic.session', generation=1,
                context='simulator', ready=True, adapter='test-host', build='invented-v1',
                actor_id='invented.actor', qualification='synthetic', **changes)


def request(capability='character.health.refill', arguments=None):
    return dict(api_version=API_VERSION, id='request.one', client_id='client.one',
                token='scoped-test-token-1234567890', session_id='synthetic.session',
                generation=1, capability=capability, arguments=arguments or {})


def receipt(req, state='completed', **changes):
    return {**{k: req[k] for k in ('api_version', 'id', 'client_id', 'session_id', 'generation', 'capability')},
            'state': state, 'result': {}, 'error': None, 'verified': state == 'completed',
            'cleanup': 'not-required', **changes}


class Host:
    def __init__(self):
        self.session = session()
        self.submissions, self.reads, self.cancels = [], [], []
        self.clients, self.receipts = {}, {}
        self.next_state = 'completed'
        self.submit_error = self.status_error = self.cancel_error = False
        self.unavailable = set()

    def describe(self):
        return copy.deepcopy(self.session)

    def capabilities(self):
        return [dict(id=id, available=id not in self.unavailable, reason='Unavailable for test' if id in self.unavailable else '',
                     evidence='synthetic') for id in REGISTRY]

    def open_client(self, client_id, permissions):
        token = 'scoped-test-token-' + client_id
        self.clients[client_id] = (token, tuple(permissions))
        return dict(client_id=client_id, token=token)

    def submit(self, req):
        self.submissions.append(copy.deepcopy(req))
        validate_request(req, self.session, self.clients[req['client_id']][1])
        self.receipts[req['id']] = receipt(req, self.next_state, verified=False,
                                          result={'action': req['capability']})
        if self.submit_error:
            raise TimeoutError('lost response after effect')
        return self.receipts[req['id']]

    def status(self, request_id, client_id, token):
        self.reads.append(request_id)
        if self.status_error:
            raise TimeoutError('status did not arrive')
        return self.receipts[request_id]

    def cancel(self, request_id, client_id, token):
        self.cancels.append(request_id)
        if self.cancel_error:
            raise TimeoutError('cancel did not arrive')
        self.receipts[request_id] = dict(self.receipts[request_id], state='cancelled', verified=False, cleanup='complete')
        return self.receipts[request_id]

    def close_client(self, client_id, token):
        self.clients.pop(client_id)
        return dict(closed=True, cleanup='complete', token=token)


class Checks:
    def assert_code(self, code, callback):
        with self.assertRaises(SDKError) as raised:
            callback()
        self.assertEqual(raised.exception.code, code)


class SchemaTests(Checks, unittest.TestCase):
    def test_registry_covers_ten_existing_operations_and_explicit_simulator_extras(self):
        self.assertEqual(SDK_VERSION, '0.1.0')
        self.assertEqual(sum(s.implementation != 'simulator-only' for s in REGISTRY.values()), 10)
        self.assertEqual(capability_spec('scene.load').contexts, ('simulator',))
        self.assertEqual(len({s.id for s in REGISTRY.values()}), len(REGISTRY))
        self.assertEqual(json.loads(json.dumps(export_registry()))['api_version'], 1)

    def test_schema_does_not_accept_an_arbitrary_native_or_unknown_argument(self):
        self.assert_code('UNKNOWN_CAPABILITY', lambda: validate_arguments('native.call', {'address': 123}))
        self.assert_code('BAD_ARGUMENT', lambda: validate_arguments('vehicle.repair', {'address': 123}))

    def test_bool_is_not_an_integer_and_clock_bounds_are_exact(self):
        for hour in (True, -1, 24, 1.5, float('nan')):
            self.assert_code('BAD_ARGUMENT', lambda: validate_arguments('world.time.set', {'hour': hour, 'minute': 0}))
        self.assertEqual(validate_arguments('world.time.set', {'hour': 23, 'minute': 59}), {'hour': 23, 'minute': 59})

    def test_catalog_defaults_and_unambiguous_kind_are_validated(self):
        self.assertEqual(validate_arguments('catalog.search', {'kind': 'animal'}),
                         {'kind': 'animal', 'query': '', 'limit': 20, 'cursor': ''})
        self.assert_code('BAD_ARGUMENT', lambda: validate_arguments('catalog.search', {'kind': 'everything'}))
        self.assert_code('BAD_ARGUMENT', lambda: validate_arguments('catalog.search', {'kind': 'model', 'query': '\0'}))

    def test_scene_rejects_duplicate_ids_nonfinite_positions_and_extra_fields(self):
        obj = dict(id='crate', model='sim.object.cube', position=dict(x=0, y=1, z=2))
        scene = dict(schemaVersion=1, id='example.scene', objects=[obj])
        self.assertEqual(validate_arguments('scene.load', {'scene': scene})['scene'], scene)
        for objects in ([obj, obj], [dict(obj, position=dict(x=float('inf'), y=0, z=0))],
                        [dict(obj, position=dict(x=10**1000, y=0, z=0))], [dict(obj, address=123)]):
            self.assert_code('BAD_ARGUMENT', lambda: validate_arguments('scene.load', {'scene': dict(scene, objects=objects)}))

    def test_schema_and_argument_maps_are_immutable(self):
        with self.assertRaises(TypeError):
            REGISTRY['other'] = None
        with self.assertRaises(TypeError):
            REGISTRY['world.time.set'].arguments['other'] = None

    def test_missing_permission_refuses_without_inspecting_native_state(self):
        self.assert_code('PERMISSION_DENIED', lambda: validate_request(request(), session(), ()))

    def test_unknown_context_readiness_and_qualification_refuse_gameplay(self):
        for changes, code in (({'context': 'unknown'}, 'UNSUPPORTED_CONTEXT'),
                              ({'ready': False}, 'NOT_READY'),
                              ({'qualification': 'unknown'}, 'NOT_QUALIFIED')):
            current = session();current.update(changes)
            self.assert_code(code, lambda: validate_request(request(), current, ('character.modify',)))

    def test_unknown_session_can_open_ui_without_gameplay_mutation(self):
        current = session();current.update(context='unknown', ready=False, qualification='unknown')
        value = request('trainer.menu.open')
        self.assertEqual(validate_request(value, current, ('ui.menu',))['capability'], 'trainer.menu.open')

    def test_generation_and_exact_envelope_are_required(self):
        self.assert_code('BAD_REQUEST', lambda: validate_request(dict(request(), arbitrary_field=True)))
        current = session();current['generation'] = 2
        self.assert_code('STALE_SESSION', lambda: validate_request(request(), current, ('character.modify',)))
        self.assert_code('UNSUPPORTED_API', lambda: validate_request(dict(request(), api_version=2)))

    def test_entity_references_do_not_survive_actor_generation(self):
        ref = EntityRef('synthetic.session', 1, 'actor', 'owned.1')
        self.assertIs(ref.require_current(session()), ref)
        current = session();current['generation'] = 2
        self.assert_code('STALE_REFERENCE', lambda: ref.require_current(current))

    def test_receipt_requires_exact_correlated_result(self):
        req = request()
        self.assert_code('BAD_RECEIPT', lambda: normalize_receipt(dict(receipt(req), id='another'), req))
        self.assert_code('BAD_RECEIPT', lambda: normalize_receipt(receipt(req, 'pending', verified=True), req))

    def test_receipts_are_deeply_immutable_and_lease_material_is_redacted(self):
        req = request()
        raw = receipt(req, result={'items': [{'count': 2}], 'token': req['token'], 'text': 'host echoed '+req['token']})
        result = normalize_receipt(raw, req)
        with self.assertRaises(TypeError):
            result.result['items'][0]['count'] = 9
        text = json.dumps(result.to_dict())
        self.assertNotIn(req['token'], text)
        self.assertNotIn('token', result.result)
        self.assertIn('[redacted]', text)

    def test_verified_effect_and_uncertain_cleanup_remain_blocking(self):
        value = normalize_receipt(receipt(request(), cleanup='uncertain'))
        self.assertTrue(value.verified)
        self.assertFalse(value.terminal)


class ClientTests(Checks, unittest.TestCase):
    def setUp(self):
        self.host = Host()
        self.client = Client(self.host, client_id='test.client',
                             permissions=('character.modify', 'ui.menu', 'catalog.read', 'world.modify'))

    def test_plan_never_submits_and_pinned_session_is_immutable(self):
        plan = self.client.plan('character.health.refill')
        self.assertTrue(plan['dry_run'])
        self.assertFalse(self.host.submissions)
        with self.assertRaises(TypeError):
            self.client.session['generation'] = 2
        self.assertNotIn('token', json.dumps(plan))

    def test_duplicate_same_action_returns_original_receipt_without_resending(self):
        one = self.client.execute('character.health.refill', request_id='request.once')
        two = self.client.execute('character.health.refill', request_id='request.once')
        self.assertEqual(one, two)
        self.assertEqual(len(self.host.submissions), 1)
        self.assert_code('REQUEST_CONFLICT', lambda: self.client.execute('trainer.menu.open', request_id='request.once'))

    def test_concurrent_clients_of_same_instance_do_not_cross_the_submit_boundary_twice(self):
        original = self.host.describe
        def slow_description():
            time.sleep(.01)
            return original()
        self.host.describe = slow_description
        start = threading.Barrier(3)
        results, errors = [], []
        def execute():
            start.wait()
            try:
                results.append(self.client.execute('character.health.refill', request_id='concurrent.once'))
            except Exception as error:
                errors.append(error)
        threads = [threading.Thread(target=execute) for _ in range(2)]
        for thread in threads:thread.start()
        start.wait()
        for thread in threads:thread.join(2)
        self.assertFalse(any(thread.is_alive() for thread in threads))
        self.assertFalse(errors)
        self.assertEqual(len(self.host.submissions), 1)
        self.assertEqual(results[0], results[1])

    def test_timeout_is_indeterminate_and_poll_reconciles_original_id(self):
        self.host.submit_error = True
        result = self.client.execute('character.health.refill', request_id='request.once')
        self.assertEqual(result.state, 'indeterminate')
        self.assertEqual(self.client.execute('character.health.refill', request_id='request.once'), result)
        self.assertEqual(len(self.host.submissions), 1)
        final = self.client.status(result.id)
        self.assertEqual(final.state, 'completed')
        self.assertEqual(self.host.reads, ['request.once'])

    def test_pending_operation_blocks_conflicting_mutations_but_not_reads(self):
        self.host.next_state = 'pending'
        pending = self.client.execute('character.health.refill')
        self.assertTrue(pending.pending)
        self.assert_code('OPERATION_PENDING', lambda: self.client.execute('trainer.menu.open'))
        self.client.execute('session.describe')
        self.assertEqual(len(self.host.submissions), 2)

    def test_no_hidden_session_refresh_or_actor_retarget(self):
        self.host.session['generation'] = 2
        self.assert_code('STALE_SESSION', lambda: self.client.execute('character.health.refill'))
        self.assertFalse(self.host.submissions)
        self.client.refresh_session()
        result = self.client.execute('character.health.refill')
        self.assertEqual(result.generation, 2)

    def test_unknown_context_cannot_be_upgraded_by_client_permission(self):
        self.host.session.update(context='unknown', qualification='unknown')
        self.assert_code('UNSUPPORTED_CONTEXT', lambda: self.client.execute('character.health.refill'))
        self.assertFalse(self.host.submissions)

    def test_unavailable_capability_is_refused_before_submission(self):
        self.host.unavailable.add('character.health.refill')
        self.assert_code('CAPABILITY_UNAVAILABLE', lambda: self.client.execute('character.health.refill'))
        self.assertFalse(self.host.submissions)

    def test_terminal_receipts_do_not_regress_to_stale_pending_snapshots(self):
        result = self.client.execute('character.health.refill')
        self.host.receipts[result.id]['state'] = 'pending'
        self.host.receipts[result.id]['verified'] = False
        self.assertIs(self.client.status(result.id), result)
        self.assertFalse(self.host.reads)

    def test_mismatched_submit_reply_is_uncertain_not_success_or_retry(self):
        original = self.host.submit
        def mismatch(req):
            return dict(original(req), client_id='another.client')
        self.host.submit = mismatch
        result = self.client.execute('character.health.refill')
        self.assertEqual(result.state, 'indeterminate')
        self.assertEqual(len(self.host.submissions), 1)

    def test_bounded_history_retains_ids_and_refuses_overflow(self):
        client = Client(self.host, client_id='bounded', max_requests=2)
        client.execute('session.describe', request_id='one')
        client.execute('session.describe', request_id='two')
        self.assert_code('HISTORY_FULL', lambda: client.execute('session.describe', request_id='three'))
        client.execute('session.describe', request_id='one')
        self.assertEqual(len(self.host.submissions), 2)

    def test_wait_timeout_does_not_resend_or_report_completion(self):
        self.host.next_state = 'pending'
        result = self.client.execute('character.health.refill')
        now = [0.]
        def sleep(delta): now[0] += delta
        pending = self.client.wait(result.id, timeout=.1, poll_interval=.05, clock=lambda:now[0], sleep=sleep)
        self.assertTrue(pending.pending)
        self.assertEqual(len(self.host.submissions), 1)

    def test_cancel_requires_correlated_ack_and_close_redacts_tokens(self):
        self.host.next_state = 'pending'
        result = self.client.execute('character.health.refill')
        self.host.cancel_error = True
        self.assertTrue(self.client.cancel(result.id).pending)
        self.host.cancel_error = False
        self.assertEqual(self.client.cancel(result.id).state, 'cancelled')
        close = self.client.close()
        self.assertTrue(close['closed'])
        self.assertNotIn('token', close)
        self.assert_code('CLIENT_CLOSED', lambda: self.client.execute('session.describe'))

    def test_unknown_request_cannot_poll_or_cancel_other_client_operation(self):
        self.assert_code('UNKNOWN_REQUEST', lambda: self.client.status('not.owned'))
        self.assert_code('UNKNOWN_REQUEST', lambda: self.client.cancel('not.owned'))
        self.assertFalse(self.host.reads)
        self.assertFalse(self.host.cancels)

    def test_unacknowledged_close_preserves_client_for_reconciliation(self):
        original = self.host.close_client
        def broken(client_id, token):
            raise TimeoutError('possibly closed')
        self.host.close_client = broken
        report = self.client.close()
        self.assertFalse(report['closed'])
        self.assertEqual(report['cleanup'], 'uncertain')
        self.host.close_client = original
        self.assertTrue(self.client.close()['closed'])

    def test_repeated_close_preserves_uncertain_cleanup_and_does_not_repeat_host_call(self):
        calls = []
        def uncertain(client_id, token):
            calls.append(client_id)
            return dict(closed=True, cleanup='uncertain', token=token)
        self.host.close_client = uncertain
        first = self.client.close()
        self.assertEqual(first['cleanup'], 'uncertain')
        first['cleanup'] = 'complete'  # callers cannot alter the cached acknowledgement
        second = self.client.close()
        self.assertEqual(second['cleanup'], 'uncertain')
        self.assertTrue(second['already_closed'])
        self.assertNotIn('token', second)
        self.assertEqual(len(calls), 1)
        self.assert_code('CLIENT_CLOSED', lambda: self.client.execute('session.describe'))

    def test_malformed_close_acknowledgement_cannot_claim_clean_cleanup(self):
        original = self.host.close_client
        for malformed in (None, {}, {'closed': True}, {'closed': 1, 'cleanup': 'complete'},
                          {'closed': True, 'cleanup': []}, {'closed': True, 'cleanup': 'verified'},
                          {'closed': True, 'cleanup': 'complete', 'client_id': 'someone.else'}):
            with self.subTest(ack=malformed):
                self.host.close_client = lambda *_: malformed
                report = self.client.close()
                self.assertFalse(report['closed'])
                self.assertEqual(report['cleanup'], 'uncertain')
                self.assertEqual(report['error']['code'], 'BAD_CLEANUP')
        self.host.close_client = original
        self.assertEqual(self.client.close()['cleanup'], 'complete')


class RecipeTests(Checks, unittest.TestCase):
    def setUp(self):
        self.host = Host()
        self.client = Client(self.host, client_id='recipe.client', permissions=('ui.menu', 'world.modify'))
        self.recipe = dict(schemaVersion=1, sdk=SDK_VERSION, id='example.test', steps=[
            dict(id='open', capability='trainer.menu.open', arguments={}),
            dict(id='clock', capability='world.time.set', arguments={'hour':12,'minute':0})])

    def test_default_recipe_is_dry_run(self):
        result = run_recipe(self.recipe, self.client)
        self.assertEqual(result['state'], 'planned')
        self.assertFalse(self.host.submissions)

    def test_recipe_preflights_all_steps_before_first_mutation(self):
        self.recipe['steps'][1]['arguments']['hour'] = 99
        self.assert_code('BAD_ARGUMENT', lambda: run_recipe(self.recipe, self.client, execute=True))
        self.assertFalse(self.host.submissions)

    def test_pending_recipe_stops_without_running_later_steps(self):
        self.host.next_state = 'pending'
        result = run_recipe(self.recipe, self.client, execute=True)
        self.assertEqual(result['state'], 'pending')
        self.assertEqual(result['next_step'], 0)
        self.assertEqual(len(self.host.submissions), 1)
        self.assertIn('do not rerun', result['message'])

    def test_terminal_effect_with_pending_cleanup_is_not_a_completed_recipe(self):
        for state in ('completed', 'failed', 'refused', 'cancelled'):
            for cleanup in ('pending', 'uncertain'):
                with self.subTest(state=state, cleanup=cleanup):
                    host = Host(); host.next_state = state
                    original = host.submit
                    host.submit = lambda req: dict(original(req), cleanup=cleanup)
                    client = Client(host, permissions=('ui.menu', 'world.modify'))
                    result = run_recipe(self.recipe, client, execute=True)
                    self.assertEqual(result['state'], 'pending')
                    self.assertEqual(result['receipt_state'], state)
                    self.assertEqual(result['cleanup'], cleanup)
                    self.assertEqual(result['receipts'][0]['state'], state)
                    self.assertEqual(result['next_step'], 0)
                    self.assertEqual(len(host.submissions), 1)
                    client.close()

    def test_recipe_rejects_loops_expressions_duplicate_ids_and_wrong_version(self):
        for change in (dict(self.recipe, loop=True), dict(self.recipe, sdk='99.0.0'),
                       dict(self.recipe, steps=self.recipe['steps']*2)):
            with self.assertRaises(SDKError):
                validate_recipe(change)
        self.recipe['steps'][0]['arguments'] = {'eval': 'anything()'}
        self.assert_code('BAD_ARGUMENT', lambda: validate_recipe(self.recipe))

    def test_recipe_success_preserves_per_step_correlated_receipts(self):
        result = run_recipe(self.recipe, self.client, execute=True)
        self.assertEqual(result['state'], 'completed')
        self.assertEqual(result['next_step'], 2)
        ids = [r['id'] for r in result['receipts']]
        self.assertEqual(len(set(ids)), 2)
        self.assertEqual([r['step_id'] for r in result['receipts']], ['open','clock'])

    def test_actor_change_after_a_step_keeps_earlier_receipts_and_stops(self):
        original = self.host.submit
        def switch(req):
            reply = original(req)
            self.host.session['generation'] += 1
            return reply
        self.host.submit = switch
        result = run_recipe(self.recipe, self.client, execute=True)
        self.assertEqual(result['state'], 'refused')
        self.assertEqual(result['error']['code'], 'STALE_SESSION')
        self.assertEqual(len(result['receipts']), 1)
        self.assertEqual(result['next_step'], 1)
        self.assertEqual(len(self.host.submissions), 1)


if __name__ == '__main__':
    unittest.main()
