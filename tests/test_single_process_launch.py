"""Synthetic lifecycle contracts: preparation never kills/reloads the game."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pm_larp_backend as backend
import metadata_preparation as metadata
import catalog_handoff as handoff
import test_pm_larp_backend as fixtures


class SingleProcessLaunchTests(unittest.TestCase):
    setUp=fixtures.LarpAdapterTests.setUp
    prepare=fixtures.LarpAdapterTests.prepare
    addon=fixtures.LarpAdapterTests.addon

    def test_completed_preparation_reports_empty_domains_instead_of_ready(self):
        prepared={'mode':'prepared','trainer_ready':False,
                  'browser_counts':{'wardrobe':0,'weapons':45,'vehicles':319,'models':0}}
        message=backend.catalog_completion_message(prepared)
        self.assertIn('Partial catalogs:',message)
        self.assertIn('0 clothing',message);self.assertIn('319 vehicles',message)
        self.assertIn('unavailable: clothing, models',message)
        self.assertNotIn('ready',message.lower())
        # A stale complete flag cannot turn empty menus into a successful claim.
        prepared['trainer_ready']=True
        self.assertTrue(backend.catalog_completion_message(prepared).startswith('Partial catalogs:'))
        self.assertIn('not established',backend.catalog_completion_message({'mode':'prepared'}))

    def fixture(self):
        self.exe.write_bytes(b'synthetic PROJECTMANDY_PREPARE_CONTINUE PROJECTMANDY_PRELOAD_CONTINUE PROJECTMANDY_CATALOG_ONLY')
        _,profile=self.prepare();self.addon(profile)
        self.job=self.root/'metadata-job';self.job.mkdir();self.events=[];self.messages=[]
        self.child=mock.Mock();self.child.poll.return_value=0
        self.receipt=None
        return profile

    def start(self,profile,mode,at):
        self.events.append(('start',mode,profile));at.mkdir(parents=True)
        spec=backend.plan(profile,mode,catalog_pending=profile.get('_persistent_preparation') is True)
        self.receipt={k:v for k,v in spec.items() if k!='env'}
        self.receipt.update(pid=731,identity={'created':919,'image':'invented.exe'})
        if profile.get('_persistent_preparation'):
            (Path(profile['_metadata_preparation']['directory'])/'ready.json').write_text('{}')
        if profile.get('_persistent_preload'):
            (at/'stderr.log').write_text('blobs_not_written=0 pipelines: preload done, continuing in same process')
        return self.child,self.receipt

    def prepare_cold(self,profile,**kwargs):
        self.events.append('prepare')
        kwargs['emit']('LARP_STAGE '+json.dumps(dict(stage='catalogs',state='running',message='Inspecting synthetic definitions',completed=3,total=7)),flush=True)
        kwargs['runtime_prepare'](profile,self.job,'a'*32)
        kwargs['emit']('LARP_STAGE '+json.dumps(dict(stage='catalogs',state='running',message='Finalizing synthetic metadata')),flush=True)
        self.events.append('finalize')
        return dict(profile,_catalog_preparation={'mode':'installation'}),{'mode':'installation'}

    def stage(self,profile,prepared):
        self.events.append('stage')
        block=profile['projectmandy_addon']
        return dict(profile,projectmandy_addon=dict(block,environment=dict(block['environment'],
            PROJECTMANDY_CATALOG_MODE=profile.get('catalog_mode','installation'),PROJECTMANDY_NATIVE_TRAINER='0')))

    def patches(self):
        stack=__import__('contextlib').ExitStack();self.addCleanup(stack.close)
        stack.enter_context(mock.patch('pm_runtime.PRIVATE',self.root))
        stack.enter_context(mock.patch.object(backend.launch_settings,'apply_graphics'))
        stack.enter_context(mock.patch.object(backend,'stage_prepared_metadata',side_effect=self.stage))
        stack.enter_context(mock.patch('pm_larp_addon.validate_prepared_metadata',return_value={'mode':'installation'}))
        def qualify(*_):self.events.append('qualify');return {'state':'checking','synthetic_current_pid':731}
        stack.enter_context(mock.patch.object(backend,'start_addon_qualification',side_effect=qualify))
        stack.enter_context(mock.patch.object(backend.catalog_preparation,'start',side_effect=lambda *_:self.events.append('service')))
        self.cache_probe=stack.enter_context(mock.patch.object(handoff,'cached_generation_available',return_value=False))
        stack.enter_context(mock.patch.object(handoff,'ProgressPublisher'))
        stack.enter_context(mock.patch.object(handoff,'staged_counts',return_value=dict(wardrobe=7,models=3,weapons=2,vehicles=4,armor=0)))
        stack.enter_context(mock.patch.object(handoff,'wait_installed',side_effect=lambda *_,**__:self.events.append('installed')))
        stack.enter_context(mock.patch.object(handoff,'release_staged',side_effect=lambda *_,**__:self.events.append('released')))
        stack.enter_context(mock.patch.object(handoff,'authorize_install_only',side_effect=lambda *_,**__:self.events.append('install-only')))
        self.snapshot=stack.enter_context(mock.patch.object(metadata,'read_only_prepare',side_effect=lambda *_,**__:self.events.append('snapshot') or {}))
        stack.enter_context(mock.patch.object(metadata,'wait_prepared',side_effect=lambda *_:self.events.append('acknowledged')))
        stack.enter_context(mock.patch.object(metadata,'wait_ready',side_effect=lambda *_:self.events.append('pipeline-ready')))
        stack.enter_context(mock.patch.object(metadata,'continue_prepared',side_effect=lambda *_,**kw:self.events.append('failed' if kw.get('failed') else 'continue')))

    def test_cold_launch_one_normal_data_process_finalizes_before_continue(self):
        profile=self.fixture();self.patches()
        result=backend.session(profile,self.root/'run',preload=True,starter=self.start,catalog_preparer=self.prepare_cold,
            emit=lambda message,**_:self.messages.append(message))
        starts=[event for event in self.events if isinstance(event,tuple)]
        self.assertEqual(len(starts),1);self.assertEqual(starts[0][1],'play')
        selected=starts[0][2]
        self.assertEqual(selected['data'],profile['data']);self.assertFalse(selected['auto_start'])
        self.assertEqual([e for e in self.events if isinstance(e,str)],
            ['pipeline-ready','qualify','prepare','snapshot','acknowledged','finalize','stage','service','continue','released','installed'])
        self.assertEqual(self.events.count('qualify'),1)
        self.assertEqual(self.snapshot.call_args.kwargs['catalog_mode'],'installation')
        self.assertTrue(result['single_process']);self.assertEqual(len(result['receipts']),1)
        self.assertTrue(self.receipt['startup_addon']['enabled'])
        self.assertEqual(self.receipt['catalog_readiness'],'validated')
        stages=[json.loads(message[len('LARP_STAGE '):])for message in self.messages if message.startswith('LARP_STAGE ')]
        sequence=list(dict.fromkeys(event['stage']for event in stages))
        self.assertEqual(sequence,['files','pipelines','catalogs','launch'])
        ranks={'files':0,'pipelines':1,'catalogs':2,'launch':3}
        self.assertEqual([ranks[event['stage']]for event in stages],sorted(ranks[event['stage']]for event in stages))
        inspected=next(event for event in stages if event['message']=='Inspecting synthetic definitions')
        self.assertEqual((inspected['stage'],inspected['completed'],inspected['total']),('catalogs',3,7))
        self.assertEqual(next(event['stage']for event in stages if event['message']=='Finalizing synthetic metadata'),'catalogs')
        for name in ('terminate','kill','wait'):getattr(self.child,name).assert_not_called()

    def test_prepared_preview_explicitly_selects_partial_snapshot_policy(self):
        profile=self.fixture();profile['catalog_mode']='prepared';self.patches()
        with mock.patch('pm_larp_addon.validate_prepared_metadata',return_value={'mode':'prepared'}):
            backend.session(profile,self.root/'prepared',starter=self.start,catalog_preparer=self.prepare_cold,
                emit=lambda *_,**__:None)
        self.assertEqual(self.snapshot.call_args.kwargs['catalog_mode'],'prepared')
        self.assertEqual(self.events.count('snapshot'),1)

    def test_cache_hit_has_no_runtime_helper_and_preload_remains_play(self):
        for preload in (False,True):
            with self.subTest(preload=preload):
                # A separate output folder is sufficient; no callback/job is used.
                if not hasattr(self,'job'):profile=self.fixture();self.patches()
                self.events.clear();self.cache_probe.return_value=True
                def cached(selected,**_):return selected,{'mode':'installation'}
                result=backend.session(profile,self.root/('warm'+str(preload)),preload_only=preload,
                    starter=self.start,catalog_preparer=cached,emit=lambda *_,**__:None)
                starts=[e for e in self.events if isinstance(e,tuple)]
                self.assertEqual(len(starts),1);self.assertEqual(starts[0][1],'play')
                self.assertFalse(starts[0][2].get('_persistent_preload',False))
                self.assertTrue(starts[0][2]['_catalog_only'])
                self.assertEqual(self.events.count('install-only'),1)
                self.assertEqual(self.events.count('installed'),1);self.assertEqual(self.events.count('released'),1)
                self.assertNotIn('snapshot',self.events);self.assertNotIn('continue',self.events)
                self.assertTrue(result['single_process'])

    def test_metadata_failure_never_reports_ready_or_terminates_live_child(self):
        profile=self.fixture();self.patches();self.child.poll.return_value=None
        with mock.patch.object(metadata,'read_only_prepare',side_effect=ValueError('synthetic mapping failure')):
            with self.assertRaisesRegex(ValueError,'mapping failure'):
                backend.session(profile,self.root/'failure',starter=self.start,catalog_preparer=self.prepare_cold,
                    emit=lambda message,**_:self.messages.append(message))
        self.assertEqual(len([e for e in self.events if isinstance(e,tuple)]),1)
        self.assertIn('failed',self.events);self.assertNotIn('continue',self.events)
        self.assertEqual(self.events.count('qualify'),1)
        self.assertEqual(self.receipt['qualification'],{'state':'checking','synthetic_current_pid':731})
        self.assertTrue(self.receipt['qualification_started']);self.assertNotIn('service',self.events)
        self.assertFalse(any('"stage":"launch","state":"ready"' in m for m in self.messages))
        for name in ('terminate','kill','wait'):getattr(self.child,name).assert_not_called()

    def test_pending_native_install_keeps_gameplay_released_and_never_restarts(self):
        profile=self.fixture();self.patches();self.cache_probe.return_value=True
        with mock.patch.object(handoff,'wait_installed',side_effect=TimeoutError('installation still pending')):
            backend.session(profile,self.root/'pending',starter=self.start,
                catalog_preparer=lambda selected,**_:(selected,{'mode':'installation'}),emit=lambda *_,**__:None)
        self.assertEqual(self.events.count('install-only'),1);self.assertEqual(self.events.count('released'),1)
        self.assertEqual(self.receipt['catalog_installation']['state'],'failed')
        self.assertIn('pending',self.receipt['catalog_installation']['reason'])
        self.assertEqual(len([event for event in self.events if isinstance(event,tuple)]),1)
        self.assertNotIn('snapshot',self.events)
        for name in ('terminate','kill','wait'):getattr(self.child,name).assert_not_called()

    def test_corrupt_warm_generation_cannot_fall_back_to_runtime_discovery(self):
        profile=self.fixture();self.patches();self.cache_probe.return_value=True
        with self.assertRaisesRegex(ValueError,'cannot export or restart'):
            backend.session(profile,self.root/'corrupt-warm',starter=self.start,
                catalog_preparer=self.prepare_cold,emit=lambda *_,**__:None)
        self.assertNotIn('snapshot',self.events);self.assertNotIn('released',self.events)
        self.assertEqual(len([event for event in self.events if isinstance(event,tuple)]),1)

    def test_pending_display_does_not_bypass_payload_or_environment_checks(self):
        profile=self.fixture();profile['projectmandy_addon']['environment']['PROJECTMANDY_CATALOG_MODE']='installation'
        with mock.patch('pm_larp_addon.validate_prepared_metadata',side_effect=ValueError('missing index')):
            self.assertTrue(backend.plan(profile,catalog_pending=True)['addon']['enabled'])
            with self.assertRaisesRegex(ValueError,'missing index'):backend.plan(profile)
        profile['projectmandy_addon']['environment']['PROJECTMANDY_PREPARE_CONTINUE']='1'
        with self.assertRaisesRegex(ValueError,'Unapproved addon environment'):backend.plan(profile,catalog_pending=True)
        del profile['projectmandy_addon']['environment']['PROJECTMANDY_PREPARE_CONTINUE']
        Path(profile['projectmandy_addon']['payloads']['trainer']['path']).write_bytes(b'tampered')
        with self.assertRaisesRegex(ValueError,'SHA/size changed'):backend.plan(profile,catalog_pending=True)

    def test_unsupported_runtime_is_rejected_before_start(self):
        profile=self.fixture();self.exe.write_bytes(b'synthetic old engine');profile['engine']['sha256']=backend.sha256(self.exe)
        selected=dict(profile,_persistent_preparation=True,_metadata_preparation={'directory':str(self.job),'nonce':'a'*32})
        with mock.patch('pm_runtime.PRIVATE',self.root),self.assertRaisesRegex(ValueError,'single-process preparation'):
            backend.plan(selected,catalog_pending=True)

    def test_public_receipt_failure_retains_exact_child_without_cleanup_or_retry(self):
        profile=self.fixture();profile['_single_process']=True
        child=mock.Mock(pid=731,poll=mock.Mock(return_value=None))
        with mock.patch('pm_runtime.PRIVATE',self.root),mock.patch.object(backend,'active_titles',return_value=[]),\
             mock.patch.object(backend.subprocess,'Popen',return_value=child),\
             mock.patch.object(backend,'identity',return_value={'created':919,'image':'invented.exe'}),\
             mock.patch.object(backend,'write_json',side_effect=OSError('synthetic disk failure')):
            with self.assertRaises(backend.LaunchReceiptError) as caught:
                backend._start(profile,'play',self.root/'receipt-failure')
        self.assertIs(caught.exception.process,child)
        self.assertEqual(caught.exception.receipt['pid'],731)
        for name in ('terminate','kill','wait'):getattr(child,name).assert_not_called()

    def test_direct_run_uses_the_same_public_single_process_session(self):
        with mock.patch.object(backend,'session',return_value={'receipts':[{'pid':731}]}) as run:
            self.assertEqual(backend.run_profile({'synthetic':True},'preload','unused'),{'pid':731})
            run.assert_called_once_with({'synthetic':True},'unused',preload_only=True)


if __name__=='__main__':unittest.main()
