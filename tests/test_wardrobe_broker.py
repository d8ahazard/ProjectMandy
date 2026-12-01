import sys
from pathlib import Path
import unittest
import tempfile
from unittest.mock import patch
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import wardrobe_broker as broker

class BrokerChecks(unittest.TestCase):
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
        with patch.object(broker,'dispatch',return_value={'value':'x'*65536}):
            with self.assertRaises(ValueError):broker.serve({'id':'test','op':'catalog'}, {},'private/run')

    def test_current_scene_capture_binds_live_identity(self):
        state={'pid':123,'identity':{'created':456},'run':'private/run'}
        report={'status':'snapshot','read_only':True,'pid':123,'identity':{'created':456}}
        with patch.object(broker.subprocess,'run',return_value=SimpleNamespace(returncode=0)), patch.object(broker,'read_json',return_value=report):
            current=broker.capture_scene(state,'state.json',{'owner':'lucia'},'snap-1')
            self.assertEqual(current['expected_pid'],123)
            self.assertEqual(current['expected_creation'],'456')
            self.assertEqual(current['owner'],'lucia')
            report['pid']=124
            with self.assertRaises(ValueError):broker.capture_scene(state,'state.json',{},'snap-2')

if __name__=='__main__':unittest.main()
