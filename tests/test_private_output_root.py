"""Configured-root containment checks; no game, process, native or output writes."""
import pathlib,sys,tempfile,unittest
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
import pm_runtime as runtime
import qualify_features,feature_vehicle_registry,feature_catalogue
import appearance_active_probe,appearance_live_probe
import wardrobe_catalog_export,wardrobe_owned_export

class ReachedInput(Exception):pass

class PrivateOutputTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=pathlib.Path(self.temp.name).resolve();self.private=self.root/'configured-private';self.private.mkdir()
        self.patch=patch.object(runtime,'PRIVATE',self.private);self.patch.start();self.addCleanup(self.patch.stop)
    def test_configured_root_accepts_resolved_descendants_and_existing_receipts(self):
        output=self.private/'runs'/'session'/'feature_qualification.json'
        self.assertEqual(runtime.private_output(output),output)
        output.parent.mkdir(parents=True);output.write_text('authored fixture')
        self.assertEqual(runtime.private_output(output),output)
        self.assertEqual(output.read_text(),'authored fixture')
    def test_root_sibling_and_normalized_escape_are_rejected(self):
        for output in (self.private,self.root/'configured-private-other'/'out.json',self.private/'..'/'outside.json'):
            with self.subTest(output=output),self.assertRaises(ValueError):runtime.private_output(output)
    def test_e_drive_configuration_is_not_silently_restricted_to_legacy_d(self):
        root=pathlib.Path('E:/configured-private-synthetic').resolve()
        with patch.object(runtime,'PRIVATE',root):
            self.assertEqual(runtime.private_output(root/'runs'/'out.json'),root/'runs'/'out.json')
            with self.assertRaises(ValueError):runtime.private_output(pathlib.Path('D:/XValkyrie-cache/ProjectMandy/out.json'))
    def test_source_and_game_roots_remain_forbidden_even_if_configured(self):
        game=self.root/'installed-game';game.mkdir();(game/'game_scarlett_master.exe').touch()
        for root in (runtime.REPO,runtime.REPO.parent.parent if runtime.REPO.parent.name=='.worktrees' else runtime.REPO,game):
            with self.subTest(root=root),patch.object(runtime,'PRIVATE',root),self.assertRaises(ValueError):runtime.private_output(root/'private-output.json')
        configured=self.root/'configured-installation'
        with patch.dict('os.environ',{'PROJECTMANDY_GAME_DIR':str(configured)}),patch.object(runtime,'PRIVATE',configured),self.assertRaises(ValueError):
            runtime.private_output(configured/'private-output.json')
    def test_launcher_verbatim_paths_are_contained_like_plain_paths(self):
        output=self.private/'portable-frontend'/'larp-session-1'/'catalog-install'
        self.assertEqual(runtime.private_output('\\\\?\\'+str(output)),output)
        with self.assertRaises(ValueError):runtime.private_output('\\\\?\\'+str(self.root/'outside'))
        self.assertEqual(str(runtime.plain_path('\\\\?\\UNC\\server\\share\\x')),'\\\\server\\share\\x')
    def test_new_export_directory_policy_is_preserved(self):
        output=self.private/'new-export'
        self.assertEqual(runtime.private_output(output,must_be_new=True),output)
        output.mkdir()
        with self.assertRaisesRegex(ValueError,'new private'):runtime.private_output(output,must_be_new=True)
    def test_feature_catalog_helper_uses_same_configured_guard(self):
        with patch.object(feature_catalogue,'PRIVATE',self.private):
            self.assertEqual(feature_catalogue.private(self.private/'names.json'),self.private/'names.json')
            with self.assertRaises(ValueError):feature_catalogue.private(self.root/'outside.json')
    def test_active_cli_paths_reach_only_mocked_input_after_valid_containment(self):
        output=self.private/'runs'/'synthetic'/'out.json'
        calls=[(qualify_features,['--state','unused','--out',str(output)]),
               (feature_vehicle_registry,['--state','unused','--qualification','unused','--out',str(output)]),
               (appearance_active_probe,['--state','unused','--out',str(output)]),
               (appearance_live_probe,['--state','unused','--out',str(output)]),
               (wardrobe_catalog_export,['--state','unused','--qualification','unused','--out',str(output)]),
               (wardrobe_owned_export,['--state','unused','--qualification','unused','--save','unused','--out',str(output)])]
        for module,args in calls:
            if module in (qualify_features,appearance_live_probe,wardrobe_catalog_export,wardrobe_owned_export):args+=['--exe','unused.exe']
            with self.subTest(module=module.__name__),patch('sys.argv',[module.__name__,*args]),patch.object(pathlib.Path,'read_text',side_effect=ReachedInput),self.assertRaises(ReachedInput):module.main()
    def test_feature_secondary_output_escape_is_refused_before_reading_inputs(self):
        args=['qualify_features','--state','unused','--out',str(self.private/'allowed.json'),'--weapon-capture',str(self.root/'outside.json'),'--exe','unused.exe']
        with patch('sys.argv',args),patch.object(pathlib.Path,'read_text')as read,self.assertRaises(appearance_live_probe.Refusal):qualify_features.main()
        read.assert_not_called()

if __name__=='__main__':unittest.main()
