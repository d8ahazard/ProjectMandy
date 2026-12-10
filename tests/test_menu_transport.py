"""Synthetic transport checks; no game or process attachment."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import menu


class TransportChecks(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.home = Path(self.directory.name)
        self.state = {'pid': 123, 'identity': {'created': 7, 'image': 'synthetic'},
                      'native_environment': {'SHVI_HOME': str(self.home)}}
        self.identity = patch.object(menu, 'identity', return_value=self.state['identity'])
        self.identity.start()
        self.addCleanup(self.identity.stop)

    def test_exclusive_complete_publication(self):
        result = menu.call(self.state, 'open', request_id='one', timeout=0)
        self.assertTrue(result['pending'])
        pending = self.home / 'ui_request.json'
        before = pending.read_bytes()
        self.assertEqual(json.loads(before), {'id': 'one', 'action': 'open', 'value': ''})
        with self.assertRaisesRegex(ValueError, 'previous UI request'):
            menu.call(self.state, 'close', request_id='two', timeout=0)
        self.assertEqual(pending.read_bytes(), before)
        self.assertEqual(list(self.home.glob('*.tmp')), [])

    def test_poll_never_resubmits_and_ignores_foreign_receipt(self):
        menu.call(self.state, 'open', request_id='one', timeout=0)
        pending = self.home / 'ui_request.json'
        pending.unlink()
        (self.home / 'ui_reply.json').write_text(json.dumps({'id': 'other', 'ok': True}))
        self.assertTrue(menu.poll(self.state, 'one', 'open')['pending'])
        self.assertFalse(pending.exists())
        (self.home / 'ui_reply.json').write_text(json.dumps({'id': 'one', 'ok': True, 'result': {'open': True}}))
        self.assertTrue(menu.poll(self.state, 'one', 'open')['result']['open'])
        self.assertFalse(pending.exists())

    def test_stale_process_refuses_before_publish(self):
        with patch.object(menu, 'identity', return_value=None):
            with self.assertRaisesRegex(ValueError, 'not running'):
                menu.call(self.state, 'open', timeout=0)
        self.assertFalse((self.home / 'ui_request.json').exists())

    def test_launch_receipt_environment_and_invalid_id(self):
        state = {**self.state, 'explicit_env': self.state['native_environment']}
        del state['native_environment']
        self.assertTrue(menu.call(state, 'status', request_id='status-1', timeout=0)['pending'])
        with self.assertRaisesRegex(ValueError, 'identity'):
            menu.call(state, 'open', request_id='../bad', timeout=0)

    def test_serialization_failure_leaves_no_partial_request(self):
        with self.assertRaises(ValueError):
            menu.call(self.state, 'set', 'synthetic', number=float('nan'), timeout=0)
        self.assertFalse((self.home / 'ui_request.json').exists())

    def test_actor_precondition_is_explicit_and_scoped(self):
        expected = {'low': '17', 'high': '9', 'revision': '2'}
        menu.call(self.state, 'activate', 'player.heal', expected_actor=expected, timeout=0)
        request = json.loads((self.home / 'ui_request.json').read_text())
        self.assertEqual(request['expected_actor'], expected)
        with self.assertRaisesRegex(ValueError, 'precondition'):
            menu.call(self.state, 'activate', 'other.action', expected_actor=expected, timeout=0)


if __name__ == '__main__':
    unittest.main()
