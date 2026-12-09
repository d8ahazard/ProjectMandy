"""Cache migration must not leak monolithic library retention into gameplay."""
import importlib.util
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('preload_profile_bridge',ROOT/'runtime/apps/victory/src/launcher/profile_bridge.py')
bridge=importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)
SEED='PROJECTMANDY_PSO_BLOB_SEED_LIBRARY'

class CacheEnvironmentTests(unittest.TestCase):
    def test_preload_seeds_existing_library_and_gameplay_does_not(self):
        native={'PROJECTMANDY_PSO_BLOBS':'1','PROJECTMANDY_PSO_KEEP_USED':'1',SEED:'1','VICTORY_CACHE_DIR':'E:/private/cache'}
        inherited={SEED:'1','LARP_CACHE_DIR':'E:/other/cache','VICTORY_DLSS_MODE':'wrong','PATH':'kept'}
        preload=bridge.preload_environment(native,inherited)
        gameplay=bridge.profile_environment(native,inherited)
        self.assertEqual(preload[SEED],'1')
        self.assertEqual(preload['PROJECTMANDY_PROFILE_PRELOAD'],'1')
        self.assertEqual(preload['PROJECTMANDY_PSO_KEEP_USED'],'0')
        self.assertEqual(gameplay['PROJECTMANDY_PSO_KEEP_USED'],'1')
        self.assertNotIn(SEED,gameplay)
        self.assertEqual(gameplay['PROJECTMANDY_PSO_BLOBS'],'1')
        self.assertEqual(gameplay['VICTORY_CACHE_DIR'],preload['VICTORY_CACHE_DIR'])
        self.assertNotIn('LARP_CACHE_DIR',gameplay)
        self.assertNotIn('VICTORY_DLSS_MODE',gameplay)
        self.assertEqual(gameplay['PATH'],'kept')
        self.assertEqual(native[SEED],'1')

    def test_disabled_blob_backend_never_requests_migration(self):
        for value in ('','0','false'):
            with self.subTest(value=value):
                self.assertNotIn(SEED,bridge.preload_environment({'PROJECTMANDY_PSO_BLOBS':value},{SEED:'1'}))

if __name__=='__main__':unittest.main()
