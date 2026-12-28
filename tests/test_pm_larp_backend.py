import hashlib, os, sys, tempfile, unittest
from pathlib import Path
from unittest import mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pm_larp_backend as backend
import pm_larp_addon as addon
import larp_release_registry as registry
from dataclasses import replace

class LarpAdapterTests(unittest.TestCase):
    def test_translated_only_needs_no_pack_and_explicitly_disables_replacements(self):
        (self.package/'bin/shader-replace').rename(self.root/'pack-not-used')
        _,profile=self.prepare(shader_policy='translated-only')
        self.assertIsNone(profile['shader_pack']);self.assertEqual(profile['shader_files'],[])
        self.assertFalse((self.root/'stage/shader-replace').exists())
        for mode in ('play','preload'):
            spec=backend.plan(profile,mode,inherited={'LARP_SHADER_REPLACE':'invented/untrusted-pack'})
            self.assertEqual(spec['explicit_env']['LARP_SHADER_REPLACE'],'0')
            self.assertEqual(spec['env']['LARP_SHADER_REPLACE'],'0')
            self.assertIsNone(spec['shader_pack']);self.assertTrue(spec['warnings'])
            self.assertIn('unqualified',spec['warnings'][0])
        events=[];messages=[]
        def start(selected,mode,at):
            events.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('blobs_not_written=0 pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        backend.diagnostic_session(profile,self.root/'translated-run',preload=True,starter=start,
            catalog_preparer=lambda selected,**_: (selected,{'mode':'installation'}),emit=lambda message,**_:messages.append(message))
        self.assertEqual(events,['preload','play'])
        self.assertTrue(any('Translated shaders only' in message for message in messages))

    def test_translated_launch_keeps_keyboard_settings_in_user_data(self):
        _,profile=self.prepare(shader_policy='translated-only')
        path=Path(profile['data'])/'larp'/'bindings.ini'
        path.parent.mkdir(exist_ok=True,parents=True)
        path.write_text('Sensitivity = 0.2')
        for mode in ('preload','play'):
            spec=backend.plan(profile,mode,inherited={'LARP_MNK_BINDINGS':str(self.package/'bin/bindings.ini')})
            self.assertEqual(Path(spec['explicit_env']['LARP_MNK_BINDINGS']),path)
            self.assertEqual(Path(spec['env']['LARP_MNK_BINDINGS']),path)
        self.assertEqual(path.read_text(),'Sensitivity = 0.2')
        self.assertFalse((self.package/'bin/bindings.ini').exists())

    def test_default_pack_identity_checks_are_unchanged(self):
        _,profile=self.prepare();self.assertEqual(profile['shader_policy'],'replacement-pack')
        self.assertEqual(backend.plan(profile)['warnings'],[])
        artifact=Path(profile['shader_pack'])/profile['shader_files'][0]['path'];artifact.write_bytes(b'changed')
        with self.assertRaises(ValueError):backend.plan(profile)
        for value in ('off','',False,None):
            with self.subTest(value=value),self.assertRaisesRegex(ValueError,'shader_policy'):
                backend.plan(dict(profile,shader_policy=value))

    def test_catalog_stage_follows_preload_and_precedes_play_once(self):
        _,profile=self.prepare();events=[];messages=[]
        def start(selected,mode,at):
            events.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('blobs_not_written=0 pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        def prepare(selected,**kwargs):
            events.append('catalogs');return dict(selected,_catalog_preparation={'mode':'installation'}),{'mode':'installation'}
        result=backend.diagnostic_session(profile,self.root/'stages',preload=True,starter=start,catalog_preparer=prepare,emit=lambda message,**_:messages.append(message))
        self.assertEqual(events,['preload','catalogs','play'])
        stages=[__import__('json').loads(m.removeprefix('LARP_STAGE '))for m in messages if m.startswith('LARP_STAGE ')]
        self.assertEqual([(s['stage'],s['state'])for s in stages],[('pipelines','running'),('pipelines','ready'),('catalogs','running'),('catalogs','ready'),('launch','running'),('launch','ready')])
        self.assertEqual(result['catalog_preparation']['mode'],'installation')
    def test_preload_only_also_prepares_catalogs(self):
        _,profile=self.prepare();events=[]
        def start(selected,mode,at):
            events.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('blobs_not_written=0 pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        def prepare(selected,**kwargs):events.append('catalogs');return selected,{'mode':'installation'}
        backend.diagnostic_session(profile,self.root/'prewarm',preload_only=True,starter=start,catalog_preparer=prepare,emit=lambda *_,**__:None)
        self.assertEqual(events,['preload','catalogs'])
    def test_failed_catalog_stage_never_starts_play(self):
        _,profile=self.prepare();events=[];messages=[]
        def start(selected,mode,at):
            events.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('blobs_not_written=0 pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        def prepare(*_,**__):events.append('catalogs');raise ValueError('invented unresolved mapping')
        with self.assertRaisesRegex(ValueError,'unresolved mapping'):
            backend.diagnostic_session(profile,self.root/'blocked',preload=True,starter=start,catalog_preparer=prepare,emit=lambda message,**_:messages.append(message))
        self.assertEqual(events,['preload','catalogs']);self.assertTrue(any('"state":"failed"'in m for m in messages))
    def test_metadata_bootstrap_is_distinct_from_ordinary_play(self):
        _,profile=self.prepare();job=self.root/'metadata';job.mkdir();profile.update(projectmandy_addon={'enabled':False},_metadata_preparation={'directory':str(job),'nonce':'a'*32})
        with mock.patch('pm_runtime.PRIVATE',self.root):
            with self.assertRaisesRegex(ValueError,'does not support'):backend.plan(profile,'metadata')
            self.exe.write_bytes(b'invented runtime PROJECTMANDY_METADATA_BOOTSTRAP metadata bootstrap: exported, leaving');profile['engine']['sha256']=backend.sha256(self.exe)
            planned=backend.plan(profile,'metadata');env=planned['explicit_env']
            self.assertEqual(env['PROJECTMANDY_METADATA_BOOTSTRAP'],'1');self.assertEqual(env['PROJECTMANDY_SKIP_START'],'1')
            self.assertNotIn('LARP_PRELOAD',env);self.assertFalse(planned['addon']['enabled'])
            with self.assertRaisesRegex(ValueError,'noninteractive'):backend.plan(profile,'play')
    def test_metadata_job_is_explicit_noninteractive_and_not_inherited(self):
        _,profile=self.prepare();job=self.root/'metadata-job';job.mkdir()
        selected=dict(profile,_metadata_preparation={'directory':str(job),'nonce':'a'*32},auto_start=True)
        with mock.patch('pm_runtime.PRIVATE',self.root):
            pre=backend.plan(selected,'preload')
            self.assertEqual(pre['explicit_env']['PROJECTMANDY_METADATA_PREPARE_NONCE'],'a'*32)
            self.assertEqual(pre['explicit_env']['LARP_PRELOAD'],'1')
            self.assertNotIn('PROJECTMANDY_SKIP_START',pre['explicit_env'])
            self.assertFalse(pre['addon']['enabled'])
            with self.assertRaisesRegex(ValueError,'noninteractive'):backend.plan(selected,'play')
        self.assertNotIn('PROJECTMANDY_METADATA_PREPARE_DIR',backend.plan(profile,inherited={'PROJECTMANDY_METADATA_PREPARE_DIR':str(job)})['env'])
    def test_metadata_job_rejects_malformed_and_saved_data_paths(self):
        _,profile=self.prepare()
        with mock.patch('pm_runtime.PRIVATE',self.root):
            for job in ({'directory':profile['data'],'nonce':'a'*32},{'directory':str(self.root),'nonce':'not-a-nonce'},{'directory':str(self.root),'nonce':'a'*32,'extra':True}):
                with self.subTest(job=job),self.assertRaises(ValueError):backend.plan(dict(profile,_metadata_preparation=job),'preload')
    def test_preparation_runtime_uses_disposable_data_and_cleans_only_owned_handle(self):
        _,profile=self.prepare();job=self.root/'metadata-owned';job.mkdir();child=mock.Mock()
        child.poll.return_value=None;child.wait.return_value=0;seen=[]
        original=backend.inventory(Path(profile['data']))
        def start(selected,mode,run):
            seen.append((selected,mode));run.mkdir();(job/'ready.json').write_text('{}')
            return child,{'pid':123,'identity':{'created':456,'image':'invented.exe'},'release':'v1.1.6','mode':'preload'}
        with mock.patch('pm_runtime.PRIVATE',self.root),mock.patch.object(backend,'active_titles',return_value=[]),mock.patch.object(backend,'_start',side_effect=start),mock.patch('metadata_preparation.read_only_prepare',side_effect=ValueError('invented export refusal')):
            with self.assertRaisesRegex(ValueError,'export refusal'):backend.prepare_metadata_runtime(profile,job,'a'*32,pipeline_ready=True)
        self.assertEqual(len(seen),1);selected,mode=seen[0]
        self.assertEqual(mode,'metadata');self.assertFalse(selected['auto_start']);self.assertFalse(selected['projectmandy_addon']['enabled'])
        self.assertEqual(Path(selected['data']),job/'runtime-data');self.assertEqual(backend.inventory(Path(profile['data'])),original)
        child.terminate.assert_called_once();child.wait.assert_called_once_with(timeout=5)
    def test_root_write_effects_accepts_only_explicit_boolean(self):
        _,profile=self.prepare()
        self.assertNotIn('PROJECTMANDY_ROOT_WRITE_EFFECTS',backend.plan(profile)['explicit_env'])
        for flag in (True,False):
            env=backend.plan(dict(profile,root_write_effects=flag))['explicit_env']
            self.assertEqual(env['PROJECTMANDY_ROOT_WRITE_EFFECTS'],'1' if flag else '0')
        for invalid in ('1',1,None):
            with self.assertRaisesRegex(ValueError,'boolean'):backend.plan(dict(profile,root_write_effects=invalid))
    def test_native_ui_observer_is_explicit_boolean_and_play_only(self):
        _,profile=self.prepare()
        self.assertNotIn('PROJECTMANDY_NATIVE_UI_TRACE',backend.plan(profile,inherited={'PROJECTMANDY_NATIVE_UI_TRACE':'1'})['explicit_env'])
        for flag in (True,False):
            selected=dict(profile,native_ui_trace=flag)
            self.assertEqual(backend.plan(selected)['explicit_env']['PROJECTMANDY_NATIVE_UI_TRACE'],'1' if flag else '0')
            self.assertNotIn('PROJECTMANDY_NATIVE_UI_TRACE',backend.plan(selected,'preload')['explicit_env'])
        for invalid in ('1',1,None):
            with self.assertRaisesRegex(ValueError,'boolean'):backend.plan(dict(profile,native_ui_trace=invalid))
    def test_submenu_prototype_is_independent_of_trace_and_never_preloads(self):
        _,profile=self.prepare()
        inherited={'PROJECTMANDY_NATIVE_SUBMENU_PROTOTYPE':'1'}
        for selected in (profile,dict(profile,native_ui_trace=True)):
            self.assertNotIn('PROJECTMANDY_NATIVE_SUBMENU_PROTOTYPE',backend.plan(selected,inherited=inherited)['env'])
        for flag in (True,False):
            selected=dict(profile,native_submenu_prototype=flag)
            self.assertEqual(backend.plan(selected)['explicit_env']['PROJECTMANDY_NATIVE_SUBMENU_PROTOTYPE'],'1' if flag else '0')
            self.assertNotIn('PROJECTMANDY_NATIVE_SUBMENU_PROTOTYPE',backend.plan(selected,'preload',inherited=inherited)['env'])
        for invalid in ('1',1,None):
            with self.assertRaisesRegex(ValueError,'boolean'):backend.plan(dict(profile,native_submenu_prototype=invalid))
    def test_only_validated_private_pad_replay_enables_input_step_debug(self):
        _,profile=self.prepare()
        path=self.root/'private-input.txt';raw=b'i240s press A 180\n';path.write_bytes(raw)
        selected=dict(profile,diagnostic_input_script={'path':str(path),'sha256':hashlib.sha256(raw).hexdigest()})
        lease={'PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE':'1'}
        with mock.patch.object(backend,'addon_environment',return_value=(lease,None)):
            planned=backend.plan(selected,'play',inherited={'LARP_LOG':'trace'})
            self.assertEqual(planned['explicit_env']['LARP_LOG'],'info,larp_hle::modules::gameinput::script=debug')
            self.assertEqual(planned['env']['LARP_LOG'],planned['explicit_env']['LARP_LOG'])
            self.assertEqual(planned['diagnostic_input_script']['sha256'],hashlib.sha256(raw).hexdigest())
            self.assertEqual(backend.plan(profile,'play',inherited={'LARP_LOG':'trace'})['explicit_env']['LARP_LOG'],'info')
            with self.assertRaisesRegex(ValueError,'play-only'):backend.plan(selected,'preload')
            path.write_bytes(raw+b'# changed\n')
            with self.assertRaisesRegex(ValueError,'SHA changed'):backend.plan(selected,'play')
        path.write_bytes(raw)
        with mock.patch.object(backend,'addon_environment',return_value=({},None)),self.assertRaisesRegex(ValueError,'lease'):
            backend.plan(selected,'play')
        with mock.patch.object(backend,'addon_environment',return_value=({**lease,'PROJECTMANDY_PUBLIC_RELEASE':'1'},None)),self.assertRaisesRegex(ValueError,'Public'):
            backend.plan(selected,'play')
    def test_pipeline_debug_is_explicit_and_preload_only(self):
        _,profile=self.prepare()
        selected=dict(profile,preload_pipeline_diagnostics=True)
        self.assertEqual(backend.plan(selected,'preload')['explicit_env']['LARP_LOG'],'info,larp_gpu::pipeline=debug')
        for flag in (True,False):
            self.assertEqual(backend.plan(dict(profile,preload_pipeline_diagnostics=flag),'play',inherited={'LARP_LOG':'trace'})['env']['LARP_LOG'],'info')
        self.assertEqual(backend.plan(profile,'preload',inherited={'LARP_LOG':'trace'})['env']['LARP_LOG'],'info')
        for invalid in ('1',1,None):
            with self.assertRaisesRegex(ValueError,'boolean'):backend.plan(dict(profile,preload_pipeline_diagnostics=invalid))
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.root=Path(self.temp.name)
        self.package=self.root/'stock';self.package.mkdir();(self.package/'bin').mkdir()
        self.original=self.package/'bin/larp.exe';self.original.write_bytes(b'synthetic release engine')
        self.release_sha=backend.sha256(self.original)
        self.patch=mock.patch.object(backend,'RELEASE_SHA',self.release_sha);self.patch.start();self.addCleanup(self.patch.stop)
        self.exe=self.root/'candidate.exe';self.exe.write_bytes(b'synthetic rebuilt engine')
        for folder in ('dlss','fsr','shader-replace/heap-2097152'):(self.package/'bin'/folder).mkdir(parents=True,exist_ok=True)
        pack=self.package/'bin/shader-replace'
        for relative in ('abc.compute.dxil',backend.BAD_SHADOW,'heap-2097152/'+backend.BAD_SHADOW,'heap-2097152/abc.compute.dxil'):
            (pack/relative).write_bytes(b'synthetic opaque artifact')
        data=self.package/'data/TEST';data.mkdir(parents=True);(data/'settings.ini').write_text('[picture]\nresolution = default\nupscaler = default\nframe_generation = default\n')
        (data/'save.dat').write_bytes(b'synthetic stock-format save')
        self.game=self.root/'game';self.game.mkdir();(self.game/'game_scarlett_master.exe').write_bytes(b'synthetic title')
        self.baseline=self.root/'baseline-cache';self.baseline.mkdir();(self.baseline/'keep').write_bytes(b'unchanged')
    def prepare(self,**options):
        return backend.prepare(package=self.package,executable=self.exe,executable_sha=backend.sha256(self.exe),game=self.game,
            cache=self.root/'candidate-cache',baseline_cache=self.baseline,stage=self.root/'stage',**options)
    def v111(self):
        descriptor=replace(registry.get_release('v1.1.11-nvidia'),executable_sha256=self.release_sha)
        versions=dict(registry.RELEASES);versions[descriptor.name]=descriptor
        patch=mock.patch.object(registry,'RELEASES',versions);patch.start();self.addCleanup(patch.stop)
        return descriptor
    def test_private_selective_startup_leaves_full_preload_and_defaults_alone(self):
        _,profile=self.prepare()
        key='LARP_LAZY_PIPELINES'
        self.assertNotIn(key,backend.plan(profile,inherited={key:'1'})['env'])
        selected=dict(profile,pipeline_startup='selective')
        self.assertEqual(backend.plan(selected)['explicit_env'][key],'1')
        self.assertNotIn(key,backend.plan(selected,'preload')['env'])
        self.assertNotIn(key,backend.plan(dict(selected,_full_preload=True))['env'])
        with self.assertRaisesRegex(ValueError,'pipeline startup'):
            backend.plan(dict(profile,pipeline_startup='anything'))

    def test_reviewed_v111_preparation_and_plan_preserve_exact_version(self):
        descriptor=self.v111();_,profile=self.prepare(release='v1.1.11-nvidia')
        self.assertEqual(profile['backend'],descriptor.backend);self.assertEqual(profile['source_revision'],descriptor.revision)
        self.assertEqual(backend.plan(profile)['release'],descriptor.name)
        self.assertIn('maximum600s',profile['capabilities']['native_preload_contract'])
        self.assertFalse(profile['release_archive']['verified'])
    def v112(self):
        descriptor=replace(registry.get_release('v1.1.12'),executable_sha256=self.release_sha)
        versions=dict(registry.RELEASES);versions[descriptor.name]=descriptor
        patch=mock.patch.object(registry,'RELEASES',versions);patch.start();self.addCleanup(patch.stop)
        pack=self.package/'bin/shader-replace'
        for relative in ('nvidia-od/'+backend.BAD_SHADOW,'nvidia-od/heap-2097152/'+backend.BAD_SHADOW):
            path=pack/relative;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(b'synthetic OD shader')
        return descriptor
    def test_v112_keeps_both_shadow_variants_and_blackwell_sidecars(self):
        descriptor=self.v112();_,profile=self.prepare(release='v1.1.12')
        self.assertEqual(profile['omitted_shadow_files'],[])
        names={r['path'] for r in profile['shader_files']}
        self.assertIn(backend.BAD_SHADOW,names)
        self.assertIn('nvidia-od/'+backend.BAD_SHADOW,names)
        self.assertIn('nvidia-od/heap-2097152/'+backend.BAD_SHADOW,names)
        self.assertEqual(backend.plan(profile)['release'],descriptor.name)
    def test_v112_refuses_missing_blackwell_payload_before_staging(self):
        self.v112();(self.package/'bin/shader-replace/nvidia-od'/backend.BAD_SHADOW).unlink()
        with self.assertRaisesRegex(ValueError,'Blackwell -Od sidecars'):self.prepare(release='v1.1.12')
        self.assertFalse((self.root/'stage').exists())
    def v121(self):
        self.v112()
        descriptor=replace(registry.get_release('v1.2.1'),executable_sha256=self.release_sha)
        versions=dict(registry.RELEASES);versions[descriptor.name]=descriptor
        patch=mock.patch.object(registry,'RELEASES',versions);patch.start();self.addCleanup(patch.stop)
        return descriptor
    def test_v121_keeps_shadow_sidecars_and_enforces_reviewed_identity(self):
        descriptor=self.v121();_,profile=self.prepare(release='v1.2.1')
        self.assertEqual(profile['source_revision'],'2d63cd79f312485381d2c45364ac6eadfc1e4515')
        self.assertEqual(backend.plan(profile)['release'],descriptor.name)
        names={r['path']for r in profile['shader_files']}
        self.assertEqual(profile['omitted_shadow_files'],[])
        self.assertTrue({'nvidia-od/'+backend.BAD_SHADOW,'nvidia-od/heap-2097152/'+backend.BAD_SHADOW}<=names)
        profile['source_revision']='0'*40
        with self.assertRaisesRegex(ValueError,'revision'):backend.plan(profile)
    def test_v121_refuses_missing_od_variant_and_incomplete_preload(self):
        self.v121();_,profile=self.prepare(release='v1.2.1')
        started=[]
        def start(p,mode,at):
            started.append(mode);at.mkdir(parents=True)
            (at/'stderr.log').write_text('pipelines: preload done, leaving made=3 blobs_not_written=2')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        with self.assertRaisesRegex(RuntimeError,'backlog'):
            backend.diagnostic_session(profile,self.root/'incomplete-v121',preload=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual(started,['preload'])
        (self.package/'bin/shader-replace/nvidia-od'/backend.BAD_SHADOW).unlink()
        with self.assertRaisesRegex(ValueError,'Blackwell -Od sidecars'):
            backend.prepare(package=self.package,executable=self.exe,executable_sha=backend.sha256(self.exe),
                game=self.game,cache=self.root/'candidate-cache-2',baseline_cache=self.baseline,
                stage=self.root/'another-stage',release='v1.2.1')
    def test_v121_clean_release_needs_no_bundled_save_or_private_checkpoint(self):
        import shutil
        self.v121();fresh=self.root/'fresh-release';fresh.mkdir()
        shutil.copytree(self.package/'bin',fresh/'bin')
        _,profile=backend.prepare(package=fresh,executable=self.exe,executable_sha=backend.sha256(self.exe),
            game=self.game,cache=self.root/'candidate-cache',baseline_cache=self.baseline,
            stage=self.root/'fresh-stage',release='v1.2.1')
        self.assertEqual(profile['initial_data_files'],[])
        self.assertTrue(Path(profile['data']).is_dir())
        self.assertEqual(backend.plan(profile)['settings'],[])
        self.assertIn('No bundled save or private checkpoint',profile['save_provenance'])
    def test_v123_release_is_pinned_and_clean_package_retains_blackwell_pack(self):
        import shutil
        self.v112()
        descriptor=replace(registry.get_release('v1.2.3'),executable_sha256=self.release_sha)
        versions=dict(registry.RELEASES);versions[descriptor.name]=descriptor
        with mock.patch.object(registry,'RELEASES',versions):
            fresh=self.root/'v123-release';fresh.mkdir()
            shutil.copytree(self.package/'bin',fresh/'bin')
            _,profile=backend.prepare(package=fresh,executable=self.exe,executable_sha=backend.sha256(self.exe),
                game=self.game,cache=self.root/'candidate-cache',baseline_cache=self.baseline,
                stage=self.root/'v123-stage',release='v1.2.3')
            self.assertEqual(profile['source_revision'],'eb85fe362f24b4c7379e20e68ad657e33910d0b6')
            self.assertEqual(backend.plan(profile)['release'],'v1.2.3-nvidia')
            self.assertEqual(profile['initial_data_files'],[])
            self.assertEqual(profile['omitted_shadow_files'],[])
            self.assertIn('nvidia-od/'+backend.BAD_SHADOW,{r['path']for r in profile['shader_files']})
            changed=dict(profile,source_revision='0'*40)
            with self.assertRaisesRegex(ValueError,'revision'):backend.plan(changed)
    def test_vodka_engine_requires_and_stages_its_own_complete_pack(self):
        self.exe.write_bytes(b'synthetic engine VODKA-BUILD-ID:abc-1;')
        with self.assertRaisesRegex(ValueError,'--shader-pack'):self.prepare()
        own=self.root/'own-pack';(own/'nvidia-od').mkdir(parents=True);(own/'.vodka-build').write_text('x')
        (own/backend.BAD_SHADOW).write_bytes(b'synthetic opaque artifact')
        with self.assertRaisesRegex(ValueError,'incomplete'):self.prepare(shader_pack=own)
        (own/'nvidia-od'/backend.BAD_SHADOW).write_bytes(b'synthetic OD shader')
        with self.assertRaisesRegex(ValueError,'replacement-pack'):
            self.prepare(shader_pack=own,shader_policy='translated-only')
        _,profile=self.prepare(shader_pack=own)
        self.assertEqual(profile['engine_base'],'vodka');self.assertEqual(profile['shader_pack_source'],str(own.resolve()))
        self.assertEqual({r['path']for r in profile['shader_files']},{backend.BAD_SHADOW,'nvidia-od/'+backend.BAD_SHADOW})
        self.assertEqual(profile['omitted_shadow_files'],[])
    def test_full_catalogue_is_applied_before_both_native_session_phases(self):
        _,profile=self.prepare();import larp_launch_settings
        selected=larp_launch_settings.derive(profile,{'graphics':{'upscaler':'fsr','upscaler_mode':'quality'}})
        observed=[]
        def start(p,mode,at):
            observed.append((mode,(Path(p['data'])/'TEST/settings.ini').read_text()))
            at.mkdir(parents=True);(at/'stderr.log').write_text('pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        backend.diagnostic_session(selected,self.root/'graphics-session',preload=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual([r[0] for r in observed],['preload','play'])
        self.assertTrue(all('upscaler = fsr' in text and 'upscaler_mode = quality' in text for _,text in observed))
        self.assertNotIn('LARP_UPSCALER',backend.plan(selected)['explicit_env'])
    def test_live_game_refuses_settings_writes_and_start(self):
        _,profile=self.prepare();import larp_launch_settings
        selected=larp_launch_settings.derive(profile,{'graphics':{'upscaler':'fsr'}})
        path=Path(profile['data'])/'TEST/settings.ini';before=path.read_bytes()
        with mock.patch.object(backend,'active_titles',return_value=[{'pid':123}]):
            with self.assertRaisesRegex(ValueError,'settings were not changed'):
                backend.diagnostic_session(selected,self.root/'no-live-settings',emit=lambda *_,**__:None)
        self.assertEqual(path.read_bytes(),before)
    def test_typed_custom_plan_retains_f10_and_applies_preload_and_play_equally(self):
        _,profile=self.prepare()
        path=Path(profile['data'])/'TEST/settings.ini'
        path.write_text('[picture]\nresolution = 1920x1080\nupscaler_mode = quality\nframe_generation = 2x\n')
        with self.assertRaisesRegex(ValueError,'Stock comparison'):backend.plan(profile)
        import larp_launch_settings
        selected=larp_launch_settings.derive(profile,{'console':'series-s','resolution':'2560x1440','dlss':'dlaa','framegen':'2x','input':'mnk'})
        play=backend.plan(selected);preload=backend.plan(selected,'preload')
        for name in ('LARP_RESOLUTION','LARP_UPSCALER_SCALE','LARP_FRAME_GENERATION','LARP_CONTROLS'):
            self.assertEqual(play['explicit_env'][name],preload['explicit_env'][name])
        self.assertEqual(play['explicit_env']['LARP_UPSCALER_SCALE'],'1')
        self.assertEqual(play['argv'][-4:],['--console','series-s','--','-skipToIIS'])
        self.assertNotIn('settings_policy',profile)
        saved=backend.plan(larp_launch_settings.derive(profile,{}))
        for name in ('LARP_FRAME_RATE','LARP_PROMPTS','LARP_DS_TRIGGERS'):
            self.assertNotIn(name,saved['explicit_env'])
    def test_unknown_source_release_or_package_is_rejected(self):
        _,profile=self.prepare();legacy=dict(profile);legacy.pop('release')
        self.assertEqual(backend.plan(legacy)['backend'],backend.BACKEND)
        for key,value in [('source_revision','0'*40),('backend','larp-v9'),('release','v1.1.11-nvidia')]:
            changed=dict(profile);changed[key]=value
            with self.subTest(key=key),self.assertRaises(ValueError):backend.plan(changed)
        with self.assertRaises(ValueError):registry.get_release('v1.1.11-amd')
    def test_v111_package_sha_is_not_substituted_by_v116_test_alias(self):
        with self.assertRaisesRegex(ValueError,'exact original v1.1.11-nvidia'):
            self.prepare(release='v1.1.11-nvidia')
    def test_v111_preload_refuses_writer_backlog_even_after_exit_zero(self):
        self.v111();_,profile=self.prepare(release='v1.1.11-nvidia');calls=[]
        def start(selected,mode,at):
            calls.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('INFO blobs_not_written=7 pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        with self.assertRaisesRegex(RuntimeError,'writer backlog'):
            backend.diagnostic_session(profile,self.root/'session',preload=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual(calls,['preload'])
    def test_v111_zero_writer_backlog_allows_play(self):
        self.v111();_,profile=self.prepare(release='v1.1.11-nvidia');calls=[]
        def start(selected,mode,at):
            calls.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('INFO blobs_not_written=0 pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        result=backend.diagnostic_session(profile,self.root/'session',preload=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual(calls,['preload','play']);self.assertEqual(result['release'],'v1.1.11-nvidia')
    def test_flush_budget_is_typed_bounded_preload_only_and_keeps_stock_identity(self):
        self.v111();_,profile=self.prepare(release='v1.1.11');stock=registry.get_release('v1.1.11')
        self.assertEqual(stock.preload_flush_seconds,120)
        warm=backend.plan(profile,'preload',inherited={'LARP_PRELOAD_FLUSH_S':'999999'})
        self.assertEqual(warm['explicit_env']['LARP_PRELOAD_FLUSH_S'],'600')
        self.assertEqual(warm['capabilities']['preload_flush_seconds'],600)
        self.assertIn('maximum600s',warm['capabilities']['native_preload_contract'])
        for seconds in (1,900,3600):
            selected=dict(profile,preload_flush_seconds=seconds)
            self.assertEqual(backend.plan(selected,'preload')['explicit_env']['LARP_PRELOAD_FLUSH_S'],str(seconds))
            self.assertNotIn('LARP_PRELOAD_FLUSH_S',backend.plan(selected,'play',inherited={'LARP_PRELOAD_FLUSH_S':'42'})['env'])
        for invalid in (True,False,0,3601,-1,1.5,'600',None):
            with self.subTest(invalid=invalid),self.assertRaisesRegex(ValueError,'integer'):backend.plan(dict(profile,preload_flush_seconds=invalid),'preload')
        self.assertEqual(stock.preload_flush_seconds,120)
    def test_fixed_sleep_release_keeps_its_original_contract(self):
        _,profile=self.prepare();planned=backend.plan(profile,'preload')
        self.assertNotIn('LARP_PRELOAD_FLUSH_S',planned['explicit_env'])
        self.assertIn('sleep10s',planned['capabilities']['native_preload_contract'])
        with self.assertRaisesRegex(ValueError,'does not expose'):backend.plan(dict(profile,preload_flush_seconds=600),'preload')
    def test_finalizing_cache_uses_drain_marker_and_does_not_hide_later_work(self):
        line='INFO 1.0 fps, 1000.0 ms/frame, 100 draws/frame; dropped per frame: 0 (31 being made)\n'
        marker='pipelines: every queued one is made, the title gets its input\n'
        final=backend.progress(line+marker,'v1.2.4')
        self.assertEqual(final['pending_psos_at_last_sample'],0)
        self.assertEqual(backend.preload_message(final),'Finalizing pipeline cache on disk')
        self.assertFalse(final['preload_exit_marker'])
        self.assertFalse(backend.progress(marker+line,'v1.2.4')['compilation_finished'])
        zero=backend.progress(line.replace('(31 being made)','(0 being made)'),'v1.2.4')
        self.assertFalse(zero['compilation_finished'])
    def test_session_reports_finalizing_without_duplicate_preload_or_early_play(self):
        self.v111();_,profile=self.prepare(release='v1.1.11');calls=[];events=[]
        marker='pipelines: every queued one is made, the title gets its input\n'
        def start(selected,mode,at):
            calls.append(mode);at.mkdir(parents=True)
            if mode=='preload':
                (at/'stderr.log').write_text(marker+'blobs_not_written=4000')
                return mock.Mock(poll=mock.Mock(side_effect=[None,0])),{'mode':mode}
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        def flushed(_):
            self.assertEqual(calls,['preload'])
            (self.root/'finalizing-session/preload/stderr.log').write_text(marker+'blobs_not_written=0 pipelines: preload done, leaving')
        backend.diagnostic_session(profile,self.root/'finalizing-session',preload=True,starter=start,sleep=flushed,emit=lambda text,**_:events.append(text))
        self.assertEqual(calls,['preload','play'])
        self.assertTrue(any('Finalizing pipeline cache on disk'in text for text in events))
    def test_v111_marker_without_writer_backlog_does_not_start_play(self):
        self.v111();_,profile=self.prepare(release='v1.1.11');calls=[]
        def start(selected,mode,at):
            calls.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        with self.assertRaisesRegex(RuntimeError,'writer backlog'):
            backend.diagnostic_session(profile,self.root/'session',preload=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual(calls,['preload'])
    def test_original_release_bytes_are_rechecked_during_plan(self):
        _,profile=self.prepare();self.original.write_bytes(b'wrong release')
        with self.assertRaisesRegex(ValueError,'Original release identity'):backend.plan(profile)
    def test_v111_archive_verification_is_explicit(self):
        descriptor=self.v111();archive=self.root/'release.zip';archive.write_bytes(b'synthetic archive')
        versions=dict(registry.RELEASES);versions[descriptor.name]=replace(descriptor,archive_sha256=backend.sha256(archive))
        with mock.patch.object(registry,'RELEASES',versions):
            _,profile=self.prepare(release=descriptor.name,release_archive=archive)
        self.assertTrue(profile['release_archive']['verified'])
        self.assertEqual(backend.progress('\x1b[1mblobs_not_written\x1b[0m=0','v1.1.11')['blobs_not_written'],0)
    def addon(self,profile):
        import json
        root=self.root/'addon-session';root.mkdir();payloads={};files=[]
        for key,relative in addon.PAYLOADS.items():
            path=root/relative;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(('synthetic '+key).encode())
            payloads[key]={'path':str(path),'sha256':backend.sha256(path),'bytes':path.stat().st_size}
        replacement=root/'shvi/replacement_profiles.private.json';replacement.write_text('{"synthetic":true}')
        files.append({'path':replacement.relative_to(root).as_posix(),'sha256':backend.sha256(replacement)})
        (root/'staging-manifest.private.json').write_text(json.dumps({'payloads':payloads,'files':files,'no_old_identity_receipts':True}))
        profile['projectmandy_addon']={'version':1,'enabled':True,'session':str(root),'home':str(root/'shvi'),'payloads':payloads,
            'environment':{'PROJECT_MANDY_APPEARANCE':'observe','PROJECT_MANDY_EXPERIMENTAL':'1',
                           'PROJECT_MANDY_REPLACEMENT_AUTOSTART':'0','PROJECT_MANDY_REPLACEMENT_REDIRECT':'0',
                           'PROJECT_MANDY_REPLACEMENT_PROFILE':str(replacement)}}
        return profile['projectmandy_addon']
    def test_optional_addon_is_play_only_and_exact_order_is_derived(self):
        _,profile=self.prepare();block=self.addon(profile)
        plan=backend.plan(profile,inherited={'SHVI_HOME':'bad','SHVI_OTHER':'bad'})
        env=plan['explicit_env'];self.assertTrue(plan['addon']['enabled'])
        self.assertEqual(env['PROJECTMANDY_HOST_DLLS'],block['payloads']['core']['path']+';'+block['payloads']['host_dll']['path'])
        self.assertEqual(env['SHVI_HOME'],block['home']);self.assertEqual(env['LARP_NO_MODS'],'1')
        self.assertNotIn('SHVI_OTHER',plan['env'])
        pre=backend.plan(profile,'preload',{'SHVI_HOME':'bad'})
        self.assertFalse(pre['addon']['enabled']);self.assertNotIn('SHVI_HOME',pre['env']);self.assertNotIn('PROJECTMANDY_HOST_DLLS',pre['env'])
    def test_public_release_controls_are_accepted_only_in_production_state(self):
        _,profile=self.prepare();block=self.addon(profile)
        required={'PROJECTMANDY_PUBLIC_RELEASE':'1','PROJECT_MANDY_NPC_WARDROBE_LAB':'0','PROJECT_MANDY_MODEL_REBUILD_LAB':'0'}
        block['environment'].update(required)
        plan=backend.plan(profile)
        for name,value in required.items():self.assertEqual(plan['explicit_env'][name],value)
        for name,value in required.items():
            block['environment'][name]='0' if value=='1' else '1'
            with self.subTest(name=name),self.assertRaises(ValueError):backend.plan(profile)
            block['environment'][name]=value

    def test_explicit_mandy_selection_arms_only_verified_play_addon(self):
        import larp_launch_settings
        _,profile=self.prepare();self.addon(profile)
        selected=larp_launch_settings.derive(profile,{'character':'mandy'})
        play=backend.plan(selected);preload=backend.plan(selected,'preload')
        self.assertEqual(play['env']['PROJECT_MANDY_REPLACEMENT_TARGET'],'mandy')
        self.assertEqual(play['env']['PROJECT_MANDY_REPLACEMENT_AUTOSTART'],'1')
        self.assertEqual(play['env']['PROJECT_MANDY_REPLACEMENT_REDIRECT'],'1')
        self.assertNotIn('PROJECT_MANDY_REPLACEMENT_TARGET',preload['env'])
        self.assertNotIn('launcher_settings',profile)
        off=backend.plan(larp_launch_settings.derive(profile,{'character':'off'}))
        self.assertEqual(off['env']['PROJECT_MANDY_REPLACEMENT_AUTOSTART'],'0')
        self.assertEqual(off['env']['PROJECT_MANDY_REPLACEMENT_REDIRECT'],'0')
    def test_character_choice_cannot_bypass_addon_or_vicki_profile_checks(self):
        import larp_launch_settings
        _,profile=self.prepare()
        with self.assertRaisesRegex(ValueError,'configured ProjectMandy addon'):
            backend.plan(larp_launch_settings.derive(profile,{'character':'mandy'}))
        block=self.addon(profile)
        with self.assertRaisesRegex(ValueError,'qualified game build'):
            backend.plan(larp_launch_settings.derive(profile,{'character':'vicki'}))
        block['environment']['PROJECT_MANDY_REPLACEMENT_AUTOSTART']='1'
        with self.assertRaisesRegex(ValueError,'Unapproved addon environment value'):
            backend.plan(profile)
    def test_builtin_vicki_selection_does_not_require_private_profile(self):
        import larp_launch_settings
        _,profile=self.prepare();block=self.addon(profile)
        del block['environment']['PROJECT_MANDY_REPLACEMENT_PROFILE']
        selected=backend.plan(larp_launch_settings.derive(profile,{'character':'vicki'}))
        self.assertEqual(selected['explicit_env']['PROJECT_MANDY_REPLACEMENT_TARGET'],'vicki')
        self.assertEqual(selected['explicit_env']['PROJECT_MANDY_REPLACEMENT_AUTOSTART'],'1')
        self.assertEqual(selected['addon']['replacement_selection']['profile_source'],'built-in build-bound profile')
        self.assertIsNone(selected['addon']['replacement_profile'])
    def test_disabled_or_absent_addon_never_inherits_shvi(self):
        _,profile=self.prepare()
        for block in (None,{'enabled':False,'payloads':'ignored because disabled'}):
            profile['projectmandy_addon']=block
            plan=backend.plan(profile,inherited={'SHVI_HOME':'bad','SHVI_EXPERIMENTAL_VEHICLE':'1'})
            self.assertFalse(plan['addon']['enabled']);self.assertFalse(any(k.startswith('SHVI_') for k in plan['env']))
            self.assertNotIn('PROJECTMANDY_HOST_DLLS',plan['env']);self.assertEqual(plan['env']['LARP_NO_MODS'],'1')
    def test_addon_rejects_renderer_flags_log_escape_and_reordered_dlls(self):
        _,profile=self.prepare();block=self.addon(profile)
        for key,value in [('VICTORY_BUFFER_COPY','0'),('LARP_FRAME_RATE','30'),('PROJECT_MANDY_AUTO_FULL_OUTFIT','1'),
                          ('PROJECT_MANDY_HOST_LOG',str(self.root/'outside.log')),
                          ('PROJECTMANDY_HOST_DLLS',block['payloads']['host_dll']['path']+';'+block['payloads']['core']['path'])]:
            with self.subTest(key=key):
                block['environment'][key]=value
                with self.assertRaises(ValueError):backend.plan(profile)
                del block['environment'][key]
    def test_addon_rechecks_payloads_replacement_and_extra_plugins(self):
        _,profile=self.prepare();block=self.addon(profile)
        replacement=Path(block['environment']['PROJECT_MANDY_REPLACEMENT_PROFILE']);original=replacement.read_bytes()
        replacement.write_bytes(b'changed')
        with self.assertRaises(ValueError):backend.plan(profile)
        replacement.write_bytes(original)
        rogue=Path(block['home'])/'plugins/extra.asi';rogue.write_bytes(b'rogue')
        with self.assertRaises(ValueError):backend.plan(profile)
        rogue.unlink();Path(block['payloads']['trainer']['path']).write_bytes(b'changed')
        with self.assertRaises(ValueError):backend.plan(profile)
    def test_capture_is_explicit_private_diagnostic_and_never_preload(self):
        _,profile=self.prepare();profile['capture_directory']=str(self.root/'captures')
        with mock.patch('pm_runtime.PRIVATE',self.root):
            play=backend.plan(profile);self.assertEqual(play['env']['LARP_CAPTURE'],str(self.root/'captures'))
            self.assertIn('diagnostic',play['capture']['performance_qualification'])
            self.assertNotIn('LARP_CAPTURE',backend.plan(profile,'preload')['env'])
            profile['capture_directory']=str(self.package/'captures')
            with self.assertRaises(ValueError):backend.plan(profile)
    def test_native_auto_start_is_explicit_extension_and_never_enabled_for_preload(self):
        _,profile=self.prepare(auto_start=True)
        self.assertEqual(backend.plan(profile)['explicit_env']['PROJECTMANDY_SKIP_START'],'1')
        self.assertTrue(backend.plan(profile)['native_extension_required'])
        self.assertNotIn('PROJECTMANDY_SKIP_START',backend.plan(profile,'preload')['explicit_env'])
        self.assertFalse(backend.CAPABILITIES['native_auto_start'])
    def test_stock_launch_and_supported_preload_are_exact_and_clean(self):
        with mock.patch.object(backend.subprocess,'Popen') as launch:
            _,profile=self.prepare()
            dirty={'PATH':'keep','RUST_LOG':'warn','LARP_LOG':'error','VICTORY_X':'bad','vic_X':'bad','PROJECTMANDY_X':'bad','PROJECT_MANDY_X':'bad','DARNER_X':'bad','LARP_RANDOM':'bad'}
            play=backend.plan(profile,inherited=dirty);preload=backend.plan(profile,'preload',dirty)
            self.assertEqual(play['argv'][1:],['run',str(self.game/'game_scarlett_master.exe'),'--execute','--','-skipToIIS'])
            self.assertEqual(play['env']['PATH'],'keep');self.assertNotIn('VICTORY_X',play['env']);self.assertNotIn('vic_X',play['env'])
            self.assertEqual(play['env']['LARP_LOG'],'info');self.assertEqual(preload['env']['LARP_LOG'],'info')
            self.assertFalse(any(k.startswith(('PROJECTMANDY_','PROJECT_MANDY_','DARNER_')) for k in play['env']))
            self.assertNotIn('LARP_PRELOAD',play['env']);self.assertEqual(preload['env']['LARP_PRELOAD'],'1')
            self.assertFalse(preload['capabilities']['offline_warm_cli']);self.assertFalse(play['capabilities']['native_auto_start'])
            launch.assert_not_called()
    def test_private_pack_copy_omits_only_bad_shadow_and_preserves_baseline(self):
        before=backend.inventory(self.package);_,profile=self.prepare()
        self.assertEqual(backend.inventory(self.package),before)
        self.assertEqual((self.baseline/'keep').read_bytes(),b'unchanged')
        self.assertEqual({e['path'] for e in profile['shader_files']},{'abc.compute.dxil','heap-2097152/abc.compute.dxil'})
        self.assertEqual(len(profile['omitted_shadow_files']),2)
        self.assertEqual((Path(profile['data'])/'TEST/save.dat').read_bytes(),b'synthetic stock-format save')
    def test_baseline_output_and_conflicting_settings_are_rejected(self):
        with self.assertRaises(ValueError):backend.disjoint_output(self.package/'cache',self.package)
        (self.package/'data/TEST/settings.ini').write_text('[picture]\nframe_generation = 2x\n')
        with self.assertRaises(ValueError):self.prepare()
    def test_engine_pack_and_file_set_identity_are_rechecked(self):
        # An explicit camera-off choice is equivalent to the layer default,
        # so visiting F7/F10 must not prevent the next profile launch.
        path=self.package/'data/TEST/settings.ini'
        path.write_text('[picture]\nfirst_person = off\n')
        self.assertEqual(len(backend.validate_stock_settings(self.package/'data')),1)
        path.write_text('[picture]\nfirst_person = on\n')
        with self.assertRaises(ValueError):backend.validate_stock_settings(self.package/'data')
        path.write_text('[picture]\nfirst_person = default\n')
        _,profile=self.prepare();self.exe.write_bytes(b'changed')
        with self.assertRaises(ValueError):backend.plan(profile)
        self.exe.write_bytes(b'synthetic rebuilt engine');(Path(profile['shader_pack'])/backend.BAD_SHADOW).write_bytes(b'bad')
        with self.assertRaises(ValueError):backend.plan(profile)
    def test_log_counters_are_native_and_startup_is_not_durability(self):
        status=backend.progress('INFO 18.2 fps, 54.9 ms/frame (5 ms preparing), 2,166 draws/frame; dropped per frame: 0 without a host pipeline (31 being made)\n')
        self.assertEqual(status['native_fps'],18.2);self.assertEqual(status['pending_psos_at_last_sample'],31)
        self.assertEqual(status['draws_per_frame'],2166);self.assertIsNone(status['sdk_generated_fps'])
        done=backend.progress('pipelines: every queued one is made, the title gets its input\npipelines: preload done, leaving')
        self.assertTrue(done['startup_input_hold_released']);self.assertTrue(done['preload_exit_marker'])
        self.assertIn('not established',done['durable_cache_qualification'])
    def test_run_guard_prevents_start_while_title_alive(self):
        with mock.patch.object(backend,'active_titles',return_value=[{'pid':1}]),mock.patch.object(backend.subprocess,'Popen') as launch:
            with self.assertRaises(ValueError):backend.run_profile({},'play',self.root/'run')
            launch.assert_not_called()
    def test_receipt_failure_cleans_only_its_owned_child_handle(self):
        _,profile=self.prepare();child=mock.Mock(pid=123,poll=mock.Mock(return_value=None))
        with mock.patch.object(backend,'active_titles',return_value=[]),mock.patch.object(backend.subprocess,'Popen',return_value=child),mock.patch.object(backend,'identity',return_value={'created':1}),mock.patch.object(backend,'write_json',side_effect=OSError('receipt failure')):
            with self.assertRaisesRegex(OSError,'receipt failure'):backend._start(profile,'play',self.root/'run')
        child.terminate.assert_called_once_with();child.wait.assert_called_once_with(timeout=5)
    def test_supervised_preload_then_play_has_exact_order_and_no_profile_mutation(self):
        path,profile=self.prepare();original=path.read_bytes();calls=[];events=[]
        def start(selected,mode,at):
            calls.append(mode);at.mkdir(parents=True)
            (at/'stderr.log').write_text('pipelines: preload done, leaving' if mode=='preload' else '18.0 fps, 55.5 ms/frame, 2166 draws/frame; dropped per frame: 0 (0 being made)')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode,'pid':123}
        result=backend.diagnostic_session(profile,self.root/'session',preload=True,starter=start,emit=lambda line,**_:events.append(line))
        self.assertEqual(calls,['preload','play']);self.assertEqual(result['state'],'completed')
        self.assertEqual(path.read_bytes(),original);self.assertTrue(any('18.0 native FPS' in line for line in events))
    def test_supervision_requires_native_preload_marker_before_play(self):
        _,profile=self.prepare();calls=[]
        def start(selected,mode,at):
            calls.append(mode);at.mkdir(parents=True);(at/'stderr.log').write_text('exited without proof')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        with self.assertRaisesRegex(RuntimeError,'without its native preload completion marker'):
            backend.diagnostic_session(profile,self.root/'session',preload=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual(calls,['preload'])
    def test_invalid_play_addon_is_rejected_before_preload_starts(self):
        _,profile=self.prepare();profile['projectmandy_addon']={'enabled':True,'version':999}
        with mock.patch.object(backend,'_start') as start:
            with self.assertRaisesRegex(ValueError,'Unsupported addon profile version'):
                backend.diagnostic_session(profile,self.root/'invalid-session',preload=True,emit=lambda *_,**__:None)
            start.assert_not_called()
    def test_preload_only_never_starts_gameplay(self):
        _,profile=self.prepare();calls=[]
        def start(selected,mode,at):
            calls.append(mode);at.mkdir(parents=True);(at/'stdout.log').write_text('pipelines: preload done, leaving')
            return mock.Mock(poll=mock.Mock(return_value=0)),{'mode':mode}
        backend.diagnostic_session(profile,self.root/'session',preload_only=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual(calls,['preload'])
    def test_preload_exit_rereads_marker_written_after_last_poll_read(self):
        _,profile=self.prepare()
        def start(selected,mode,at):
            at.mkdir(parents=True)
            def exit_now():
                (at/'stderr.log').write_text('pipelines: preload done, leaving');return 0
            return mock.Mock(poll=exit_now),{'mode':mode}
        result=backend.diagnostic_session(profile,self.root/'session',preload_only=True,starter=start,emit=lambda *_,**__:None)
        self.assertEqual(result['state'],'completed')

if __name__=='__main__':unittest.main()
