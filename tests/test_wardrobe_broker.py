import sys
from pathlib import Path
import unittest
import tempfile
import json
import threading
from unittest.mock import patch
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import wardrobe_broker as broker

class BrokerChecks(unittest.TestCase):
    def test_claimed_request_permission_failure_reaches_correlated_outbox(self):
        with tempfile.TemporaryDirectory() as folder:
            run=Path(folder);home=run/'shvi';home.mkdir()
            expected={'created':456};state={'pid':123,'identity':expected,'run':str(run),'native_environment':{'SHVI_HOME':str(home)}}
            path=run/'state.json';path.write_text(json.dumps(state))
            request={'id':'123-wardrobe-permission','op':'catalog','source':'full_compatible_catalog'}
            (home/'wardrobe_request.json').write_text(json.dumps(request))
            with patch.object(sys,'argv',['broker','--state',str(path)]), \
                 patch.object(broker,'identity',side_effect=lambda pid:None if (home/'wardrobe_reply.json').exists() else expected), \
                 patch.object(broker,'load_context',side_effect=[{},PermissionError('index temporarily locked')]), \
                 patch.object(broker,'serve') as serve:
                broker.main()
            reply=json.loads((home/'wardrobe_reply.json').read_text())
            self.assertEqual(reply['id'],request['id']);self.assertFalse(reply['ok'])
            self.assertIn('could not be read',reply['error']);serve.assert_not_called()
            self.assertFalse((home/'wardrobe_request.json').exists())

    def test_blocked_metadata_request_has_bounded_correlated_timeout(self):
        release=threading.Event();tick=[0]
        job=broker.ReadOnlyJob('synthetic-request',lambda:release.wait(2),clock=lambda:tick[0])
        try:
            self.assertIsNone(job.poll());tick[0]=5
            reply=job.poll()
            self.assertEqual(reply['id'],'synthetic-request');self.assertFalse(reply['ok'])
            self.assertIn('no gameplay operation',reply['error']);self.assertTrue(job.expired)
            release.set();job.thread.join(1)
            self.assertIsNone(job.poll()) # a late result never becomes another reply
        finally:release.set();job.thread.join(1)

    def test_completed_metadata_request_preserves_exact_reply(self):
        reply={'id':'synthetic-success','ok':True,'result':{'items':[]}}
        job=broker.ReadOnlyJob(reply['id'],lambda:reply)
        job.thread.join(1)
        self.assertEqual(job.poll(),reply);self.assertFalse(job.expired)

    def test_scheduled_late_poll_accepts_work_completed_before_deadline(self):
        tick=[0];release=threading.Event();reply={'id':'scheduled-late','ok':True}
        job=broker.ReadOnlyJob(reply['id'],lambda:(release.wait(2),reply)[1],clock=lambda:tick[0])
        try:
            tick[0]=4;release.set();job.thread.join(1);tick[0]=6
            self.assertEqual(job.poll(),reply);self.assertFalse(job.expired)
        finally:release.set();job.thread.join(1)

    def test_dead_game_cannot_publish_broker_readiness(self):
        with tempfile.TemporaryDirectory()as folder:
            run=Path(folder);home=run/'shvi';home.mkdir()
            path=run/'state.json';path.write_text(json.dumps({'pid':123,'identity':{'created':456},
                'run':str(run),'native_environment':{'SHVI_HOME':str(home)}}))
            with patch.object(sys,'argv',['broker','--state',str(path)]),patch.object(broker,'load_context',return_value={}),patch.object(broker,'identity',return_value=None):
                with self.assertRaisesRegex(ValueError,'exact live game'):broker.main()
            self.assertFalse((home/'wardrobe_broker_status.json').exists())

    def test_poll_cadence_requires_exact_current_ready_epoch(self):
        state={'pid':123,'identity':{'created':134404854881012839}};tick=[0]
        base={'pid':123,'creation_filetime':'134404854881012839','epoch':'index:1'}
        status=dict(base,available=True);browse=dict(base,browse_ready=False)
        reader=lambda path:browse if path.name=='wardrobe_browse_status.json' else status
        cadence=broker.BrowseCadence(state,'private/home',clock=lambda:tick[0],reader=reader)
        self.assertEqual(cadence.interval(),.025)
        browse['browse_ready']=True;tick[0]=.5;self.assertEqual(cadence.interval(),.5)
        status['epoch']='index:2';tick[0]=1;self.assertEqual(cadence.interval(),.025)
        browse['epoch']='index:2';tick[0]=1.5;self.assertEqual(cadence.interval(),.5)

    def test_numeric_or_stale_filetime_cannot_enable_slow_polling(self):
        state={'pid':123,'identity':{'created':134404854881012839}};tick=[0]
        status={'pid':123,'creation_filetime':'134404854881012839','epoch':'index:1','available':True}
        browse=dict(status,browse_ready=True)
        cadence=broker.BrowseCadence(state,'private/home',clock=lambda:tick[0],reader=lambda path:browse if path.name.startswith('wardrobe_browse') else status)
        for field,value in [('creation_filetime',134404854881012839),('creation_filetime','134404854881012840'),('pid',124),('epoch','stale')]:
            broken=dict(browse);browse[field]=value;tick[0]+=.5;self.assertEqual(cadence.interval(),.025);browse.clear();browse.update(broken)

    def test_status_reads_are_bounded_to_twice_per_second(self):
        tick=[0];calls=[];value={'pid':1,'creation_filetime':'99','epoch':'a','available':True,'browse_ready':True}
        def read(path):calls.append(path);return value
        cadence=broker.BrowseCadence({'pid':1,'identity':{'created':99}},'home',clock=lambda:tick[0],reader=read)
        for step in range(20):tick[0]=step*.025;self.assertEqual(cadence.interval(),.5)
        self.assertEqual(len(calls),2)
        tick[0]=.5;cadence.interval();self.assertEqual(len(calls),4)

    def test_invalid_or_oversize_status_keeps_fast_warmup(self):
        with tempfile.TemporaryDirectory()as folder:
            root=Path(folder);state={'pid':1,'identity':{'created':99}}
            cadence=broker.BrowseCadence(state,root)
            self.assertEqual(cadence.interval(),.025)
            path=root/'catalog_status.json';path.write_text('x'*65537)
            with self.assertRaisesRegex(ValueError,'bound'):broker.bounded_status(path)
            path.write_text('[]')
            with self.assertRaisesRegex(ValueError,'object'):broker.bounded_status(path)

    def test_reload_propagates_fresh_owned_reports_to_served_request(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'wardrobe-context.json'
            broker.write_json(path,{'catalog_inputs':['old']})
            old=broker.load_context(path)
            broker.write_json(path,{'catalog_inputs':['fresh-current-pid']})
            with patch.object(broker,'dispatch',return_value={'ok':True}) as worker:
                broker.serve({'id':'fresh','op':'catalog','source':'owned','owner':'lucia'},broker.load_context(path,old),folder)
            self.assertEqual(worker.call_args.args[0]['catalog_inputs'],['fresh-current-pid'])

    def test_scene_publication_preserves_concurrent_owned_refresh(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'wardrobe-context.json'
            broker.write_json(path,{'catalog_inputs':['fresh-current-pid'],'owner':'jason','save_input':'frozen'})
            merged=broker.publish_scene_context(path,{'catalog_inputs':['stale'], 'owner':'lucia',
                'scene_input':'new-capture','expected_pid':123,'expected_creation':'456','scene_origin':'current'})
            self.assertEqual(merged['catalog_inputs'],['fresh-current-pid'])
            self.assertEqual(merged['owner'],'jason');self.assertEqual(merged['scene_input'],'new-capture')

    def test_owned_active_persona_overrides_default_without_changing_context(self):
        service = sys.modules['projectmandy_wardrobe.service']
        row = lambda item: {'item':item,'quantity':1,'equipped':False,'parent_guid':'0'}
        graph = {'c0000002':{'11':row(0x1234)},'c0000003':{'22':row(0x5678)}}
        save = SimpleNamespace(document=None,raw=b'synthetic',path=Path('trusted-checkpoint'))
        context = {'owner':'lucia','save_input':'trusted-checkpoint','catalog_inputs':[]}
        with patch.object(service.codec,'read_save',return_value=save) as read_save, \
             patch.object(service,'_inventory_graph',return_value=graph), \
             patch.object(service,'recovered_item_names',return_value=({},{})):
            replies = [broker.serve({'id':owner,'op':'catalog','source':'owned','owner':owner,
                'save_input':'untrusted-path','catalog_inputs':['untrusted']},context,'private/run')
                for owner in ('lucia','jason')]
        self.assertTrue(all(reply['ok'] for reply in replies))
        self.assertEqual([reply['result']['items'][0]['inventory_id'] for reply in replies],
                         ['0xc0000002','0xc0000003'])
        self.assertEqual([reply['result']['items'][0]['guid'] for reply in replies],['11','22'])
        self.assertNotEqual(replies[0]['result']['catalog_id'],replies[1]['result']['catalog_id'])
        self.assertTrue(all(call.args[0]=='trusted-checkpoint' for call in read_save.call_args_list))
        self.assertEqual(context['owner'],'lucia')

    def test_owned_explicit_unknown_persona_refuses_context_fallback(self):
        with patch.object(broker,'dispatch') as worker:
            for owner in (None,'mandy','Jason','../jason',{},1):
                with self.assertRaises(ValueError):
                    broker.serve({'id':'bad','op':'catalog','source':'owned','owner':owner},
                                 {'owner':'lucia'},'private/run')
            worker.assert_not_called()

    def test_owned_legacy_missing_persona_keeps_trusted_context_owner(self):
        with patch.object(broker,'dispatch',return_value={'ok':True}) as worker:
            broker.serve({'id':'legacy','op':'catalog','source':'owned'},
                         {'owner':'jason'},'private/run')
        self.assertEqual(worker.call_args.args[0]['owner'],'jason')

    def test_full_catalog_does_not_depend_on_active_persona(self):
        with patch.object(broker,'dispatch',return_value={'ok':True}) as worker:
            broker.serve({'id':'all','op':'catalog','source':'full_compatible_catalog','owner':'unknown'},
                         {'owner':'lucia'},'private/run')
        self.assertEqual(worker.call_args.args[0]['owner'],'lucia')

    def test_request_cannot_override_private_evidence(self):
        request={'id':'test-1','op':'catalog','source':'scene','scene_input':'untrusted',
                 'catalog_inputs':['untrusted'],'label_input':'untrusted-names','output_dir':'untrusted','limit':100}
        with patch.object(broker,'dispatch',return_value={'ok':True}) as worker:
            broker.serve(request,{'scene_input':'trusted','catalog_inputs':['trusted'],
                                 'label_input':'trusted-names'},'private/run')
        query=worker.call_args.args[0]
        self.assertEqual(query['scene_input'],'trusted')
        self.assertEqual(query['catalog_inputs'],['trusted'])
        self.assertEqual(query['label_input'],'trusted-names')
        self.assertNotIn('output_dir',query)
        self.assertEqual(query['limit'],50)

    def test_rejects_mutation_and_path_like_identifiers(self):
        for request in ({'id':'test','op':'apply'},{'id':'../escape','op':'catalog'}):
            with self.assertRaises(ValueError):broker.serve(request,{},'private/run')

    def test_snapshot_output_is_bound_to_session_and_id(self):
        with patch.object(broker,'dispatch',return_value={'ok':True}) as worker:
            broker.serve({'id':'shot-1','op':'scene_snapshot','output_dir':'other'}, {},'private/run')
        self.assertEqual(Path(worker.call_args.args[0]['output_dir']),Path('private/run/wardrobe/shot-1'))

    def test_large_replies_are_rejected(self):
        with patch.object(broker,'dispatch',return_value={'value':'x'*(1<<20)}):
            with self.assertRaises(ValueError):broker.serve({'id':'test','op':'catalog'}, {},'private/run')
        with patch.object(broker,'dispatch',return_value={'value':'x'*65536}):
            self.assertEqual(len(broker.serve({'id':'bounded-large','op':'catalog'}, {},'private/run')['value']),65536)

    def test_current_scene_capture_binds_live_identity(self):
        state={'pid':123,'identity':{'created':456},'run':'private/run','game_executable':'configured-game/game_scarlett_master.exe'}
        report={'status':'snapshot','read_only':True,'pid':123,'identity':{'created':456}}
        with patch.object(broker.subprocess,'run',return_value=SimpleNamespace(returncode=0)), patch.object(broker,'read_json',return_value=report):
            current=broker.capture_scene(state,'state.json',{'owner':'lucia'},'snap-1')
            command=broker.subprocess.run.call_args.args[0]
            self.assertEqual(command[command.index('--exe')+1],state['game_executable'])
            self.assertEqual(broker.subprocess.run.call_args.kwargs['timeout'],5)
            self.assertEqual(current['expected_pid'],123)
            self.assertEqual(current['expected_creation'],'456')
            self.assertEqual(current['owner'],'lucia')
            report['pid']=124
            with self.assertRaises(ValueError):broker.capture_scene(state,'state.json',{},'snap-2')

if __name__=='__main__':unittest.main()
