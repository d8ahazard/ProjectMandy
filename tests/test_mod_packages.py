"""Synthetic package security, lifecycle and creator-CLI checks. No game inputs."""
from pathlib import Path
from contextlib import redirect_stdout
import importlib.util
import io
import json
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'python'))
from projectmandy_packages import PackageError, PackageStore, build_package, inspect_package
from projectmandy_packages import archive, store
from projectmandy_packages.manifest import MANIFEST, manifest_schema


class PackageTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.manager = PackageStore(self.root / 'state')

    def project(self, name='example.hello', version='1.0.0', dependencies=None):
        folder = self.root / (name + '-' + version)
        folder.mkdir()
        spec = {'schemaVersion': 1, 'id': name, 'name': 'Original synthetic package',
                'version': version, 'license': 'MIT', 'sdk': '0.1.0', 'runtime': 'recipe-v1',
                'entry': 'recipe.json', 'capabilities': ['world.snapshot'],
                'contexts': ['simulator'], 'dependencies': dependencies or {},
                'description': 'Synthetic test package; contains no game data.',
                'include': ['recipe.json', 'README.md']}
        recipe = {'schemaVersion': 1, 'sdk': '0.1.0', 'id': name, 'steps': [
            {'id': 'observe', 'capability': 'world.snapshot', 'arguments': {}}]}
        (folder / 'mandy.project.json').write_text(json.dumps(spec))
        (folder / 'recipe.json').write_text(json.dumps(recipe))
        (folder / 'README.md').write_text('# Original synthetic fixture\n')
        return folder

    def package(self, name='example.hello', version='1.0.0', dependencies=None):
        project = self.project(name, version, dependencies)
        destination = self.root / (name + '-' + version + '.zip')
        build_package(project, destination)
        return destination

    def malformed_zip(self, entries):
        out = io.BytesIO()
        with zipfile.ZipFile(out, 'w', compression=zipfile.ZIP_DEFLATED) as z:
            for name, data, mode in entries:
                info = zipfile.ZipInfo(name)
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = mode << 16
                z.writestr(info, data)
        path = self.root / 'unsafe.zip'
        path.write_bytes(out.getvalue())
        return path

    def entries(self, package):
        with zipfile.ZipFile(package) as z:
            return [(n, z.read(n), stat.S_IFREG | 0o644) for n in z.namelist()]

    def enable(self, name='example.hello', version='1.0.0'):
        return self.manager.enable(name, version, context='simulator', approvals=['world.read'])

    def test_build_is_deterministic_and_never_changes_source(self):
        folder = self.project()
        before = {p.name: p.read_bytes() for p in folder.iterdir()}
        first, second = self.root / 'first.zip', self.root / 'second.zip'
        a = build_package(folder, first); b = build_package(folder, second)
        self.assertEqual(first.read_bytes(), second.read_bytes())
        self.assertEqual(a['archive_sha256'], b['archive_sha256'])
        self.assertEqual(before, {p.name: p.read_bytes() for p in folder.iterdir()})
        self.assertFalse(inspect_package(first)['executed'])

    def test_archive_output_never_overwrites_existing_file_or_project(self):
        folder = self.project(); output = self.root / 'keep.zip'; output.write_bytes(b'keep')
        for destination in (output, folder / 'nested.zip'):
            with self.assertRaises(PackageError): build_package(folder, destination)
        self.assertEqual(output.read_bytes(), b'keep')

    def test_install_is_inert_disabled_and_integrity_bound(self):
        package = self.package()
        with patch('projectmandy_sdk.run_recipe', side_effect=AssertionError('must not execute')):
            result = self.manager.install(package)
        self.assertEqual(result['state'], 'installed-disabled')
        self.assertFalse(result['executed'])
        with self.assertRaisesRegex(PackageError, 'disabled'): self.manager.load_enabled('example.hello', context='simulator')
        self.enable()
        loaded = self.manager.load_enabled('example.hello', context='simulator')
        self.assertEqual(loaded['recipe']['id'], 'example.hello')
        self.assertEqual(loaded['permissions'], ['world.read'])

    def test_permission_context_and_sdk_mismatch_refuse(self):
        self.manager.install(self.package())
        for context, scopes in [('simulator', []), ('simulator', ['world.read', 'ui.panel']), ('local-story', ['world.read'])]:
            with self.assertRaises(PackageError):
                self.manager.enable('example.hello', '1.0.0', context=context, approvals=scopes)
        spec = json.loads((self.project('example.future') / 'mandy.project.json').read_text())
        spec['sdk'] = '99.0.0'
        (self.root / 'example.future-1.0.0/mandy.project.json').write_text(json.dumps(spec))
        with self.assertRaisesRegex(PackageError, 'SDK'): build_package(self.root / 'example.future-1.0.0', self.root / 'future.zip')

    def test_version_upgrade_rollback_and_user_data_are_preserved(self):
        self.manager.install(self.package()); self.enable()
        self.manager.install(self.package(version='1.1.0')); self.enable(version='1.1.0')
        data = self.manager.storage_path('example.hello'); (data / 'user.txt').write_text('personal setting')
        self.manager.rollback('example.hello')
        self.assertEqual(self.manager.listing()[0]['active'], '1.0.0')
        self.manager.disable('example.hello')
        self.assertEqual(self.manager.listing()[0]['active'], None)
        self.assertEqual((data / 'user.txt').read_text(), 'personal setting')
        self.assertTrue((self.root / 'state/packages/example.hello/1.1.0/recipe.json').is_file())

    def test_same_version_different_content_is_not_replaced(self):
        package = self.package(); self.manager.install(package)
        project = self.root / 'example.hello-1.0.0'
        (project / 'README.md').write_text('different content')
        other = self.root / 'different.zip'; build_package(project, other)
        with self.assertRaisesRegex(PackageError, 'different content'): self.manager.install(other)
        self.assertEqual(self.manager.install(package)['state'], 'already-installed')

    def test_changed_installed_content_and_manifest_cannot_run(self):
        self.manager.install(self.package()); self.enable()
        folder = self.root / 'state/packages/example.hello/1.0.0'
        (folder / 'README.md').write_text('tampered')
        with self.assertRaisesRegex(PackageError, 'integrity'): self.manager.load_enabled('example.hello', context='simulator')
        (folder / MANIFEST).write_text('{}')
        with self.assertRaisesRegex(PackageError, 'manifest was changed'): self.manager.load_enabled('example.hello', context='simulator')

    def test_missing_dependency_is_not_downloaded_or_enabled(self):
        self.manager.install(self.package(dependencies={'example.dependency': '1.0.0'}))
        with self.assertRaisesRegex(PackageError, 'dependency'): self.enable()
        self.assertIsNone(self.manager.listing()[0]['active'])

    def test_dependency_version_cannot_be_disabled_or_changed_under_a_user(self):
        self.manager.install(self.package('example.base')); self.enable('example.base')
        self.manager.install(self.package('example.consumer', dependencies={'example.base': '1.0.0'})); self.enable('example.consumer')
        with self.assertRaisesRegex(PackageError, 'dependent'): self.manager.disable('example.base')
        self.manager.install(self.package('example.base', '1.1.0'))
        with self.assertRaisesRegex(PackageError, 'dependent'): self.enable('example.base', '1.1.0')
        self.assertEqual(next(r for r in self.manager.listing() if r['id'] == 'example.base')['active'], '1.0.0')

    def test_dependency_cycle_is_explicit(self):
        self.manager.install(self.package('example.alpha', dependencies={'example.beta': '1.0.0'}))
        self.manager.install(self.package('example.beta', dependencies={'example.alpha': '1.0.0'}))
        # Model a corrupt/pre-existing active profile and verify read-side conformance.
        state = self.manager._state()
        for row in state['packages'].values():
            row['active'] = '1.0.0'; row['versions']['1.0.0'].update(context='simulator', permissions=['world.read'])
        self.manager.state_path.write_text(json.dumps(state))
        with self.assertRaisesRegex(PackageError, 'cycle'): self.manager.load_enabled('example.alpha', context='simulator')

    def test_interrupted_state_commit_is_reported_and_same_archive_can_reconcile(self):
        package = self.package()
        with patch.object(store, '_replace_json', side_effect=OSError('synthetic storage failure')):
            with self.assertRaises(OSError): self.manager.install(package)
        self.assertEqual(self.manager.recovery_status()[0]['state'], 'unregistered-version')
        self.assertEqual(self.manager.install(package)['state'], 'installed-disabled')
        self.assertEqual(self.manager.recovery_status(), [])

    def test_busy_store_refuses_without_mutation(self):
        package = self.package()
        with self.manager._locked():
            with self.assertRaisesRegex(PackageError, 'busy'):
                PackageStore(self.root / 'state').install(package)
        self.assertEqual(self.manager.listing(), [])

    def test_unsafe_zip_paths_and_symlinks_refuse_before_install(self):
        for name, mode in [('../outside.json', stat.S_IFREG), ('a\\b.json', stat.S_IFREG),
                           ('/outside.json', stat.S_IFREG), ('AUX.json', stat.S_IFREG),
                           ('a./file.json', stat.S_IFREG), ('link.json', stat.S_IFLNK)]:
            with self.subTest(name=name):
                bad = self.malformed_zip([(name, b'{}', mode | 0o644)])
                with self.assertRaises(PackageError): self.manager.install(bad)
        self.assertFalse(self.manager.state_path.exists())

    def test_case_collision_duplicate_and_file_parent_refuse(self):
        package = self.package(); entries = self.entries(package)
        for extras in [[('RECIPE.JSON', b'{}', stat.S_IFREG)],
                       [('recipe.json', b'{}', stat.S_IFREG)],
                       [('folder.md/child.json', b'{}', stat.S_IFREG), ('folder.md', b'hi', stat.S_IFREG)]]:
            with self.subTest(extras=extras):
                with self.assertRaises(PackageError): inspect_package(self.malformed_zip(entries + extras))

    def test_case_aliased_directories_are_rejected_at_build_time(self):
        folder = self.project(); (folder / 'Words').mkdir()
        (folder / 'Words/one.md').write_text('one')
        spec = json.loads((folder / 'mandy.project.json').read_text())
        spec['include'] += ['Words/one.md', 'words/two.md']
        # Validate manifest structure directly, independent of case sensitivity of host FS.
        from projectmandy_packages.manifest import validate_manifest
        spec.pop('include'); spec['files'] = {n: {'bytes': 2, 'sha256': '0' * 64} for n in ['recipe.json', 'Words/one.md', 'words/two.md']}
        with self.assertRaisesRegex(PackageError, 'case'): validate_manifest(spec)

    def test_expansion_budget_binary_unknown_fields_and_executable_content_refuse(self):
        entries = [('oversized.json', b' ' * ((1 << 20) + 1), stat.S_IFREG)]
        with self.assertRaises(PackageError): inspect_package(self.malformed_zip(entries))
        entries = [('code.py', b'print(1)', stat.S_IFREG)]
        with self.assertRaises(PackageError): inspect_package(self.malformed_zip(entries))
        folder = self.project(); spec = json.loads((folder / 'mandy.project.json').read_text())
        spec['runtime'] = 'python'; (folder / 'mandy.project.json').write_text(json.dumps(spec))
        with self.assertRaises(PackageError): build_package(folder, self.root / 'bad.zip')

    def test_hash_mismatch_duplicate_json_and_unlisted_members_refuse(self):
        package = self.package(); entries = self.entries(package)
        for transformed in [
            [(n, b'changed' if n == 'README.md' else data, mode) for n, data, mode in entries],
            [(n, b'{"schemaVersion":1,"schemaVersion":1}' if n == MANIFEST else data, mode) for n, data, mode in entries],
            entries + [('extra.md', b'not listed', stat.S_IFREG)]]:
            with self.assertRaises(PackageError): inspect_package(self.malformed_zip(transformed))

    def test_recipe_declaration_must_match_actual_actions(self):
        folder = self.project(); recipe = json.loads((folder / 'recipe.json').read_text())
        recipe['steps'][0]['capability'] = 'scene.clear'
        (folder / 'recipe.json').write_text(json.dumps(recipe))
        with self.assertRaisesRegex(PackageError, 'capabilities'): build_package(folder, self.root / 'mismatch.zip')

    def test_source_and_game_storage_roots_are_refused(self):
        with self.assertRaisesRegex(PackageError, 'source'): PackageStore(ROOT / 'generated-state')
        game = self.root / 'game'; game.mkdir(); (game / 'game_scarlett_master.exe').write_bytes(b'synthetic marker only')
        with self.assertRaisesRegex(PackageError, 'installed game'): PackageStore(game / 'state')

    def test_schema_is_generated_for_exact_supported_version(self):
        schema = manifest_schema()
        self.assertFalse(schema['additionalProperties'])
        self.assertEqual(schema['properties']['sdk'], {'const': '0.1.0'})
        self.assertEqual(schema['properties']['runtime'], {'const': 'recipe-v1'})

    def test_cli_starter_preview_execute_and_pack(self):
        command = [sys.executable, '-B', str(ROOT / 'tools/mandy.py')]
        for args in [['demo'], ['demo', '--execute'], ['schema'],
                     ['package', 'build', str(ROOT / 'examples/creator-starter'), '--output', str(self.root / 'starter.zip')]]:
            result = subprocess.run(command + args, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertTrue(json.loads(result.stdout)['ok'])
        report = json.loads(subprocess.check_output(command + ['demo', '--execute'], text=True))
        self.assertFalse(report['result']['game_accessed'])
        self.assertEqual(report['result']['host'], 'simulator')

    def test_cli_installed_package_lifecycle_uses_approved_sdk(self):
        command = [sys.executable, '-B', str(ROOT / 'tools/mandy.py'), 'package']
        package = self.package()
        root = str(self.root / 'cli-store')
        actions = [['install', str(package), '--root', root],
                   ['enable', 'example.hello', '--version', '1.0.0', '--context', 'simulator', '--approve', 'world.read', '--root', root],
                   ['run', 'example.hello', '--execute', '--root', root],
                   ['disable', 'example.hello', '--root', root],
                   ['rollback', 'example.hello', '--root', root]]
        for args in actions:
            reply = subprocess.run(command + args, capture_output=True, text=True)
            self.assertEqual(reply.returncode, 0, reply.stdout + reply.stderr)
            self.assertTrue(json.loads(reply.stdout)['ok'])
        self.assertEqual(PackageStore(root).listing()[0]['active'], '1.0.0')

    def test_cli_refusal_is_structured_without_traceback(self):
        path = self.root / 'bad.json'; path.write_text('{"not":"a recipe"}')
        reply = subprocess.run([sys.executable, '-B', str(ROOT / 'tools/mandy.py'), 'recipe', 'run', str(path), '--execute'],
                               capture_output=True, text=True)
        self.assertEqual(reply.returncode, 2)
        self.assertFalse(json.loads(reply.stdout)['ok'])
        self.assertEqual(reply.stderr, '')

    def test_cli_completed_effect_requires_an_explicit_clean_close_acknowledgement(self):
        spec = importlib.util.spec_from_file_location('creator_cli_cleanup_test', ROOT / 'tools/mandy.py')
        cli = importlib.util.module_from_spec(spec); spec.loader.exec_module(cli)
        for cleanup in (None, {}, {'closed': False, 'cleanup': 'uncertain'}, {'closed': True},
                        {'closed': True, 'cleanup': 'pending'}, {'closed': True, 'cleanup': 'uncertain'}):
            with self.subTest(cleanup=cleanup):
                report = {'execution': {'state': 'completed'}}
                if cleanup is not None: report['cleanup'] = cleanup
                with patch.object(cli, '_execute', return_value=report), redirect_stdout(io.StringIO()):
                    self.assertEqual(cli.main(['demo', '--execute']), 3)
        for cleanup in ('complete', 'not-required'):
            report = {'execution': {'state': 'completed'}, 'cleanup': {'closed': True, 'cleanup': cleanup}}
            with patch.object(cli, '_execute', return_value=report), redirect_stdout(io.StringIO()):
                self.assertEqual(cli.main(['demo', '--execute']), 0)


if __name__ == '__main__': unittest.main()
