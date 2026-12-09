"""Invented environment/defaults only; no game, dependency setup or processes."""
from pathlib import Path
import sys,tempfile,unittest
sys.path[:0]=[str(Path(__file__).resolve().parents[1]/'python'),str(Path(__file__).resolve().parents[1]/'tools')]
from projectmandy_paths import private_root,save_engine
from project_mandy import qualified_game_directory


class DefaultTests(unittest.TestCase):
    def test_one_localappdata_default(self):
        env={'LOCALAPPDATA':str(Path('C:/InventedLocalAppData'))}
        self.assertEqual(private_root(env),Path(env['LOCALAPPDATA'])/'ProjectMandy')
        self.assertEqual(save_engine(env),private_root(env)/'deps/save-engine')
    def test_configured_paths_override_machine_defaults(self):
        env={'LOCALAPPDATA':'C:/InventedLocalAppData','PROJECTMANDY_PRIVATE_DIR':'F:/ChosenPrivate','PROJECT_MANDY_SAVE_ENGINE':'F:/ChosenEngine'}
        self.assertEqual(private_root(env),Path('F:/ChosenPrivate'))
        self.assertEqual(save_engine(env),Path('F:/ChosenEngine'))
    def test_qualified_plan_controls_game_location(self):
        with tempfile.TemporaryDirectory()as directory:
            root=Path(directory)
            self.assertEqual(qualified_game_directory({'native_environment':{'VICTORY_GAME_DIR':str(root)}}),root)
            self.assertEqual(qualified_game_directory({'command':['runtime.exe','run',str(root/'local.exe')]}),root)
        with self.assertRaises(ValueError):qualified_game_directory({'command':['runtime.exe','run','relative.exe']})


if __name__=='__main__':unittest.main()
