"""Synthetic default staging; no game launch or asset dependencies."""
import json,pathlib,sys,tempfile,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from project_mandy import stage_replacement_profiles

class ReplacementTests(unittest.TestCase):
    def test_builtin_staging_needs_no_user_file_and_never_enables_autostart(self):
        with tempfile.TemporaryDirectory()as directory:
            native={};receipt=stage_replacement_profiles(directory,native)
            path=pathlib.Path(native['PROJECT_MANDY_REPLACEMENT_PROFILE']);value=json.loads(path.read_text())
            self.assertEqual(path.parent,pathlib.Path(directory));self.assertEqual(value['game_build'],1794606036)
            self.assertEqual(value['profiles']['vicki']['model'],'0x63073d1ee4a0783a')
            self.assertNotIn('PROJECT_MANDY_REPLACEMENT_AUTOSTART',native)
            self.assertFalse(receipt['automatic_application']);self.assertFalse(receipt['appearance_verified'])
    def test_missing_old_override_uses_default_but_invalid_existing_build_refuses(self):
        with tempfile.TemporaryDirectory()as directory:
            native={'PROJECT_MANDY_REPLACEMENT_PROFILE':str(pathlib.Path(directory)/'missing.json')}
            stage_replacement_profiles(directory,native)
            path=pathlib.Path(directory)/'wrong.json';path.write_text(json.dumps({'version':1,'game_build':42}))
            with self.assertRaises(ValueError):stage_replacement_profiles(directory,{'PROJECT_MANDY_REPLACEMENT_PROFILE':str(path)})

if __name__=='__main__':unittest.main()
