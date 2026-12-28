import json,sys,tempfile,unittest
from pathlib import Path
from unittest import mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pm_addon_qualification as qualification
import pm_larp_backend as backend

class QualificationHandoffTests(unittest.TestCase):
    def test_preload_and_addon_off_never_spawn_validation(self):
        with mock.patch.object(qualification.subprocess,'Popen') as launch:
            self.assertIsNone(qualification.start({'mode':'preload','addon':{'enabled':True}}))
            self.assertIsNone(qualification.start({'mode':'play','addon':{'enabled':False}}))
            launch.assert_not_called()

    def test_play_writes_current_identity_and_starts_both_existing_validators(self):
        with tempfile.TemporaryDirectory() as temp:
            session=Path(temp)/'session';home=session/'shvi';home.mkdir(parents=True)
            receipt={'mode':'play','addon':{'enabled':True,'session':str(session),'home':str(home),'catalog_readiness':'pending'},
                     'pid':123,'identity':{'created':456,'image':'synthetic-engine'},
                     'argv':['engine','run','synthetic-game.exe'],
                     'explicit_env':{'PROJECTMANDY_HOST_DLLS':'core;host','SHVI_HOME':str(home),'PROJECT_MANDY_EXPERIMENTAL':'1'}}
            children=[mock.Mock(pid=1001),mock.Mock(pid=1002)]
            with mock.patch.object(qualification.subprocess,'Popen',side_effect=children) as launch,mock.patch.object(qualification,'identity',side_effect=lambda pid:receipt['identity']if pid==123 else {'created':789}):
                result=qualification.start(receipt)
            state=json.loads(Path(result['state_file']).read_text())
            self.assertEqual(state['identity'],receipt['identity'])
            self.assertTrue(state['qualification_capabilities_only'])
            self.assertTrue(state['qualification_wait_for_offline'])
            self.assertEqual(state['native_environment']['VICTORY_LOAD_DLLS'],'core;host')
            calls=launch.call_args_list
            self.assertTrue(calls[0].args[0][2].endswith('qualify_trainer.py'))
            self.assertTrue(calls[1].args[0][2].endswith('start_feature_qualifier.py'))
            self.assertIn('--wardrobe-candidate',calls[0].args[0]);self.assertIn('--experimental',calls[1].args[0])
            for call in calls:
                command=call.args[0]
                self.assertEqual(command[command.index('--startup-wait-seconds')+1],'14400')
            self.assertEqual(result['lifecycle_version'],2)
            self.assertEqual(result['qualification_wait_seconds'],600)
            self.assertEqual(calls[1].kwargs['env']['PROJECTMANDY_PRIVATE_DIR'],str(session.resolve()))
            self.assertEqual(calls[1].kwargs['env']['PYTHONIOENCODING'],'utf-8')

    def test_changed_process_cannot_borrow_an_old_receipt(self):
        with mock.patch.object(qualification,'identity',return_value={'created':999}),mock.patch.object(qualification.subprocess,'Popen') as launch:
            with self.assertRaisesRegex(ValueError,'identity changed'):
                qualification.start({'mode':'play','addon':{'enabled':True},'pid':123,'identity':{'created':456}})
            launch.assert_not_called()

    def test_native_launch_hands_its_actual_receipt_to_validation(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            spec={'mode':'play','argv':['engine','run','game'],'cwd':str(root),'env':{},'cache':str(root/'cache'),'capture':{'enabled':False}}
            child=mock.Mock(pid=123)
            with mock.patch.object(backend,'active_titles',return_value=[]),mock.patch.object(backend,'plan',return_value=spec),mock.patch.object(backend.subprocess,'Popen',return_value=child),mock.patch.object(backend,'identity',return_value={'created':456}),mock.patch.object(backend,'start_addon_qualification',return_value={'state':'checking'}) as start:
                _,receipt=backend._start({},'play',root/'run')
            self.assertEqual(start.call_args.args[0]['pid'],123)
            self.assertEqual(start.call_args.args[0]['identity'],{'created':456})
            self.assertEqual(receipt['qualification']['state'],'checking')

if __name__=='__main__':unittest.main()
