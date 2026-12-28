import copy,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import larp_launch_settings as settings

class LaunchSettingsTests(unittest.TestCase):
    def test_catalogue_output_size_is_launch_only(self):
        graphics={'resolution':'2560x1440','frame_generation':'off'}
        self.assertEqual(settings.environment({'graphics':graphics}),{'LARP_RESOLUTION':'2560x1440'})
        self.assertEqual(settings.environment({'graphics':{'resolution':'default'}}),{})
        text=settings.ini_choices('[picture]\n',graphics)
        self.assertNotIn('resolution',text)
        self.assertIn('frame_generation = off',text)
        self.assertEqual(graphics['resolution'],'2560x1440')

    def test_actual_numeric_dlss_scale_and_frame_multiplier(self):
        env=settings.environment({'dlss':'dlaa','framegen':'2x','input':'mnk','resolution':'1920x1080'})
        self.assertEqual(env,{'LARP_UPSCALER':'dlss','LARP_UPSCALER_SCALE':'1',
            'LARP_FRAME_GENERATION':'2x','LARP_CONTROLS':'mnk','LARP_RESOLUTION':'1920x1080'})
        self.assertEqual(settings.environment({'dlss':'quality'})['LARP_UPSCALER_SCALE'],'0.6666666666666666')
        self.assertEqual(settings.environment({'dlss':'off'}),{'LARP_UPSCALER':'off'})
    def test_derived_user_profile_leaves_original_and_cache_inputs_unchanged(self):
        profile={'data':'private-data','cache':'private-cache','settings':[],
                 'projectmandy_addon':{'environment':{'SHVI_HOME':'private-home'}}}
        before=copy.deepcopy(profile)
        result=settings.derive(profile,{'dlss':'performance','console':'series-s'})
        self.assertEqual(profile,before)
        self.assertEqual(result['data'],profile['data']);self.assertEqual(result['cache'],profile['cache'])
        self.assertEqual(result['settings_policy'],'user')
        result['projectmandy_addon']['environment']['SHVI_HOME']='other'
        self.assertEqual(profile,before)
    def test_keep_saved_omits_override_and_cannot_inject_environment(self):
        self.assertEqual(settings.environment({'dlss':'Keep saved','framegen':''}),{})
        for bad in ({'LARP_CACHE_DIR':'elsewhere'},{'rt':'on'},{'framegen':True},
                    {'console':'series-x --execute'},{'dlss':'nan'},{'frame_rate':'1000'}):
            with self.assertRaises(ValueError):settings.validate(bad)
    def test_catalogue_values_and_default_reset_are_validated(self):
        known=settings.catalog();self.assertEqual(len(known),262)
        value={'graphics':{'upscaler':'fsr','upscaler_mode':'quality','global_illumination_quality':'default'}}
        self.assertEqual(settings.validate(value),value)
        self.assertEqual(settings.environment(value),{})
        for bad in ({'graphics':{'invented':'on'}},{'graphics':{'upscaler_mode':'nan'}},
                    {'dlss':'quality','graphics':{'upscaler':'fsr'}}):
            with self.assertRaises(ValueError):settings.validate(bad)
    def test_explicit_ini_update_retains_comments_and_unrelated_fields(self):
        before='; user comment\n[picture]\nupscaler = dlss ; chosen before\nframe_rate = 40\n'
        after=settings.ini_choices(before,{'upscaler':'fsr','global_illumination_quality':'default'})
        self.assertIn('upscaler = fsr ; chosen before',after)
        self.assertIn('frame_rate = 40',after)
        self.assertIn('[untested]',after)
        self.assertIn('global_illumination_quality = default',after)
        self.assertEqual(settings.ini_choices(after,{'upscaler':'fsr','global_illumination_quality':'default'}),after)
    def test_graphics_only_changes_existing_settings_not_save_payloads(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);title=root/'TITLE';title.mkdir()
            ini=title/'settings.ini';ini.write_text('[picture]\nupscaler = dlss\n')
            save=title/'save.bin';save.write_bytes(b'synthetic save')
            profile={'data':str(root),'launcher_settings':{'graphics':{'upscaler':'fsr'}}}
            settings.apply_graphics(profile)
            self.assertIn('upscaler = fsr',ini.read_text())
            self.assertEqual(save.read_bytes(),b'synthetic save')
    def test_performance_choices_map_to_native_cli_and_environment(self):
        selected={'performance':{'stream_budget_mb':4000,'card_budget_mb':16384,
            'cores':'free','host_ram_floor_mb':768,'texture_at_cache':'off'}}
        self.assertEqual(settings.arguments(selected),['--stream-budget','4000','--card-budget','16384'])
        self.assertEqual(settings.environment(selected),{'LARP_CORES':'free',
            'LARP_HOST_RAM_FLOOR_MB':'768','LARP_TEXTURE_AT_CACHE':'0'})
        for value in ({'stream_budget_mb':0},{'card_budget_mb':True},{'cores':'all'},{'host_ram_floor_mb':-1}):
            with self.assertRaises(ValueError):settings.validate({'performance':value})
    def test_portable_first_run_uses_manifest_title_id_without_a_save(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);game=root/'game';game.mkdir();data=root/'data';data.mkdir()
            manifest=game/'MicrosoftGame.config';manifest.write_text('<Game><TitleId>1a2B3c4D</TitleId></Game>')
            before=manifest.read_bytes();profile={'game':str(game),'data':str(data),'initialize_graphics_from_manifest':True,'launcher_settings':{'graphics':{'resolution':'1920x1080'}}}
            changed=settings.apply_graphics(profile);path=data/'1A2B3C4D/settings.ini'
            self.assertTrue(path.is_file());self.assertNotIn('resolution =',path.read_text());self.assertEqual(manifest.read_bytes(),before);self.assertEqual(changed,[])
            self.assertEqual(settings.environment(profile['launcher_settings']),{'LARP_RESOLUTION':'1920x1080'})
            path.write_text('; keep user comment\n[picture]\nresolution = 2560x1440\n');settings.ensure_settings(profile);self.assertIn('keep user comment',path.read_text())
    def test_first_run_requires_real_manifest_id_and_explicit_initialization(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);game=root/'game';game.mkdir();data=root/'data';data.mkdir();profile={'game':str(game),'data':str(data),'initialize_graphics_from_manifest':True}
            for text in ('<Game><TitleId>../other</TitleId></Game>','<Game><TitleId>0</TitleId></Game>','<Game/>','<!DOCTYPE Game [<!ENTITY x "a">]><Game><TitleId>123</TitleId></Game>'):
                (game/'MicrosoftGame.config').write_text(text)
                with self.assertRaises(ValueError):settings.ensure_settings(profile)
            self.assertEqual(list(data.iterdir()),[]);profile.pop('initialize_graphics_from_manifest');self.assertEqual(settings.ensure_settings(profile),[])

if __name__=='__main__':unittest.main()
