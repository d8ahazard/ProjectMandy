"""Synthetic source-package boundaries; no title, dependency or Git writes."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

SPEC = importlib.util.spec_from_file_location('package_source', Path(__file__).resolve().parents[1] / 'tools/package_source.py')
package = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(package)


class SourcePackageTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / 'source'
        self.root.mkdir()
        self.names = ['README.md', 'LICENSE', 'NOTICE.txt', 'src/addon.cpp']
        for name, content in [('README.md', '# Synthetic preview\n'), ('LICENSE', 'Synthetic license fixture\n'),
                              ('NOTICE.txt', 'Synthetic notice fixture\n'), ('src/addon.cpp', 'int fixture() { return 1; }\n')]:
            path = self.root / name
            path.parent.mkdir(exist_ok=True)
            path.write_text(content, encoding='utf-8')
        self.output = Path(self.temp.name) / 'packages'

    def make(self, names=None, **kwargs):
        return package.create_package(self.root, self.output, self.names if names is None else names,
                                      source_commit='a' * 40, **kwargs)

    def test_exact_manifest_full_version_and_checksums(self):
        (self.root / 'untracked-runtime.json').write_text('{"private":true}')
        result = self.make(name='ProjectMandy-0.1.0-source-preview')
        archive = Path(result['archive'])
        self.assertEqual(archive.name, 'ProjectMandy-0.1.0-source-preview.zip')
        with zipfile.ZipFile(archive) as zipped:
            prefix = 'ProjectMandy-0.1.0-source-preview/'
            self.assertEqual(set(zipped.namelist()), {prefix + n for n in self.names + ['source-manifest.json']})
            manifest = json.loads(zipped.read(prefix + 'source-manifest.json'))
            for row in manifest['files']:
                raw = zipped.read(prefix + row['path'])
                self.assertEqual(package.sha256(raw), row['sha256'])
                self.assertEqual(len(raw), row['bytes'])
            self.assertFalse(manifest['phase1_release_ready'])
        with self.assertRaises(FileExistsError):
            self.make(name='ProjectMandy-0.1.0-source-preview')

    def test_runtime_media_and_outreach_paths_rejected_before_output(self):
        for name in ['addon/core.dll', 'natives/1794606036.json', 'docs/catalogue.json', 'docs/logs.txt',
                     'private/receipt.txt', 'docs/capture.png', 'marketing/POST_QUEUE.md', 'marketing/TARGETS.md',
                     'marketing/METRICS.md', 'tools/weapon.private.py', '.env', '../outside.py', 'C:/secret.py']:
            with self.subTest(name=name), self.assertRaises(package.PackageError):
                self.make(self.names + [name])
        self.assertFalse(self.output.exists())

    def test_binary_or_secret_masquerading_as_source_rejected(self):
        target = self.root / 'src/addon.cpp'
        target.write_bytes(b'MZ\x00synthetic')
        with self.assertRaises(package.PackageError):
            self.make()
        target.write_text('token = "' + 'ghp_' + 'Z' * 24 + '"')
        with self.assertRaisesRegex(package.PackageError, 'Potential secret'):
            self.make()
        target.write_text('-----BEGIN ' + 'PRIVATE KEY-----')
        with self.assertRaisesRegex(package.PackageError, 'Potential secret'):
            self.make()
        self.assertFalse(self.output.exists())

    def test_duplicates_missing_notices_and_output_inside_source_refused(self):
        for names in [self.names + ['README.md'], [n for n in self.names if n != 'NOTICE.txt']]:
            with self.assertRaises(package.PackageError):
                self.make(names)
        with self.assertRaises(package.PackageError):
            package.create_package(self.root, self.root / 'output', self.names)
        self.assertFalse((self.root / 'output').exists())

    def test_symlink_escape_refused_when_platform_supports_it(self):
        outside = Path(self.temp.name) / 'outside.cpp'
        outside.write_text('int outside_fixture;')
        link = self.root / 'src/linked.cpp'
        try:
            link.symlink_to(outside)
        except OSError:
            self.skipTest('Creating symbolic links is unavailable on this Windows account')
        with self.assertRaises(package.PackageError):
            self.make(self.names + ['src/linked.cpp'])
        self.assertFalse(self.output.exists())

    def test_changed_snapshot_and_external_svg_refused_before_write(self):
        def changed():
            raise package.PackageError('Changed fixture')
        with self.assertRaisesRegex(package.PackageError, 'Changed fixture'):
            self.make(verify_unchanged=changed)
        path = self.root / 'assets/project-mandy-mark.svg'
        path.parent.mkdir()
        path.write_text('<svg><image href="external.png"/></svg>')
        with self.assertRaises(package.PackageError):
            self.make(self.names + ['assets/project-mandy-mark.svg'])
        self.assertFalse(self.output.exists())


if __name__ == '__main__':
    unittest.main()
