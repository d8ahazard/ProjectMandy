"""Invented filesystem fixtures for the portable writable-state boundary."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pm_runtime


class PortableStatePaths(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base=Path(self.temp.name).resolve()
        self.data=self.base/'Data';self.data.mkdir()
        (self.base/'ProjectMandy_Launcher.exe').write_bytes(b'authored synthetic file')
        self.manifest=self.data/'portable-manifest.json'
        self.manifest.write_text(json.dumps({'schema':'ProjectMandy.PrivatePortable','version':2}),encoding='utf-8')
        self.env=patch.dict(os.environ,{'PROJECTMANDY_PORTABLE_ROOT':str(self.data)})
        self.env.start();self.addCleanup(self.env.stop)
        self.repo=patch.object(pm_runtime,'REPO',self.data)
        self.repo.start();self.addCleanup(self.repo.stop)

    def test_legacy_internal_state_is_rejected_with_other_payloads(self):
        for p in (self.data/'state',self.data/'state/cache/shaders',self.data/'state/sessions/one'):
            with self.assertRaises(ValueError):pm_runtime.private_path(p)

    def test_outer_executable_and_sibling_catalog_paths_stay_protected(self):
        for p in (self.base,self.base/'ProjectMandy_Launcher.exe',self.base/'private.json',self.base/'state/catalog-index'):
            with self.assertRaises(ValueError):pm_runtime.private_path(p)

    def test_payloads_and_setup_inputs_stay_protected(self):
        for p in (self.data,self.data/'tools/x.py',self.data/'app/bin/ProjectMandy.exe',self.data/'setup/native.json'):
            with self.assertRaises(ValueError):pm_runtime.private_path(p)

    def test_old_or_missing_manifest_cannot_enable_exception(self):
        for version in (1,3):
            self.manifest.write_text(json.dumps({'schema':'ProjectMandy.PrivatePortable','version':version}),encoding='utf-8')
            with self.assertRaises(ValueError):pm_runtime.private_path(self.data/'state/cache')
        self.manifest.unlink()
        with self.assertRaises(ValueError):pm_runtime.private_path(self.data/'state/cache')

    def test_malformed_manifest_is_not_authority(self):
        self.manifest.write_text('{broken',encoding='utf-8')
        with self.assertRaises(ValueError):pm_runtime.private_path(self.data/'state/cache')

    def test_top_level_app_is_required(self):
        (self.base/'ProjectMandy_Launcher.exe').unlink()
        with self.assertRaises(ValueError):pm_runtime.private_path(self.data/'state/cache')

    def test_environment_cannot_exempt_the_real_source_checkout(self):
        with patch.object(pm_runtime,'REPO',Path(__file__).resolve().parents[1]):
            with self.assertRaises(ValueError):pm_runtime.private_path(pm_runtime.REPO/'state')

    def test_state_named_sibling_does_not_pass_prefix_check(self):
        with self.assertRaises(ValueError):pm_runtime.private_path(self.data/'state-escape/cache')

    def test_other_output_locations_keep_existing_behavior(self):
        outside=self.base.parent/(self.base.name+'-external')
        self.assertEqual(pm_runtime.private_path(outside),outside)


if __name__=='__main__':unittest.main()
