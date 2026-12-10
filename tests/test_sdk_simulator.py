"""Production SDK/host conformance with invented metadata; no game is opened."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))

from projectmandy_sdk import API_VERSION, Client, EntityRef, REGISTRY, SDKError, normalize_receipt
from projectmandy_simulator import SimulatorHost, SimulationError
from projectmandy_simulator.world import EventLog


PERMISSIONS = tuple(sorted({scope for spec in REGISTRY.values() for scope in spec.required_permissions}))


def scene(name='original-demo', model='sim.object.cube'):
    return {'schemaVersion': 1, 'id': name, 'objects': [
        {'id': 'cube', 'model': model, 'position': {'x': 1, 'y': 2, 'z': 3}}]}


def envelope(host, lease, request_id, capability, arguments=None):
    state = host.describe()
    return {'api_version': API_VERSION, 'id': request_id, 'client_id': lease['client_id'],
            'token': lease['token'], 'session_id': state['session_id'],
            'generation': state['generation'], 'capability': capability,
            'arguments': {} if arguments is None else arguments}


class SimulatorConformance(unittest.TestCase):
    def client(self, host=None, name='creator', permissions=PERMISSIONS):
        host = host or SimulatorHost()
        return host, Client(host, client_id=name, permissions=permissions)

    def test_hello_world_uses_actual_sdk_and_cleans_owned_resources(self):
        host, client = self.client()
        self.assertTrue(all(row['evidence'] == 'synthetic' for row in client.capabilities()))
        self.assertEqual(client.describe()['qualification'], 'synthetic')
        self.assertTrue(client.execute('events.subscribe', {'subscription': 'ready', 'event': 'session.ready'}).ok)
        ready = client.execute('events.poll', {'subscription': 'ready'})
        self.assertEqual(ready.result['events'][0]['event'], 'session.ready')
        self.assertTrue(client.execute('ui.panel.show', {'id': 'hello', 'title': 'Hello Mandy', 'text': 'Original creator example'}).ok)
        catalog = client.execute('catalog.search', {'kind': 'prop', 'query': 'cube'})
        self.assertEqual(catalog.result['items'][0]['id'], 'sim.object.cube')
        self.assertEqual(catalog.result['provenance'], 'invented-simulator-fixtures')
        loaded = client.execute('scene.load', {'scene': scene()})
        self.assertTrue(loaded.ok)
        reference = loaded.result['entities'][0]
        EntityRef(**dict(reference)).require_current(host.describe())
        self.assertEqual(host.metrics()['entities'], 1)
        cleanup = client.close()
        self.assertTrue(cleanup['closed'])
        self.assertEqual(cleanup['cleanup'], 'complete')
        self.assertEqual(cleanup['released'], {'entities': 1, 'panels': 1, 'scenes': 1, 'subscriptions': 1})
        self.assertEqual(host.metrics()['entities'], 0)
        self.assertEqual(host.metrics()['subscriptions'], 0)
        self.assertEqual(host.metrics()['requests'], 0)

    def test_exact_duplicate_is_at_most_once_even_after_completion(self):
        host = SimulatorHost()
        lease = host.open_client('author', PERMISSIONS)
        request = envelope(host, lease, 'same-id', 'vehicle.repair')
        first = host.submit(request)
        self.assertEqual(first['state'], 'accepted')
        self.assertEqual(host.submit(deepcopy(request)), first)
        host.advance(ticks=3)
        self.assertEqual(host.submit(request)['state'], 'completed')
        self.assertEqual(host.metrics()['applied_effects'], 1)
        changed = {**request, 'capability': 'world.time.set', 'arguments': {'hour': 3, 'minute': 0}}
        self.assertEqual(host.submit(changed)['error']['code'], 'CONFLICT')
        self.assertEqual(host.world.time_hour, 12)

    def test_client_wait_timeout_stays_pending_without_resend(self):
        host, client = self.client()
        host.configure_next('vehicle.repair', state='pending')
        first = client.execute('vehicle.repair', request_id='pending-repair')
        current = client.wait(first.id, timeout=.2, poll_interval=.01, clock=lambda: host.now, sleep=host.advance)
        self.assertTrue(current.pending)
        self.assertEqual(host.metrics()['requests'], 1)
        self.assertEqual(host.metrics()['applied_effects'], 0)
        self.assertEqual(client.execute('vehicle.repair', request_id=first.id).id, first.id)
        self.assertEqual(host.metrics()['requests'], 1)
        self.assertEqual(client.cancel(first.id).state, 'cancelled')
        self.assertEqual(host.metrics()['pending_jobs'], 0)
        client.close()

    def test_uncertain_applied_operation_requires_original_reconciliation(self):
        host, client = self.client()
        host.configure_next('world.time.set', state='indeterminate')
        first = client.execute('world.time.set', {'hour': 18, 'minute': 15}, request_id='uncertain-time')
        host.advance(ticks=4)
        uncertain = client.status(first.id)
        self.assertEqual(uncertain.state, 'indeterminate')
        self.assertFalse(uncertain.verified)
        self.assertEqual(uncertain.cleanup, 'uncertain')
        self.assertEqual(host.world.time_hour, 18.25)
        self.assertEqual(client.cancel(first.id).state, 'indeterminate')
        with self.assertRaises(SDKError):
            client.execute('character.health.refill')
        # Test-only reconciliation observes the effect already applied, without
        # replaying it or allowing the SDK to discard an uncertain operation.
        host.reconcile(first.id, client.client_id, client._token)
        self.assertEqual(client.status(first.id).state, 'completed')
        self.assertEqual(host.metrics()['applied_effects'], 1)
        client.close()
        self.assertEqual(host.world.time_hour, 12)

    def test_unknown_or_unqualified_context_refuses_raw_host_mutations(self):
        for context, qualification in [('unknown', 'unknown'), ('simulator', 'unknown'), ('local-story', 'unknown')]:
            with self.subTest(context=context):
                host = SimulatorHost(context=context)
                host.qualification = qualification
                lease = host.open_client('author', PERMISSIONS)
                receipt = host.submit(envelope(host, lease, 'not-authorized', 'vehicle.repair'))
                self.assertEqual(receipt['state'], 'refused')
                self.assertIn(receipt['error']['code'], ('UNSUPPORTED_CONTEXT', 'NOT_QUALIFIED'))
                self.assertEqual(host.metrics()['applied_effects'], 0)

    def test_not_ready_permission_and_invalid_token_are_host_guards(self):
        host = SimulatorHost(ready=False)
        lease = host.open_client('read-only', ('world.read',))
        denied = host.submit(envelope(host, lease, 'denied', 'world.time.set', {'hour': 6, 'minute': 0}))
        self.assertEqual(denied['state'], 'refused')
        host.ready = True
        denied = host.submit(envelope(host, lease, 'still-denied', 'world.time.set', {'hour': 6, 'minute': 0}))
        self.assertEqual(denied['error']['code'], 'PERMISSION_DENIED')
        forged = envelope(host, lease, 'forged', 'world.snapshot')
        forged['token'] = 'not-the-real-token'
        self.assertEqual(host.submit(forged)['error']['code'], 'PERMISSION_DENIED')
        self.assertEqual(host.metrics()['applied_effects'], 0)

    def test_session_reload_revokes_tokens_and_entity_references(self):
        host, client = self.client()
        loaded = client.execute('scene.load', {'scene': scene()})
        reference = dict(loaded.result['entities'][0])
        request = envelope(host, {'client_id': client.client_id, 'token': client._token}, 'stale-request', 'vehicle.repair')
        host.reset_session()
        self.assertEqual(host.submit(request)['state'], 'refused')
        with self.assertRaises(SimulationError):
            host.world.resolve(reference)
        self.assertEqual(host.metrics()['entities'], 0)
        self.assertEqual(host.metrics()['clients'], 0)
        with self.assertRaises(SDKError):
            EntityRef(**reference).require_current(host.describe())

    def test_actor_handoff_expires_reference_and_blocks_queued_actor_effect(self):
        host, client = self.client()
        original = host.world.player_ref()
        receipt = client.execute('character.health.refill')
        host.world.player['health'] = 35
        host.change_actor('sim.actor.fox')
        host.advance(ticks=4)
        self.assertEqual(client.status(receipt.id).state, 'failed')
        self.assertEqual(host.world.player['health'], 35)
        with self.assertRaises(SimulationError):
            host.world.resolve(original)
        self.assertEqual(host.metrics()['busy_domains'], 0)
        client.close()

    def test_scene_roundtrip_retains_logical_ids_and_no_duplicate_objects(self):
        host, client = self.client()
        document = scene()
        self.assertTrue(client.execute('scene.load', {'scene': document}).ok)
        exported = host.export_scene('original-demo', client.client_id, client._token)
        self.assertNotIn('references', json.dumps(exported))
        self.assertTrue(client.execute('scene.clear').ok)
        self.assertTrue(client.execute('scene.load', {'scene': exported}).ok)
        self.assertEqual(host.metrics()['entities'], 1)
        refused = client.execute('scene.load', {'scene': exported})
        self.assertEqual(refused.state, 'refused')
        self.assertEqual(host.metrics()['entities'], 1)
        client.close()

    def test_actor_handoff_releases_only_actor_overrides(self):
        host, client = self.client()
        for capability, args in [('character.invincibility.set', {'enabled': True}),
                                 ('powers.equip.set', {'enabled': True}),
                                 ('world.time.set', {'hour': 19, 'minute': 0})]:
            receipt = client.execute(capability, args)
            host.advance(ticks=3)
            self.assertTrue(client.status(receipt.id).ok)
        self.assertTrue(host.world.player['invincible'])
        self.assertTrue(host.world.player['powers_equipped'])
        host.change_actor('sim.actor.fox')
        self.assertFalse(host.world.player['invincible'])
        self.assertFalse(host.world.player['powers_equipped'])
        self.assertEqual(host.world.time_hour, 19)
        self.assertEqual(host.metrics()['leases'], 1)
        client.close()
        self.assertEqual(host.world.time_hour, 12)

    def test_scene_preflight_is_atomic_for_missing_models_capacity_and_duplicates(self):
        host, client = self.client(SimulatorHost(entity_limit=1))
        document = scene()
        document['objects'].append({'id': 'lamp', 'model': 'sim.object.lamp', 'position': {'x': 0, 'y': 0, 'z': 0}})
        self.assertEqual(client.execute('scene.load', {'scene': document}).state, 'refused')
        self.assertEqual(host.metrics()['entities'], 0)
        self.assertEqual(client.execute('scene.load', {'scene': scene(model='sim.object.absent')}).state, 'refused')
        self.assertEqual(host.metrics()['entities'], 0)
        document = scene(); document['objects'].append(deepcopy(document['objects'][0]))
        with self.assertRaises(SDKError):
            client.execute('scene.load', {'scene': document})
        self.assertEqual(host.metrics()['entities'], 0)
        client.close()

    def test_client_cannot_clear_or_release_another_clients_resources(self):
        host, first = self.client(name='first')
        _, second = self.client(host, name='second')
        first.execute('scene.load', {'scene': scene()})
        second.execute('scene.load', {'scene': scene()})
        self.assertEqual(host.metrics()['entities'], 2)
        first.execute('scene.clear')
        self.assertEqual(host.metrics()['entities'], 1)
        first.close()
        self.assertEqual(host.metrics()['entities'], 1)
        second.close()
        self.assertEqual(host.metrics()['entities'], 0)

    def test_shared_override_conflict_and_cleanup_restore_original(self):
        host, first = self.client(name='first')
        _, second = self.client(host, name='second')
        receipt = first.execute('world.time.set', {'hour': 8, 'minute': 30})
        host.advance(ticks=4)
        self.assertTrue(first.status(receipt.id).ok)
        denied = second.execute('world.time.set', {'hour': 21, 'minute': 0})
        self.assertEqual(denied.state, 'refused')
        self.assertEqual(host.world.time_hour, 8.5)
        first.close()
        self.assertEqual(host.world.time_hour, 12)
        receipt = second.execute('world.time.set', {'hour': 21, 'minute': 0})
        host.advance(ticks=4)
        self.assertTrue(second.status(receipt.id).ok)
        second.close()
        self.assertEqual(host.world.time_hour, 12)

    def test_request_history_is_bounded_without_eviction_or_replay(self):
        host = SimulatorHost(request_limit=2)
        lease = host.open_client('author', PERMISSIONS)
        first = envelope(host, lease, 'one', 'session.describe')
        host.submit(first)
        host.submit(envelope(host, lease, 'two', 'session.describe'))
        refused = host.submit(envelope(host, lease, 'three', 'vehicle.repair'))
        self.assertEqual(refused['error']['code'], 'CAPACITY')
        self.assertEqual(host.submit(first)['state'], 'completed')
        self.assertEqual(host.metrics()['requests'], 2)
        self.assertEqual(host.metrics()['applied_effects'], 0)

    def test_event_queue_loss_is_explicit_and_subscribers_are_isolated(self):
        log = EventLog(limit=4)
        first = log.subscribe('first', replay=True)
        second = log.subscribe('second', event='wanted')
        for index in range(8):
            log.emit('wanted' if index % 2 else 'other', {'index': index})
        self.assertEqual(len(log.events), 4)
        first_poll = log.poll('first', first)
        self.assertEqual(first_poll['dropped'], 4)
        self.assertEqual(len(first_poll['events']), 4)
        self.assertEqual(log.poll('first', first)['events'], [])
        second_poll = log.poll('second', second)
        self.assertEqual(len(second_poll['events']), 2)
        with self.assertRaises(SimulationError):
            log.poll('first', second)
        log.release('first')
        self.assertEqual(len(log.subscriptions), 1)

    def test_negative_or_invalid_queries_and_deep_arguments_are_refused(self):
        host = SimulatorHost()
        lease = host.open_client('author', PERMISSIONS)
        for index, cursor in enumerate(('-1', 'not-a-cursor')):
            result = host.submit(envelope(host, lease, f'bad-cursor-{index}', 'catalog.search', {'kind': 'prop', 'cursor': cursor}))
            self.assertEqual(result['state'], 'refused')
        malformed = envelope(host, lease, 'bad-shape', 'world.snapshot')
        malformed['id'] = []
        self.assertEqual(host.submit(malformed)['state'], 'refused')
        malformed = envelope(host, lease, 'bad-api', 'world.snapshot')
        malformed['api_version'] = 999
        self.assertEqual(host.submit(malformed)['error']['code'], 'UNSUPPORTED_API')

    def test_loading_session_does_not_emit_false_ready_event(self):
        host, client = self.client(SimulatorHost(ready=False))
        client.execute('events.subscribe', {'subscription': 'ready', 'event': 'session.ready'})
        self.assertEqual(tuple(client.execute('events.poll', {'subscription': 'ready'}).result['events']), ())
        host.set_ready(True)
        events = client.execute('events.poll', {'subscription': 'ready'}).result['events']
        self.assertEqual(len(events), 1)
        self.assertEqual(events[0]['event'], 'session.ready')
        host.set_ready(False)
        client.execute('events.unsubscribe', {'subscription': 'ready'})
        client.execute('events.subscribe', {'subscription': 'again', 'event': 'session.ready'})
        self.assertEqual(tuple(client.execute('events.poll', {'subscription': 'again'}).result['events']), ())
        client.close()

    def test_returned_values_are_detached_and_do_not_mutate_host(self):
        host = SimulatorHost()
        lease = host.open_client('author', PERMISSIONS)
        request = envelope(host, lease, 'snapshot', 'world.snapshot')
        result = host.submit(request)
        result['result']['player']['health'] = -1
        result['state'] = 'failed'
        self.assertEqual(host.world.player['health'], 100)
        self.assertEqual(host.submit(request)['state'], 'completed')
        self.assertEqual(host.submit(request)['result']['player']['health'], 100)

    def test_100_package_reloads_have_no_owned_resource_growth(self):
        host = SimulatorHost(event_limit=16)
        for index in range(100):
            with Client(host, client_id='reloadable', permissions=PERMISSIONS) as client:
                client.execute('events.subscribe', {'subscription': 'ready', 'event': 'session.ready'})
                client.execute('ui.panel.show', {'id': 'panel', 'title': 'Reload example', 'text': str(index)})
                client.execute('scene.load', {'scene': scene()})
            metrics = host.metrics()
            for name in ('clients', 'requests', 'pending_jobs', 'entities', 'panels', 'scenes', 'subscriptions', 'leases', 'busy_domains'):
                self.assertEqual(metrics[name], 0, (index, name, metrics))
            self.assertLessEqual(metrics['events'], 16)

    def test_sixty_minutes_of_simulated_idle_time_is_bounded(self):
        # This advances sixty minutes of SIMULATED updates, not an hour-long
        # real-time or live-game stability qualification.
        host = SimulatorHost(event_limit=8)
        before = host.metrics()
        for _ in range(60 * 60 * 60):
            host.advance(ticks=1)
        after = host.metrics()
        self.assertAlmostEqual(after['simulated_seconds'], 3600, places=6)
        for name in ('clients', 'requests', 'pending_jobs', 'entities', 'panels', 'scenes', 'subscriptions', 'leases', 'busy_domains'):
            self.assertEqual(after[name], before[name])
        self.assertLessEqual(after['events'], 8)


if __name__ == '__main__':
    unittest.main()
