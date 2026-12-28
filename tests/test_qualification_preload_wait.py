"""Synthetic clocks/receipts only: no process access, game input or hashing."""
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import qualify_trainer as normal
import start_feature_qualifier as features


class Clock:
    def __init__(self): self.now = 0
    def monotonic(self): return self.now
    def sleep(self, seconds): self.now += seconds


class PreloadWaitTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.home = self.root / 'shvi'; self.home.mkdir()
        self.path = self.root / 'state.json'
        self.state = {'pid': 123, 'identity': {'image': 'invented.exe', 'created': 456},
                      'qualification_capabilities_only': True}
        self.path.write_text(json.dumps(self.state))
        self.clock = Clock()

    def receipt(self, **changes):
        value = normal.lifecycle_receipt(self.state, 'waiting-link', 'Synthetic preload')
        value.update(changes)
        (self.home / 'appearance_qualification.json').write_text(json.dumps(value))
        return value

    def ready(self):
        return self.receipt(qualified=True, state='qualified', terminal=True)

    def main_normal(self, separate):
        arguments = ['qualify_trainer.py', '--state', str(self.path), '--exe', 'invented.exe', '--wait-seconds', '600']
        if separate: arguments += ['--startup-wait-seconds', '14400']
        process = Mock(pid=123)
        profile = Mock(return_value=(1, []))
        vm = Mock(return_value=process)
        def link(*_):
            profile.assert_not_called(); vm.assert_not_called()
            self.clock.now = 3000  # A50-minute pipeline preload; no actual sleep.
        inspect = Mock(side_effect=[normal.live.Refusal('Synthetic metadata settling'), (0x20000, True)])
        with patch.object(sys, 'argv', arguments), patch.object(normal, 'verify_owned_identity'), \
             patch.object(normal, 'wait_for_link', side_effect=link), patch.object(normal.live, 'profile', profile), \
             patch.object(normal.live, 'Process', vm), patch.object(normal, 'inspect', inspect), \
             patch.object(normal.time, 'monotonic', self.clock.monotonic), patch.object(normal.time, 'sleep', self.clock.sleep), \
             contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            result = normal.main()
        return result, inspect

    def test_wait_for_first_offline_tick_after_link(self):
        log = self.home / 'shvi.log'
        log.write_bytes(b'script linked abcd name 0x48391B87\nnative base global aa\n')
        state = dict(self.state, qualification_wait_for_offline=True)
        pieces = iter([b'[18:38:14.173] online guard: mode unknown -> off',
                       b'line\nonline guard: mode offline -> online\n',
                       b'online guard: mode online -> offline\n'])
        def advance(_):
            self.clock.now += 400
            with log.open('ab') as stream:
                stream.write(next(pieces))
        with patch.object(normal, 'verify_owned_identity') as verify, \
             patch.object(normal.time, 'monotonic', self.clock.monotonic), patch.object(normal.time, 'sleep', advance):
            normal.wait_for_link(self.state, self.home, 0, 2)  # legacy
            normal.wait_for_link(state, self.home, 14400, 2)
        self.assertEqual(self.clock.now, 1200)
        self.assertEqual(verify.call_count, 5)

    def test_offline_wait_remains_bounded_and_requires_both_signals(self):
        for content in [b'online guard: mode unknown -> offline\n',
                        b'script linked abcd name 0x48391B87\nnative base global aa\n']:
            (self.home / 'shvi.log').write_bytes(content)
            with patch.object(normal, 'verify_owned_identity'), self.assertRaisesRegex(normal.live.Refusal, 'offline tick'):
                normal.wait_for_link(dict(self.state, qualification_wait_for_offline=True), self.home, 0, 2)

    def test_long_preload_does_not_spend_qualification_budget(self):
        result, inspect = self.main_normal(True)
        self.assertEqual(result, 0); self.assertEqual(inspect.call_count, 2)
        receipt = json.loads((self.home / 'appearance_qualification.json').read_text())
        self.assertTrue(receipt['qualified']); self.assertEqual(receipt['state'], 'qualified')
        self.assertTrue(receipt['terminal']); self.assertEqual(receipt['lifecycle_version'], 2)

    def test_manual_cli_without_new_flag_keeps_legacy_deadline(self):
        result, inspect = self.main_normal(False)
        self.assertEqual(result, 2); self.assertEqual(inspect.call_count, 1)
        receipt = json.loads((self.home / 'appearance_qualification.json').read_text())
        self.assertEqual(receipt['state'], 'failed'); self.assertTrue(receipt['terminal'])

    def test_feature_wait_joins_pending_receipt_past600_seconds(self):
        self.receipt()
        checks = Mock()
        def advance(_):
            self.clock.now += 500
            if self.clock.now >= 3000: self.ready()
        with patch.object(normal.time, 'monotonic', self.clock.monotonic), patch.object(normal.time, 'sleep', advance):
            value = normal.wait_for_normal_receipt(self.state, self.home, 15000, identity_check=checks)
        self.assertTrue(value['qualified']); self.assertGreaterEqual(checks.call_count, 7)
        self.assertEqual(self.clock.now, 3000)

    def test_terminal_failure_aborts_without_waiting_or_feature_child(self):
        self.receipt(state='failed', terminal=True, reason='Synthetic wrong native span')
        with patch.object(features.sys, 'argv', ['start_feature_qualifier.py', '--state', str(self.path), '--exe', 'invented.exe', '--startup-wait-seconds', '14400']), \
             patch.object(features, 'verify_owned_identity'), patch.object(features.subprocess, 'run') as run:
            with self.assertRaisesRegex(normal.live.Refusal, 'wrong native span'): features.main()
        run.assert_not_called()

    def test_later_normal_failure_stops_optional_source_wait(self):
        with patch.object(features.sys, 'argv', ['start_feature_qualifier.py', '--state', str(self.path), '--exe', 'invented.exe', '--startup-wait-seconds', '14400']), \
             patch.object(features, 'verify_owned_identity'), \
             patch.object(features, 'wait_for_normal_receipt', side_effect=[None, normal.live.Refusal('Synthetic later normal failure')]), \
             patch.object(features.subprocess, 'run') as run:
            with self.assertRaisesRegex(normal.live.Refusal, 'later normal failure'): features.main()
        run.assert_not_called()

    def test_wrong_process_failure_cannot_end_or_qualify_new_process(self):
        self.receipt(pid=999, state='failed', terminal=True, reason='Stale process')
        def advance(_): self.clock.now += 1; self.ready()
        with patch.object(normal.time, 'monotonic', self.clock.monotonic), patch.object(normal.time, 'sleep', advance):
            value = normal.wait_for_normal_receipt(self.state, self.home, 5, identity_check=lambda _: None)
        self.assertEqual(value['pid'], 123); self.assertEqual(self.clock.now, 1)

    def test_process_exit_aborts_readiness_wait(self):
        checks = Mock(side_effect=[None, normal.live.Refusal('Synthetic owned process exited')])
        with patch.object(normal.time, 'sleep', self.clock.sleep), patch.object(normal.time, 'monotonic', self.clock.monotonic):
            with self.assertRaisesRegex(normal.live.Refusal, 'process exited'):
                normal.wait_for_normal_receipt(self.state, self.home, 14400, identity_check=checks)
        self.assertEqual(checks.call_count, 2)

    def feature_main(self, child, late_source=False):
        marker = self.home / 'animal-loadout-source.private.json'
        if not late_source: marker.write_text(json.dumps({'version': 1, 'state': 'unavailable'}))
        def source_wait(_):
            self.clock.now += 500
            if self.clock.now >= 6000: marker.write_text(json.dumps({'version': 1, 'state': 'unavailable'}))
        def ready(*_, **__): self.clock.now = max(3000, self.clock.now)
        with patch.object(features.sys, 'argv', ['start_feature_qualifier.py', '--state', str(self.path), '--exe', 'invented.exe', '--timeout', '600', '--startup-wait-seconds', '14400']), \
             patch.object(features, 'verify_owned_identity'), patch.object(features, 'wait_for_normal_receipt', side_effect=ready) as wait, \
             patch.object(features.time, 'monotonic', self.clock.monotonic), patch.object(features.time, 'sleep', source_wait), patch.object(features.subprocess, 'run', child), \
             contextlib.redirect_stdout(io.StringIO()):
            result = features.main()
        self.assertEqual(wait.call_args.args[2], 15000)
        return result

    def test_feature_child_gets_fresh_post_ready_budget_and_runs_once(self):
        run = Mock(return_value=Mock(returncode=0))
        self.assertEqual(self.feature_main(run), 0)
        self.assertEqual(run.call_count, 1); self.assertEqual(run.call_args.kwargs['timeout'], 600)
        self.assertIn('--capabilities-only', run.call_args.args[0])

    def test_optional_source_readiness_uses_startup_budget_not_scan_budget(self):
        run = Mock(return_value=Mock(returncode=0))
        self.assertEqual(self.feature_main(run, late_source=True), 0)
        self.assertEqual(self.clock.now, 6000)
        self.assertEqual(run.call_count, 1); self.assertEqual(run.call_args.kwargs['timeout'], 600)

    def test_feature_timeout_never_starts_a_second_child(self):
        run = Mock(side_effect=subprocess.TimeoutExpired('synthetic', 600))
        with self.assertRaisesRegex(normal.live.Refusal, 'post-ready qualification deadline'): self.feature_main(run)
        self.assertEqual(run.call_count, 1)


if __name__ == '__main__': unittest.main()
