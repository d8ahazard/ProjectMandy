"""No runtime/game execution: verify launcher profile and preload contracts."""
import hashlib, importlib.util, json, os, pathlib, tempfile, unittest
from unittest.mock import patch
spec=importlib.util.spec_from_file_location("bridge",pathlib.Path(__file__).with_name("profile_bridge.py"))
bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)
class BridgeTests(unittest.TestCase):
    def test_profile_environment_removes_inherited_renderer_experiments(self):
        inherited={"PATH":"host tools","TEMP":"scratch","VICTORY_CACHE_DIR":"old",
            "victory_wave_wide":"0","PROJECTMANDY_WAVE_PHASED":"1",
            "PROJECT_MANDY_APPEARANCE":"force","SHVI_EXPERIMENTAL":"1",
            "DARNER_OLD":"1","DARMER_OLD":"1"}
        native={"VICTORY_CACHE_DIR":"qualified","PROJECTMANDY_WAVE_PHASED":"0"}
        self.assertEqual(bridge.profile_environment(native,inherited),
            {"PATH":"host tools","TEMP":"scratch",**native})
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup);self.root=pathlib.Path(self.tmp.name)
        self.runtime=self.root/"app.exe";self.runtime.write_bytes(b"authored fixture")
        self.game=self.root/"game.exe";self.game.write_bytes(b"fixture game")
        self.helper=self.root/"helper.py";self.helper.write_text("pass")
        self.profile=self.root/"original.json";self.output=self.root/"derived.json"
        self.original={"host":"victory","app_sha256":hashlib.sha256(self.runtime.read_bytes()).hexdigest(),
            "command":[str(self.runtime),"run",str(self.game),"--console","series-s","--execute"],
            "native_environment":{"VICTORY_CACHE_DIR":"E:/fixture/cache","VICTORY_SHADER_OPT":"0","VICTORY_DLSS_MODE":"quality"},
            "payloads":{"trainer":{"sha256":"same"}},"seed_data":"unchanged"}
        self.profile.write_text(json.dumps(self.original));self.before=self.profile.read_bytes()
    def argv(self,*extra):return ["bridge","--profile",str(self.profile),"--helper",str(self.helper),"--runtime",str(self.runtime),"--output",str(self.output),*extra]
    def test_clone_preserves_payload_seed_and_exact_preload_environment(self):
        with patch("sys.argv",self.argv("--preload","--env","VICTORY_FRAMEGEN_X=2")),patch.dict(os.environ,{"PROJECTMANDY_LAUNCH_HELPER_ARGS":"[]"}),patch.object(bridge.subprocess,"call",return_value=0)as call:
            self.assertEqual(bridge.main(),0)
        self.assertEqual(self.profile.read_bytes(),self.before)
        derived=json.loads(self.output.read_text());self.assertEqual(derived["payloads"],self.original["payloads"])
        self.assertEqual(derived["seed_data"],"unchanged");self.assertEqual(derived["native_environment"]["VICTORY_SHADER_OPT"],"0")
        index=call.call_args_list[0];self.assertEqual(index.args[0][-3:],["prepare-catalogs","--profile",str(self.output)])
        first=call.call_args_list[1];self.assertEqual(first.args[0],[str(self.runtime),"preload",str(self.game.parent),"--used"])
        self.assertEqual(first.kwargs["env"]["PROJECTMANDY_PROFILE_PRELOAD"],"1")
        self.assertEqual(first.kwargs["env"]["VICTORY_FRAMEGEN_X"],"2")
        second=call.call_args_list[2]
        self.assertEqual({k:v for k,v in first.kwargs["env"].items() if k!="PROJECTMANDY_PROFILE_PRELOAD"},second.kwargs["env"])
        self.assertNotIn("PROJECTMANDY_PROFILE_PRELOAD",second.kwargs["env"])
        self.assertEqual(call.call_count,3);self.assertIn(str(self.output),call.call_args_list[2].args[0])
    def test_explicit_console_replaces_platform_geometry_only(self):
        self.original["native_environment"].update(VICTORY_MENU_CONSOLE="series-s",
            VICTORY_NATIVE_1440P="0",VICTORY_RENDER_1080P="1",VICTORY_NATIVE_SIZE="1920x1080",
            VICTORY_OUTPUT="1920x1080",VICTORY_MENU_S_RES="720",VICTORY_MENU_RES="1080to1440")
        self.profile.write_text(json.dumps(self.original))
        with patch("sys.argv",self.argv("--console","series-x","--env","VICTORY_OUTPUT=2560x1440")),patch.dict(os.environ,{"PROJECTMANDY_LAUNCH_HELPER_ARGS":"[]"}),patch.object(bridge.subprocess,"call",return_value=0):
            self.assertEqual(bridge.main(),0)
        derived=json.loads(self.output.read_text());native=derived["native_environment"]
        self.assertEqual(derived["command"][derived["command"].index("--console")+1],"series-x")
        self.assertEqual(native["VICTORY_MENU_CONSOLE"],"series-x")
        self.assertEqual(native["VICTORY_OUTPUT"],"2560x1440")
        for key in ("VICTORY_NATIVE_1440P","VICTORY_RENDER_1080P","VICTORY_NATIVE_SIZE","VICTORY_MENU_S_RES","VICTORY_MENU_RES"):
            self.assertNotIn(key,native)
        self.assertEqual(native["VICTORY_CACHE_DIR"],"E:/fixture/cache")
        self.assertEqual(native["VICTORY_DLSS_MODE"],"quality")
        self.assertEqual(native["VICTORY_SHADER_OPT"],"0")
        self.assertEqual(json.loads(self.profile.read_text()),self.original)

    def test_failed_preload_never_launches_helper(self):
        with patch("sys.argv",self.argv("--preload")),patch.object(bridge.subprocess,"call",side_effect=[0,9])as call:
            self.assertEqual(bridge.main(),9);self.assertEqual(call.call_count,2)
    def test_failed_catalog_index_never_preloads_or_launches(self):
        with patch("sys.argv",self.argv("--preload")),patch.object(bridge.subprocess,"call",return_value=7)as call:
            self.assertEqual(bridge.main(),7);self.assertEqual(call.call_count,1)
            self.assertIn("prepare-catalogs",call.call_args.args[0])
    def test_runtime_mismatch_and_unsupported_output_stop_before_child(self):
        self.runtime.write_bytes(b"different app")
        with patch("sys.argv",self.argv()),patch.object(bridge.subprocess,"call")as call:
            with self.assertRaisesRegex(ValueError,"qualified"):bridge.main()
            call.assert_not_called()
        self.runtime.write_bytes(b"authored fixture")
        with patch("sys.argv",self.argv("--env","VICTORY_OUTPUT=2560x1440")),patch.object(bridge.subprocess,"call")as call:
            with self.assertRaisesRegex(ValueError,"Series S"):bridge.main()
            call.assert_not_called()
    def replacement(self):
        path=self.root/"characters.private.json"
        path.write_text(json.dumps({"version":1,"game_build":42,"profiles":{"vicki":{"label":"Vicki","model":"0x123456789abcdef0","model_name":"0x12345678","outfit":"0x87654321"}}}))
        return path
    def replacement_args(self,target="vicki",profile=None,redirect="0",start="1"):
        args=["--env",bridge.REPLACEMENT_TARGET+"="+target,"--env",bridge.REPLACEMENT_START+"="+start,
              "--env",bridge.REPLACEMENT_REDIRECT+"="+redirect,"--env","PROJECT_MANDY_EXPERIMENTAL=1"]
        if profile is not None:args.extend(["--env",bridge.REPLACEMENT_PROFILE+"="+str(profile)])
        return args
    def test_keep_saved_adds_no_character_mutation_or_ambient_consent(self):
        with patch("sys.argv",self.argv()),patch.dict(os.environ,{"PROJECT_MANDY_REPLACEMENT_TARGET":"vicki","PROJECT_MANDY_REPLACEMENT_AUTOSTART":"1","PROJECT_MANDY_EXPERIMENTAL":"1"}),patch.object(bridge.subprocess,"call",return_value=0)as call:
            self.assertEqual(bridge.main(),0)
        derived=json.loads(self.output.read_text())
        self.assertEqual(derived["native_environment"],self.original["native_environment"])
        self.assertNotIn(bridge.REPLACEMENT_START,call.call_args.kwargs["env"])
        self.assertEqual(self.profile.read_bytes(),self.before)
    def test_vicki_explicit_selection_receipt_and_profile_validation_preserved(self):
        path=self.replacement();before=path.read_bytes()
        with patch("sys.argv",self.argv(*self.replacement_args(profile=path),"--preload")),patch.object(bridge.subprocess,"call",return_value=0)as call:
            self.assertEqual(bridge.main(),0)
        derived=json.loads(self.output.read_text());native=derived["native_environment"]
        self.assertEqual(native[bridge.REPLACEMENT_TARGET],"vicki");self.assertEqual(native[bridge.REPLACEMENT_START],"1")
        self.assertEqual(native[bridge.REPLACEMENT_REDIRECT],"0")
        self.assertEqual(derived["replacement_profile_receipt"]["sha256"],hashlib.sha256(before).hexdigest())
        self.assertFalse(derived["replacement_profile_receipt"]["staged"])
        self.assertEqual(derived["app_sha256"],self.original["app_sha256"])
        self.assertEqual(derived["payloads"],self.original["payloads"])
        self.assertEqual(path.read_bytes(),before);self.assertEqual(self.profile.read_bytes(),self.before)
        self.assertEqual(call.call_count,3)
        self.assertEqual(call.call_args_list[0].kwargs["env"][bridge.REPLACEMENT_PROFILE],str(path))
    def test_builtin_vicki_does_not_require_a_private_profile(self):
        with patch("sys.argv",self.argv(*self.replacement_args())),patch.object(bridge.subprocess,"call",return_value=0)as call:
            self.assertEqual(bridge.main(),0)
        self.assertEqual(call.call_count,1)
        native=json.loads(self.output.read_text())["native_environment"]
        self.assertEqual(native[bridge.REPLACEMENT_TARGET],"vicki")
        self.assertNotIn(bridge.REPLACEMENT_PROFILE,native)
    def test_unlisted_addon_override_stops_before_child(self):
        for args in (["--env","PROJECT_MANDY_ARBITRARY=1"],["--env","PROJECT_MANDY_REPLACEMENT_UNKNOWN=1"],["--env",bridge.REPLACEMENT_START+"=1"]):
            with self.subTest(args=args),patch("sys.argv",self.argv(*args)),patch.object(bridge.subprocess,"call")as call:
                with self.assertRaises(ValueError):bridge.main()
                call.assert_not_called()
    def test_redirect_requires_startup_and_explicit_consent(self):
        for args in (self.replacement_args("mandy",redirect="1",start="0"),["--env",bridge.REPLACEMENT_TARGET+"=mandy","--env",bridge.REPLACEMENT_START+"=1"]):
            with self.subTest(args=args),patch("sys.argv",self.argv(*args)),patch.object(bridge.subprocess,"call")as call:
                with self.assertRaises(ValueError):bridge.main()
                call.assert_not_called()
        with patch("sys.argv",self.argv(*self.replacement_args("mandy",redirect="1"))),patch.object(bridge.subprocess,"call",return_value=0):
            self.assertEqual(bridge.main(),0)
        self.assertEqual(json.loads(self.output.read_text())["native_environment"][bridge.REPLACEMENT_REDIRECT],"1")
    def test_off_cancels_startup_and_redirect_without_requiring_profile(self):
        with patch("sys.argv",self.argv("--env",bridge.REPLACEMENT_TARGET+"=off")),patch.object(bridge.subprocess,"call",return_value=0):
            self.assertEqual(bridge.main(),0)
        native=json.loads(self.output.read_text())["native_environment"]
        self.assertEqual(native[bridge.REPLACEMENT_START],"0");self.assertEqual(native[bridge.REPLACEMENT_REDIRECT],"0")
        self.assertNotIn("PROJECT_MANDY_EXPERIMENTAL",native)
    def test_optional_profile_stage_is_exact_content_and_receipt(self):
        path=self.replacement();before=path.read_bytes()
        with patch("sys.argv",self.argv(*self.replacement_args(profile=path),"--stage-replacement-profile")),patch.object(bridge.subprocess,"call",return_value=0):
            self.assertEqual(bridge.main(),0)
        derived=json.loads(self.output.read_text());receipt=derived["replacement_profile_receipt"]
        self.assertTrue(receipt["staged"]);self.assertEqual(pathlib.Path(receipt["path"]).read_bytes(),before)
        self.assertEqual(derived["native_environment"][bridge.REPLACEMENT_PROFILE],receipt["path"])
        self.assertEqual(path.read_bytes(),before);self.assertEqual(self.profile.read_bytes(),self.before)
    def test_relative_profile_and_source_overwrite_are_refused(self):
        for args in (self.replacement_args(profile="relative.json"),["--output",str(self.profile)]):
            with self.subTest(args=args),patch("sys.argv",self.argv(*args)),patch.object(bridge.subprocess,"call")as call:
                with self.assertRaises(ValueError):bridge.main()
                call.assert_not_called()
        self.assertEqual(self.profile.read_bytes(),self.before)
if __name__=="__main__":unittest.main()
