"""Invented environments only; no user folders or process access."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_paths import private_root, save_engine


class SharedStorageRoot(unittest.TestCase):
    def test_public_override_wins_over_legacy(self):
        env={'PROJECTMANDY_DATA_DIR':'chosen-data','PROJECTMANDY_PRIVATE_DIR':'old-data','LOCALAPPDATA':'local'}
        self.assertEqual(private_root(env),Path('chosen-data'))
        self.assertEqual(save_engine(env),Path('chosen-data/deps/save-engine'))

    def test_legacy_override_remains_compatible(self):
        self.assertEqual(private_root({'PROJECTMANDY_PRIVATE_DIR':'old-data'}),Path('old-data'))

    def test_default_is_one_local_appdata_folder(self):
        self.assertEqual(private_root({'LOCALAPPDATA':'local'}),Path('local/ProjectMandy'))

    def test_blank_public_override_uses_legacy(self):
        self.assertEqual(private_root({'PROJECTMANDY_DATA_DIR':'','PROJECTMANDY_PRIVATE_DIR':'old-data'}),Path('old-data'))


if __name__=='__main__':unittest.main()
