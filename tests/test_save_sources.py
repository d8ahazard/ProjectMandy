"""Synthetic-only save source discovery, import, backup and rollback checks."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import save_sources as sources

SCID = '00000000-0000-0000-0000-00007952987a'


def make_profile(data, slots=('SARC0001',), *, mtime=None, storage=True, payload=b'invented save'):
    profile = Path(data) / sources.TITLE
    for slot in slots:
        version = profile / 'saves' / '0009000000000001' / SCID / (slot + '~0123456789abcdef') / 'v1'
        version.mkdir(parents=True, exist_ok=True)
        for name in ('0', '1', 'manifest'):
            path = version / name
            path.write_bytes(payload + name.encode())
            if mtime:
                os.utime(path, (mtime, mtime))
    if storage:
        (profile / 'storage' / 'profile').mkdir(parents=True, exist_ok=True)
        (profile / 'storage' / 'profile' / 'stats.bin').write_bytes(b'invented storage')
    (profile / 'settings.ini').write_text('[invented]\n')
    return profile


class SaveSourceTests(unittest.TestCase):
    def test_transient_access_denied_folder_renames_are_retried(self):
        denied = PermissionError(13, 'Access is denied');denied.winerror = 5
        sleeps = []
        with patch.object(sources.os, 'replace', side_effect=[denied, denied, None]) as replace:
            sources._rename(Path('a'), Path('b'), sleep=sleeps.append)
        self.assertEqual(replace.call_count, 3);self.assertEqual(len(sleeps), 2)
        with patch.object(sources.os, 'replace', side_effect=denied):
            with self.assertRaises(PermissionError):sources._rename(Path('a'), Path('b'), attempts=3, sleep=lambda _: None)

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.local = self.root / 'LocalAppData'
        self.env = {'LOCALAPPDATA': str(self.local), 'APPDATA': str(self.root / 'Roaming')}
        self.state = self.root / 'ProjectMandyState'
        self.data = self.state / 'game-data'
        self.data.mkdir(parents=True)
        self.idle_calls = 0

    def idle(self):
        self.idle_calls += 1

    def discover(self, **extra):
        extra.setdefault('roots', [])
        return sources.discover(self.data / sources.TITLE, environ=self.env, state_roots=(self.state,),
                                savegarage=False, **extra)

    def test_discovers_fork_kinds_and_skips_current_profile(self):
        old = time.time() - 86400
        make_profile(self.local / 'larp' / 'data', mtime=old)
        make_profile(self.local / 'darner' / 'data', ('SARC0001', 'SARC0002'), mtime=old)
        make_profile(self.local / 'victory' / 'data', mtime=old)
        make_profile(self.local / 'vodka-launcher' / 'profiles' / 'data', mtime=old)
        make_profile(self.data)
        found = self.discover()
        kinds = {Path(row['path']).relative_to(self.root).parts[1]: row['kind'] for row in found['sources']}
        self.assertEqual(kinds, {'larp': 'larp', 'darner': 'darner', 'victory': 'victory', 'vodka-launcher': 'vodka'})
        self.assertNotIn(str(self.data / sources.TITLE), [row['path'] for row in found['sources']])
        self.assertEqual(found['current']['slots'], 1)
        darner = next(row for row in found['sources'] if row['kind'] == 'darner')
        self.assertEqual((darner['slots'], darner['files'], darner['valid']), (2, 7, True))
        self.assertFalse(found['live_save_modified'])

    def test_nearest_runtime_overrides_backup_folder(self):
        self.assertEqual(sources.classify(r'E:\ProjectMandy\Games\Larp\bin'), 'larp')
        self.assertEqual(sources.classify('D:/Vodka/backups/ProjectMandy/state/game-data'), 'projectmandy')
        self.assertEqual(sources.classify('E:/ProjectMandy/Darner-Larp/data'), 'darner')
        self.assertEqual(sources.classify('E:/Other/bin', 'larp'), 'larp')

    def test_executable_scan_finds_packaged_larp_vodka_and_old_portable(self):
        installs = self.root / 'Games'
        (installs / 'Larp' / 'bin').mkdir(parents=True)
        (installs / 'Larp' / 'bin' / 'larp.exe').write_bytes(b'invented')
        make_profile(installs / 'Larp' / 'data')
        (installs / 'Vodka').mkdir()
        (installs / 'Vodka' / 'vodka.exe').write_bytes(b'invented')
        make_profile(installs / 'Vodka' / 'data')
        old = installs / 'OldMandy'
        (old / 'Data').mkdir(parents=True)
        (old / 'ProjectMandy.exe').write_bytes(b'invented')
        (old / 'Data' / 'portable-manifest.json').write_text('{}')
        (old / 'Data' / 'portable-settings.json').write_text(json.dumps({'state_root': '../mystate'}))
        make_profile(old / 'mystate' / 'game-data')
        found = self.discover(roots=[(installs, 3)])
        kinds = sorted(row['kind'] for row in found['sources'])
        self.assertEqual(kinds, ['larp', 'projectmandy', 'vodka'])
        self.assertFalse(self.discover(scan=False, roots=[(installs, 3)])['sources'])

    def test_executable_scan_finds_renamed_portable_by_launcher_or_runtime(self):
        installs = self.root / 'Games'
        package = installs / 'NewMandy'
        (package / 'Data' / 'app' / 'bin').mkdir(parents=True)
        (package / 'Data' / 'portable-manifest.json').write_text('{}')
        (package / 'Data' / 'portable-settings.json').write_text(json.dumps({'state_root': '../../newstate'}))
        make_profile(installs / 'newstate' / 'game-data')
        runtime = package / 'Data' / 'app' / 'bin' / 'ProjectMandy.exe'
        runtime.write_bytes(b'invented')
        expected = (installs / 'newstate' / 'game-data').resolve()
        rows = sources.runtime_roots(runtime, sources.EXECUTABLES['projectmandy.exe'])
        self.assertIn(expected, [Path(path).resolve() for path, _, _ in rows])
        launcher = package / 'ProjectMandy_Launcher.exe'
        launcher.write_bytes(b'invented')
        rows = sources.runtime_roots(launcher, sources.EXECUTABLES['projectmandy_launcher.exe'])
        self.assertIn(expected, [Path(path).resolve() for path, _, _ in rows])
        runtime.unlink()
        found = self.discover(roots=[(installs, 3)])
        self.assertEqual([row['kind'] for row in found['sources']], ['projectmandy'])

    @unittest.skipUnless(os.name == 'nt', 'Windows junctions')
    def test_scan_and_copy_skip_junctions(self):
        real = self.root / 'Elsewhere'
        (real / 'Larp').mkdir(parents=True)
        (real / 'Larp' / 'larp.exe').write_bytes(b'invented')
        make_profile(real / 'Larp' / 'data')
        scan = self.root / 'Scan'
        scan.mkdir()
        subprocess.run(['cmd', '/c', 'mklink', '/J', str(scan / 'Linked'), str(real)], check=True, capture_output=True)
        self.assertFalse(self.discover(roots=[(scan, 3)])['sources'])
        profile = make_profile(self.local / 'larp' / 'data')
        subprocess.run(['cmd', '/c', 'mklink', '/J', str(profile / 'saves' / 'escape'), str(real)], check=True, capture_output=True)
        row = sources.describe(profile, 'larp')
        self.assertFalse(row['valid'])
        self.assertIn('links', row['reason'])
        with self.assertRaises(sources.SaveSourceError):
            sources.import_profile(profile, self.data, self.state, idle=self.idle)

    def test_nested_profile_is_separate_and_incomplete_profiles_are_not_importable(self):
        outer = self.local / 'victory' / 'data'
        make_profile(outer / sources.TITLE, ('SARC0003',))
        make_profile(self.local / 'darner' / 'data', storage=False)
        rows = {row['path']: row for row in self.discover()['sources']}
        nested = rows[str(outer / sources.TITLE / sources.TITLE)]
        self.assertTrue(nested['nested'] and nested['importable'])
        darner = rows[str(self.local / 'darner' / 'data' / sources.TITLE)]
        self.assertFalse(darner['importable'])
        self.assertIn('storage', darner['reason'])

    def test_newest_complete_source_is_the_automatic_candidate(self):
        make_profile(self.local / 'larp' / 'data', mtime=time.time() - 3600)
        make_profile(self.local / 'darner' / 'data', mtime=time.time() - 7200)
        make_profile(self.local / 'victory' / 'data', mtime=time.time(), storage=False)
        found = self.discover()
        self.assertEqual(found['auto_candidate'], str(self.local / 'larp' / 'data' / sources.TITLE))

    def test_auto_pickup_imports_only_into_an_empty_profile(self):
        source = make_profile(self.local / 'larp' / 'data', ('SARC0001', 'SARC0015'))
        messages = []
        result = sources.auto_pickup(self.data, self.state, environ=self.env, log=messages.append, idle=self.idle, roots=[])
        self.assertEqual(result['action'], 'imported')
        target = self.data / sources.TITLE
        # Only saves/ and storage/ are copied; the source's settings.ini stays with the source.
        self.assertEqual(sorted(p.relative_to(target).as_posix() for p in target.rglob('*') if p.is_file()),
                         sorted(p.relative_to(source).as_posix() for p in source.rglob('*')
                                if p.is_file() and p.name != 'settings.ini'))
        self.assertTrue(Path(result['receipt']).is_relative_to(self.state / 'save-imports'))
        receipt = json.loads(Path(result['receipt']).read_text())
        self.assertTrue(receipt['automatic'])
        self.assertEqual(receipt['source'], str(source))
        self.assertTrue(any('copying LARP saves' in m for m in messages))
        self.assertTrue((source / 'saves').is_dir())
        newer = make_profile(self.local / 'darner' / 'data', mtime=time.time() + 3600)
        before = sorted(p.read_bytes() for p in (target / 'saves').rglob('*') if p.is_file())
        messages.clear()
        kept = sources.auto_pickup(self.data, self.state, environ=self.env, log=messages.append, idle=self.idle, roots=[])
        self.assertEqual(kept['action'], 'kept')
        self.assertEqual(kept['newer'], [str(newer)])
        self.assertTrue(any('newer saves exist in Darner' in m for m in messages))
        self.assertEqual(before, sorted(p.read_bytes() for p in (target / 'saves').rglob('*') if p.is_file()))

    def test_auto_pickup_never_imports_savegarage_and_respects_switches(self):
        garage = dict(path='C:/invented/SARC0001', kind='savegarage', importable=False)
        with patch.object(sources, '_savegarage', return_value=[garage]):
            messages = []
            result = sources.auto_pickup(self.data, self.state, environ=self.env, log=messages.append, idle=self.idle, roots=[])
        self.assertEqual(result['action'], 'none')
        self.assertTrue(any('Save Garage' in m for m in messages))
        make_profile(self.local / 'larp' / 'data')
        self.assertEqual(sources.auto_pickup(self.data, self.state, environ=dict(self.env, PROJECTMANDY_SAVE_PICKUP='0'),
                                             idle=self.idle, roots=[])['action'], 'disabled')
        self.assertEqual(sources.auto_pickup(self.data, self.state, environ=self.env, enabled=False, idle=self.idle, roots=[])['action'], 'disabled')
        self.assertFalse((self.data / sources.TITLE / 'saves').exists())

    def test_import_backs_up_whole_folders_and_never_merges_slots(self):
        source = make_profile(self.local / 'larp' / 'data', ('SARC0001',), payload=b'incoming')
        target = make_profile(self.data, ('SARC0001', 'SARC0009'), payload=b'existing')
        result = sources.import_profile(source, self.data, self.state, idle=self.idle)
        slots = sorted(p.name.split('~')[0] for p in (target / 'saves').rglob('SARC*'))
        self.assertEqual(slots, ['SARC0001'])
        self.assertEqual((next((target / 'saves').rglob('v1')) / '0').read_bytes(), b'incoming0')
        backup = Path(result['backup'])
        self.assertTrue(backup.is_relative_to(self.state / 'save-backups'))
        self.assertEqual(sorted(p.name.split('~')[0] for p in (backup / 'saves').rglob('SARC*')), ['SARC0001', 'SARC0009'])
        record = json.loads((backup / 'backup.json').read_text())
        self.assertEqual(record['moved'], ['saves', 'storage'])
        self.assertEqual(result['files'], 4)
        self.assertEqual(len(result['tree_sha256']), 64)
        self.assertEqual((target / 'settings.ini').read_text(), '[invented]\n')
        self.assertFalse(list(target.glob('.projectmandy-*')))
        self.assertGreaterEqual(self.idle_calls, 2)

    def test_backup_on_another_volume_is_a_verified_copy(self):
        import errno
        source = make_profile(self.local / 'larp' / 'data', payload=b'incoming')
        target = make_profile(self.data, ('SARC0009',), payload=b'existing')
        real = os.replace

        def replace(a, b):
            if 'save-backups' in str(b) and Path(b).name in ('saves', 'storage'):
                raise OSError(errno.EXDEV, 'invented cross-device rename')
            return real(a, b)
        with patch.object(sources.os, 'replace', side_effect=replace):
            result = sources.import_profile(source, self.data, self.state, idle=self.idle)
        backup = Path(result['backup'])
        self.assertEqual((next((backup / 'saves').rglob('v1')) / '0').read_bytes(), b'existing0')
        self.assertEqual((next((target / 'saves').rglob('v1')) / '0').read_bytes(), b'incoming0')

    def test_import_refuses_running_game_same_profile_and_failed_verification(self):
        source = make_profile(self.local / 'larp' / 'data')
        existing = make_profile(self.data, payload=b'existing')

        def busy():
            raise sources.SaveSourceError('Close every running game/preloader')
        with self.assertRaisesRegex(ValueError, 'Close every'):
            sources.import_profile(source, self.data, self.state, idle=busy)
        with self.assertRaisesRegex(ValueError, 'already this'):
            sources.import_profile(existing, self.data, self.state, idle=self.idle)
        real = sources._hash
        with patch.object(sources, '_hash', side_effect=lambda path: '0' * 64 if path.name == '0' else real(path)):
            with self.assertRaisesRegex(ValueError, 'SHA-256'):
                sources.import_profile(source, self.data, self.state, idle=self.idle)
        self.assertEqual((next((existing / 'saves').rglob('v1')) / '0').read_bytes(), b'existing0')
        self.assertFalse(list(existing.glob('.projectmandy-*')))
        self.assertFalse((self.state / 'save-backups').exists())

    def test_rollback_restores_backup_and_disables_auto_pickup(self):
        source = make_profile(self.local / 'larp' / 'data', payload=b'incoming')
        target = make_profile(self.data, ('SARC0009',), payload=b'existing')
        imported = sources.import_profile(source, self.data, self.state, idle=self.idle)
        restored = sources.rollback(imported['backup'], self.data, self.state, idle=self.idle)
        self.assertEqual([p.name.split('~')[0] for p in (target / 'saves').rglob('SARC*')], ['SARC0009'])
        self.assertEqual((next((target / 'saves').rglob('v1')) / '0').read_bytes(), b'existing0')
        self.assertTrue((Path(imported['backup']) / 'saves').is_dir())
        self.assertTrue((Path(restored['backup']) / 'saves').is_dir())
        self.assertTrue((self.state / 'save-imports' / sources.DISABLED).is_file())
        sources.rollback(restored['backup'], self.data, self.state, idle=self.idle)
        (self.data / sources.TITLE / 'saves').rename(self.root / 'aside-saves')
        (self.data / sources.TITLE / 'storage').rename(self.root / 'aside-storage')
        self.assertEqual(sources.auto_pickup(self.data, self.state, environ=self.env, log=lambda m: None,
                                             idle=self.idle, roots=[])['action'], 'disabled-after-rollback')
        other = self.root / 'other-data'
        other.mkdir()
        with self.assertRaisesRegex(ValueError, 'different profile'):
            sources.rollback(imported['backup'], other, self.state, idle=self.idle)

    def test_rollback_of_import_into_empty_profile_empties_it_again(self):
        make_profile(self.local / 'larp' / 'data')
        imported = sources.import_profile(self.local / 'larp' / 'data', self.data, self.state, idle=self.idle)
        self.assertEqual(json.loads((Path(imported['backup']) / 'backup.json').read_text())['moved'], [])
        sources.rollback(imported['backup'], self.data, self.state, idle=self.idle)
        self.assertFalse((self.data / sources.TITLE / 'saves').exists())

    def test_portable_preparation_hook_honours_setting_and_never_blocks_launch(self):
        import contextlib
        import io
        import portable_launch
        with patch.dict(os.environ, {'PROJECTMANDY_SAVE_PICKUP': ''}):
            self.assertEqual(portable_launch.save_pickup(self.data, self.state, None, {'auto_import_saves': False})['action'], 'disabled')
            self.assertEqual(portable_launch.save_pickup(self.data, self.state, None, {'disposable_data': True})['action'], 'disabled')
        with patch.object(sources, 'auto_pickup', side_effect=RuntimeError('invented failure')), contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(portable_launch.save_pickup(self.data, self.state, None, {})['action'], 'error')
        self.assertIn('invented failure', err.getvalue())

    def test_cli_discover_and_import_with_explicit_destination(self):
        source = make_profile(self.local / 'larp' / 'data')
        script = str(Path(sources.__file__))
        env = dict(os.environ, **self.env, USERPROFILE=str(self.root / 'home'), PROJECTMANDY_DATA_DIR='', PROJECTMANDY_PRIVATE_DIR='')
        reply = subprocess.run([sys.executable, '-B', script, '--data', str(self.data), '--state', str(self.state),
                                'discover', '--quick', '--folder', str(source.parent), '--json'],
                               capture_output=True, text=True, env=env, timeout=60)
        value = json.loads(reply.stdout)
        self.assertTrue(value['ok'], value)
        self.assertEqual(value['sources'][0]['path'], str(source))
        self.assertEqual(value['sources'][0]['origin'], 'Chosen folder')
        with patch.object(sources, 'ensure_idle', self.idle):
            import contextlib
            import io
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                code = sources.main(['--data', str(self.data), '--state', str(self.state), 'import', '--source', str(source), '--json'])
        self.assertEqual(code, 0, output.getvalue())


if __name__ == '__main__':
    unittest.main()
