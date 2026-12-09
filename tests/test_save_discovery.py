from pathlib import Path
import json
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from test_save_import import container, jsav, put_container

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_save import discovery as d, import_stage as imp, install_stage as ins, codec


class SaveDiscoveryTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.local = self.root / 'local'
        self.sg = self.local / 'SaveGarage'
        self.decoded = self.sg / 'decrypted-edits' / 'synthetic' / 'dec' / 'sdimg_SAVEDATASARC0001' / 'SARC0001'
        self.decoded.parent.mkdir(parents=True)
        self.decoded.write_bytes(jsav(222))
        self.base = self.sg / 'decrypted-edits' / 'synthetic' / 'xbox-base' / 'SARC0001'
        self.base.parent.mkdir()
        self.base.write_bytes(container(jsav(), flags=0x180)['0'])
        self.data = self.root / 'data'
        self.target = put_container(self.data / '7952987A' / 'saves' / '0009000000000001'
                                    / ins.SCID / imp._container_name('SARC0001') / 'v1', container(jsav()))
        self.profile = self.root / 'profile.json'
        self.profile.write_text(json.dumps({'data': str(self.data)}))
        self.env = {'LOCALAPPDATA': str(self.local), 'USERPROFILE': str(self.root / 'home')}

    def test_realistic_decoded_and_encrypted_cache_without_reading_secrets(self):
        secret = self.sg / 'xbox' / 'keys.json'
        secret.parent.mkdir()
        secret.write_text('this file must not be parsed')
        with patch.object(d, 'inspect_export', wraps=d.inspect_export) as inspect:
            result = d.discover(self.profile, environ=self.env)
        self.assertEqual(len(result['candidates']), 2)
        good, encrypted = result['candidates']
        self.assertTrue(good['compatible'])
        self.assertEqual(good['format'], 'JSAV-v3')
        self.assertIsNone(good['slot'])
        self.assertEqual(good['source_slot_hint'], 'SARC0001')
        self.assertIsNone(good['slot_source'])
        self.assertEqual(good['target_scope'], 'explicit_local_story_slot')
        self.assertFalse(encrypted['compatible'])
        self.assertEqual(encrypted['encryption_state'], 'encrypted')
        self.assertEqual(result['targets'][0]['path'], str(self.target))
        self.assertNotIn(secret, [call.args[0] for call in inspect.call_args_list])
        self.assertFalse(result['live_save_modified'])
        self.assertFalse((self.target.parent / 'v2').exists())

    def test_browse_adds_file_outside_default_folders(self):
        source = self.root / 'selected.memory'
        source.write_bytes(jsav())
        result = d.discover(self.profile, source=source, roots=[])
        self.assertEqual(len(result['candidates']), 1)
        self.assertEqual(result['candidates'][0]['origin'], 'Selected file')

    def test_file_budget_is_bounded(self):
        with patch.object(d, 'MAX_FILES', 1):
            result = d.discover(roots=[(self.sg, 5, 'synthetic')])
        self.assertIn('directory-entry limit', ' '.join(result['notices']))

    def test_does_not_follow_linked_source(self):
        link = self.root / 'linked-save'
        try:
            link.symlink_to(self.decoded)
        except OSError:
            self.skipTest('Symlink creation unavailable')
        with self.assertRaisesRegex(ValueError, 'links|reparse'):
            d.discover(source=link, roots=[])

    def test_invalid_signature_candidate_is_actionable_not_a_hang(self):
        bad = self.root / 'bad-save'
        bad.write_bytes(b'JSAVbroken')
        result = d.discover(source=bad, roots=[])
        self.assertEqual(result['candidates'], [])
        self.assertTrue(result['notices'])

    def test_profile_requires_absolute_data_and_current_valid_slot(self):
        self.profile.write_text(json.dumps({'data': 'relative'}))
        with self.assertRaisesRegex(ValueError, 'absolute'):
            d.discover_targets(self.profile)

    def test_import_explicitly_installs_new_version_and_preserves_backup(self):
        before = {p.name: p.read_bytes() for p in self.target.iterdir()}
        with patch.object(ins, '_active_titles', return_value=[]):
            result = d.import_selected(self.decoded, self.profile, self.target)
        installed = Path(result['installed_version'])
        self.assertEqual(installed.name, 'v2')
        self.assertEqual(codec.read_save(installed).document.raw, self.decoded.read_bytes())
        self.assertEqual(before, {p.name: p.read_bytes() for p in self.target.iterdir()})
        self.assertTrue((Path(result['backup']) / 'installation-receipt.json').is_file())
        self.assertFalse(result['runtime_qualified'])

    def test_running_game_refuses_before_staging(self):
        with patch.object(ins, '_active_titles', return_value=[{'pid': 1}]):
            with self.assertRaisesRegex(ValueError, 'Close every'):
                d.import_selected(self.decoded, self.profile, self.target)
        self.assertFalse((self.data.parent / 'save-imports').exists())

    def test_wrong_profile_destination_is_refused(self):
        wrong = self.root / 'other-profile' / 'data'
        wrong.mkdir(parents=True)
        self.profile.write_text(json.dumps({'data': str(wrong)}))
        with patch.object(ins, '_active_titles', return_value=[]):
            with self.assertRaisesRegex(ValueError, 'selected launcher profile'):
                d.import_selected(self.decoded, self.profile, self.target)

    def test_encrypted_source_never_installs(self):
        with patch.object(ins, '_active_titles', return_value=[]):
            with self.assertRaisesRegex(ValueError, 'Encrypted'):
                d.import_selected(self.base, self.profile, self.target)
        self.assertFalse((self.target.parent / 'v2').exists())

    def test_decoded_filename_is_hint_not_authoritative_outer_slot(self):
        source = self.decoded.with_name('SARC0015')
        source.write_bytes(jsav(333))
        with patch.object(ins, '_active_titles', return_value=[]):
            result = d.import_selected(source, self.profile, self.target)
        self.assertEqual(codec.read_save(Path(result['installed_version'])).document.raw, source.read_bytes())
        self.assertEqual(result['staged']['source_slot_hint'], 'SARC0015')
        self.assertIsNone(result['staged']['source_slot'])
        self.assertEqual(result['staged']['target_slot'], 'SARC0001')
        self.assertEqual(result['staged']['slot_binding'], 'explicit_local_template')

    def test_plain_asav_authoritative_cross_slot_is_still_refused(self):
        source = self.root / 'foreign.asav'
        source.write_bytes(container(jsav(), slot='SARC0015')['0'])
        with patch.object(ins, '_active_titles', return_value=[]):
            with self.assertRaisesRegex(ValueError, 'Select exactly one|same source slot'):
                d.import_selected(source, self.profile, self.target)
        self.assertFalse((self.target.parent / 'v2').exists())

    def test_cli_browse_json_has_no_other_output(self):
        tool = Path(__file__).resolve().parents[1] / 'tools' / 'savegarage_import.py'
        result = subprocess.run([sys.executable, '-B', str(tool), '--profile', str(self.profile),
                                 'discover', '--source', str(self.decoded), '--json'],
                                capture_output=True, text=True, env=dict(__import__('os').environ, LOCALAPPDATA=str(self.local), USERPROFILE=str(self.root)))
        self.assertEqual(result.returncode, 0, result.stderr)
        reply = json.loads(result.stdout)
        self.assertTrue(reply['ok'])
        self.assertEqual(reply['schema'], 'ProjectMandy.SaveGarageDiscovery')


if __name__ == '__main__':
    unittest.main()
