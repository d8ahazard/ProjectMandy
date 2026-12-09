"""Synthetic preparation/session boundary; no game files or process access."""
import json
from pathlib import Path
import sys,tempfile,unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import qualify_features as qualify
from start_feature_qualifier import catalog_binding_mode

class PreparedFeatureBinding(unittest.TestCase):
    def document(self):return {'version':1,'build':1794606036,'entries':[{'kind':'weapon','key':'0x1234','label':'Invented launcher'},{'kind':'vehicle','key':'0x3456','label':'Invented bicycle'}]}
    def test_prepared_keys_do_not_enumerate_runtime_or_rewrite_labels(self):
        with tempfile.TemporaryDirectory()as folder:
            path=Path(folder)/'feature_catalogue.json';raw=json.dumps(self.document());path.write_text(raw)
            with patch.object(qualify,'registered_weapons',side_effect=AssertionError('No gameplay discovery')):
                self.assertEqual(qualify.qualification_keys(None,None,path),[0x1234])
            self.assertEqual(path.read_text(),raw)
    def test_bad_identity_and_empty_names_reject(self):
        with tempfile.TemporaryDirectory()as folder:
            path=Path(folder)/'catalog.json'
            for key in (True,1.5,0,'not-a-key','0x100000000'):
                doc=self.document();doc['entries'][0]['key']=key;path.write_text(json.dumps(doc))
                with self.assertRaises(qualify.live.Refusal):qualify.prepared_weapon_keys(path)
            doc=self.document();doc['entries'][0]['label']='';path.write_text(json.dumps(doc))
            with self.assertRaises(qualify.live.Refusal):qualify.prepared_weapon_keys(path)
    def test_session_requires_complete_prelaunch_generation(self):
        with tempfile.TemporaryDirectory()as folder:
            home=Path(folder);(home/'feature_catalogue.json').write_text(json.dumps(self.document()))
            state={'catalog_preparation':{'mode':'installation','installation':{'state':'ready','coverage_complete':True}}}
            strict,args=catalog_binding_mode(state,home)
            self.assertTrue(strict);self.assertEqual(args,['--prepared-catalog',str(home/'feature_catalogue.json')])
            self.assertNotIn('--weapon-capture',args)
            state['catalog_preparation']['installation']['coverage_complete']=False
            with self.assertRaises(qualify.live.Refusal):catalog_binding_mode(state,home)
    def test_explicit_historical_state_preserves_legacy_protocol(self):
        self.assertEqual(catalog_binding_mode({'catalog_preparation':{'mode':'legacy'}},'unused'),(False,[]))

if __name__=='__main__':unittest.main()
