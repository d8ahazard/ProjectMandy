"""Synthetic owned-session and transport tests. Never attach to a game."""
import copy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_sdk import Client, SDKError
from projectmandy_host import LiveHost, PinnedSession


class Menu:
    def __init__(self, fixture):
        self.fixture = fixture
        self.calls, self.polls, self.replies = [], [], {}
        self.pending = False
        self.raise_busy = False
        self.lose_reply = False
        self.wrong_actor = False
        self.incomplete_heal = False
        self.publish_status = True
        self.runtime_status = None

    def call(self, state, action, value='', *, timeout=0, request_id=None, expected_actor=None):
        if self.raise_busy:
            raise ValueError('A previous UI request is still pending')
        self.calls.append((request_id, action, value, copy.deepcopy(expected_actor)))
        status = copy.deepcopy(self.runtime_status or self.fixture.status)
        if action in ('open', 'close'):
            status['open'] = action == 'open'
        elif value in ('player.read', 'player.heal'):
            health = status['sdk_health']
            health['revision'] = str(int(health['revision']) + 1)
            health['observed_ms'] = str(self.fixture.now)
            if value == 'player.heal':
                health['current'] = 100 if self.incomplete_heal else health['maximum']
                if self.wrong_actor:
                    health['actor_low'] = '999'
        self.runtime_status = copy.deepcopy(status)
        if self.publish_status:
            self.fixture.write_status(status)
        self.replies[request_id] = dict(id=request_id, ok=True, result=status)
        if self.lose_reply:
            raise OSError('PRIVATE PATH must never escape')
        return dict(id=request_id, pending=True) if self.pending else self.replies[request_id]

    def poll(self, state, request_id, action, value='', timeout=0):
        self.polls.append(request_id)
        return dict(id=request_id, pending=True) if self.pending else self.replies[request_id]


class HostTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.binary = self.root / 'runtime.exe'
        self.binary.write_bytes(b'invented SDK runtime')
        self.home = self.root / 'run' / 'shvi'
        self.home.mkdir(parents=True)
        self.identity = dict(image=str(self.binary), created=123456)
        self.state = dict(pid=44, identity=self.identity, binary=str(self.binary),
                          binary_sha256=hashlib.sha256(self.binary.read_bytes()).hexdigest(),
                          run=str(self.home.parent), native_environment={'SHVI_HOME':str(self.home)})
        self.path = self.root / 'session.json'
        self.path.write_text(json.dumps(self.state), encoding='utf-8')
        self.now = 100_000
        self.status = dict(open=False, sdk_health=dict(available=True, current=150, maximum=200,
                           maximum_available=True, actor_low='123', actor_high='456', observed_ms=str(self.now),
                           revision='1', profile_qualified=True, actor_guard_version=1))
        self.write_status(self.status)
        self.menu = Menu(self)
        self.host = self.make_host()

    def make_host(self, **kwargs):
        return LiveHost(self.path, identity_reader=lambda pid: self.identity, menu_api=self.menu,
                        uptime_ms=lambda:self.now, **kwargs)

    def client(self, permissions=('ui.menu','character.read')):
        return Client(self.host, permissions=permissions)

    def write_status(self, status):
        self.status = copy.deepcopy(status)
        (self.home / 'ui_status.json').write_text(json.dumps(status), encoding='utf-8')

    def test_pin_checks_binary_checksum(self):
        self.binary.write_bytes(b'not the pinned runtime')
        with self.assertRaises(SDKError):self.make_host()

    def test_pin_checks_creation_identity(self):
        self.identity = dict(image=str(self.binary), created=987)
        with self.assertRaises(SDKError):self.make_host()

    def test_receipt_cannot_retarget(self):
        self.path.write_text(json.dumps(dict(self.state, pid=99)), encoding='utf-8')
        self.assertFalse(self.host.describe()['ready'])
        rows = {r['id']:r for r in self.host.capabilities()}
        self.assertFalse(rows['character.health.read']['available'])

    def test_launch_receipt_shape(self):
        state = dict(pid=44, identity=self.identity,
                     engine={'path':str(self.binary),'sha256':self.state['binary_sha256']},
                     explicit_env={'SHVI_HOME':str(self.home)}, addon={'enabled':True,'home':str(self.home)})
        self.path.write_text(json.dumps(state), encoding='utf-8')
        self.assertTrue(self.make_host().describe()['ready'])

    def test_public_metadata_contains_no_paths_raw_actor_or_pid(self):
        data = json.dumps(self.client().execute('session.describe').to_dict())
        for private in (str(self.binary), str(self.home), 'actor_low', 'actor_high', '"pid"', '"token"'):
            self.assertNotIn(private, data)

    def test_no_qualification_ui_still_available(self):
        self.status['sdk_health']['profile_qualified'] = False
        self.write_status(self.status)
        client = self.client()
        self.assertEqual(client.describe()['context'], 'unknown')
        self.assertTrue(client.execute('trainer.menu.open').ok)
        with self.assertRaises(SDKError):client.execute('character.health.read')

    def test_live_permissions_require_operator_grant(self):
        with self.assertRaises(SDKError):self.client(('character.modify',))

    def test_menu_request_duplicate_never_resubmits(self):
        client = self.client()
        first = client.execute('trainer.menu.open', request_id='open:one')
        second = client.execute('trainer.menu.open', request_id='open:one')
        self.assertEqual(first,second)
        self.assertEqual(len(self.menu.calls),1)
        self.assertNotIn(':', self.menu.calls[0][0])
        self.host.submit(copy.deepcopy(client._requests['open:one']))
        self.assertEqual(len(self.menu.calls),1)

    def test_pending_polls_original_wire_id(self):
        client = self.client()
        self.menu.pending = True
        first = client.execute('trainer.menu.open', request_id='open.one')
        self.assertEqual(first.state,'pending')
        self.assertEqual(client.cancel('open.one').state,'pending')
        self.menu.pending = False
        self.assertTrue(client.status('open.one').ok)
        self.assertEqual(len(self.menu.calls),1)
        self.assertEqual(set(self.menu.polls),{self.menu.calls[0][0]})

    def test_lost_reply_is_indeterminate_not_resent(self):
        client = self.client()
        self.menu.lose_reply = True
        first = client.execute('trainer.menu.open',request_id='lost')
        self.assertEqual(first.state,'indeterminate')
        self.assertNotIn('PRIVATE',json.dumps(first.to_dict()))
        self.assertTrue(client.status('lost').ok)
        self.assertEqual(len(self.menu.calls),1)

    def test_existing_pending_request_refused(self):
        client = self.client()
        self.menu.raise_busy = True
        result = client.execute('trainer.menu.open')
        self.assertEqual(result.state,'refused')
        self.assertEqual(result.error['code'],'TRANSPORT_BUSY')

    def test_health_read_requires_correlated_new_revision(self):
        result = self.client().execute('character.health.read')
        self.assertTrue(result.ok)
        self.assertEqual(dict(result.result),dict(current=150,maximum=200,observation_revision=2))
        self.assertEqual(self.menu.calls[0][1:3],('activate','player.read'))

    def test_refill_uses_actor_precondition_and_readback(self):
        self.host = self.make_host(allowed_permissions=('character.read','character.modify'))
        client = self.client(('character.read','character.modify'))
        self.assertTrue(client.execute('character.health.read').ok)
        result = client.execute('character.health.refill')
        self.assertTrue(result.ok)
        self.assertEqual(result.result['current'],200)
        self.assertEqual(self.menu.calls[-1][3],dict(low='123',high='456',revision='2'))

    def unpublished_read(self):
        self.status['sdk_health'].update(available=False, revision='0', actor_low='0',actor_high='0',observed_ms='0')
        self.write_status(self.status)
        self.menu.publish_status = False
        self.menu.runtime_status = copy.deepcopy(self.status)
        self.menu.runtime_status['sdk_health'].update(available=True,actor_low='123',actor_high='456')
        self.host = self.make_host(allowed_permissions=('character.read','character.modify'))
        client = self.client(('character.read','character.modify'))
        self.assertTrue(client.execute('character.health.read').ok)
        return client

    def test_read_refresh_refill_uses_reply_before_status_publication(self):
        client = self.unpublished_read()
        client.refresh_session()
        self.assertTrue(client.describe()['ready'])
        self.assertTrue(client.execute('character.health.refill').ok)
        self.assertEqual(self.menu.calls[-1][3],dict(low='123',high='456',revision='1'))
        self.assertEqual(self.status['sdk_health']['revision'],'0')

    def test_unpublished_reply_expires_without_refresh_renewal(self):
        client = self.unpublished_read()
        self.now += 5001
        client.refresh_session()
        self.assertFalse(client.describe()['ready'])
        with self.assertRaises(SDKError):client.execute('character.health.refill')
        self.assertEqual(len(self.menu.calls),1)

    def test_newer_unavailable_status_cannot_fall_back_to_reply(self):
        client = self.unpublished_read()
        self.status['sdk_health'].update(revision='2',observed_ms=str(self.now))
        self.write_status(self.status)
        client.refresh_session()
        self.assertFalse(client.describe()['ready'])
        self.status['sdk_health']['revision'] = '0'
        self.write_status(self.status)
        self.assertFalse(client.describe()['ready'])
        with self.assertRaises(SDKError):client.execute('character.health.refill')

    def test_newer_malformed_status_cannot_revive_older_readback(self):
        client = self.unpublished_read()
        self.status['sdk_health'].update(revision='3',current='invalid')
        self.write_status(self.status)
        client.refresh_session()
        self.assertFalse(client.describe()['ready'])
        self.status['sdk_health'].update(revision='0',current=150)
        self.write_status(self.status)
        self.assertFalse(client.describe()['ready'])

    def test_newer_actor_status_invalidates_reply_actor(self):
        client = self.unpublished_read()
        self.status['sdk_health'].update(available=True,revision='2',actor_low='987',observed_ms=str(self.now))
        self.write_status(self.status)
        with self.assertRaises(SDKError):client.execute('character.health.refill')
        self.assertEqual(len(self.menu.calls),1)

    def test_old_plugin_guard_is_unavailable(self):
        self.status['sdk_health'].pop('actor_guard_version')
        self.write_status(self.status)
        rows = {r['id']:r for r in self.host.capabilities()}
        self.assertFalse(rows['character.health.refill']['available'])

    def test_refill_actor_mismatch_is_indeterminate(self):
        self.host = self.make_host(allowed_permissions=('character.modify',))
        self.menu.wrong_actor = True
        result = self.client(('character.modify',)).execute('character.health.refill')
        self.assertEqual(result.state,'indeterminate')
        self.assertEqual(result.error['code'],'READBACK_UNCERTAIN')

    def test_refill_false_success_rejected(self):
        self.host = self.make_host(allowed_permissions=('character.modify',))
        self.menu.incomplete_heal = True
        result = self.client(('character.modify',)).execute('character.health.refill')
        self.assertEqual(result.state,'indeterminate')

    def test_stale_health_prevents_mutation(self):
        self.now += 5001
        self.host = self.make_host(allowed_permissions=('character.modify',))
        with self.assertRaises(SDKError):self.client(('character.modify',)).execute('character.health.refill')
        self.assertEqual(self.menu.calls,[])

    def test_actor_change_invalidates_pinned_generation(self):
        client = self.client()
        self.status['sdk_health']['actor_low'] = '987'
        self.write_status(self.status)
        with self.assertRaises(SDKError):client.execute('character.health.read')

    def test_cleanup_does_not_close_user_owned_menu(self):
        self.status['open'] = True
        self.write_status(self.status)
        client = self.client()
        client.execute('trainer.menu.open')
        self.assertTrue(client.close()['closed'])
        self.assertEqual(len(self.menu.calls),1)

    def test_cleanup_pending_reuses_single_close_request(self):
        client = self.client()
        client.execute('trainer.menu.open')
        self.menu.pending = True
        first = self.host.close_client(client.client_id,client._token)
        second = self.host.close_client(client.client_id,client._token)
        self.assertFalse(first['closed'])
        self.assertFalse(second['closed'])
        self.assertEqual(len(self.menu.calls),2)
        self.menu.pending = False
        final = self.host.close_client(client.client_id,client._token)
        self.assertTrue(final['closed'])
        self.assertEqual(final['client_id'],client.client_id)
        self.assertEqual(self.menu.polls[-1],self.menu.calls[-1][0])

    def test_foreign_client_cannot_close_owned_menu(self):
        first, second = self.client(), self.client()
        first.execute('trainer.menu.open')
        result = second.execute('trainer.menu.close')
        self.assertEqual(result.state,'refused')
        self.assertEqual(result.error['code'],'RESOURCE_BUSY')

    def test_cleanup_can_retry_proven_prepublication_refusal(self):
        client = self.client()
        client.execute('trainer.menu.open')
        self.menu.raise_busy = True
        self.assertFalse(self.host.close_client(client.client_id,client._token)['closed'])
        self.menu.raise_busy = False
        self.assertTrue(self.host.close_client(client.client_id,client._token)['closed'])
        self.assertEqual(len(self.menu.calls),2)

    def test_unchanged_health_revision_is_not_completion(self):
        client = self.client()
        self.menu.pending = True
        client.execute('character.health.read',request_id='read')
        request_id = self.menu.calls[-1][0]
        self.menu.replies[request_id]['result']['sdk_health']['revision'] = '1'
        self.menu.pending = False
        self.assertEqual(client.status('read').state,'indeterminate')

    def test_unsupported_capabilities_explicit(self):
        supported = {r['id'] for r in self.host.capabilities() if r['available']}
        self.assertEqual(supported, {'session.describe','trainer.menu.open','trainer.menu.close',
                                     'character.health.read','character.health.refill'})

    def test_forged_lease_refused(self):
        client = self.client()
        with self.assertRaises(SDKError):self.host.status('anything',client.client_id,'x'*32)

    def test_malformed_request_has_bounded_sdk_error(self):
        with self.assertRaises(SDKError):self.host.submit({'capability':'raw.console'})


if __name__ == '__main__':unittest.main()
