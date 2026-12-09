import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from benchmark_reference import prepare


class BenchmarkReferenceTests(unittest.TestCase):
    def test_optional_reference_does_not_create_files(self):
        self.assertEqual(prepare({}, 'unused'), {'enabled': False})

    def test_exact_bytes_are_frozen_without_starting_travel(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            source = root/'selected.json'
            raw = json.dumps({'schema': 'ProjectMandy.BenchmarkReference', 'version': 1}).encode()
            source.write_bytes(raw)
            destination = root/'session'
            destination.mkdir()
            profile = {'benchmark_reference': str(source), 'benchmark_reference_sha256': hashlib.sha256(raw).hexdigest()}
            receipt = prepare(profile, destination)
            self.assertFalse(receipt['automatic_teleport'])
            self.assertEqual((destination/'benchmark_scene.json').read_bytes(), raw)
            with self.assertRaises(FileExistsError):
                prepare(profile, destination)

    def test_changed_unpinned_oversized_and_wrong_schema_refuse(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            source = root/'selected.json'
            for raw, digest in [(b'{}', None), (b'{}', '0'*64), (b'x'*16385, None),
                                (b'[]', None), (b'{"schema":"other","version":1}', None)]:
                source.write_bytes(raw)
                profile = {'benchmark_reference': str(source), 'benchmark_reference_sha256': digest or hashlib.sha256(raw).hexdigest()}
                with self.assertRaises(ValueError):
                    prepare(profile, root)
                self.assertFalse((root/'benchmark_scene.json').exists())
            with self.assertRaises(ValueError):
                prepare({'benchmark_reference': str(source)}, root)


if __name__ == '__main__':
    unittest.main()
