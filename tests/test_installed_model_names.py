"""Synthetic metadata only; no game names, assets or recovered fixtures."""
from pathlib import Path
import sys,unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.model_names import model_key,xml_references,resolve_registered
class InstalledModels(unittest.TestCase):
    def test_hash_and_exact_registry_relationship(self):
        self.assertEqual(model_key('foo'),0xe271865701f54561)
        self.assertEqual(model_key('FOO'),model_key('foo'))
        source={'archive':'invented.rpf','entry':'12'}
        refs=xml_references(b'<Invented><vehicleModelName>foo</vehicleModelName><ModelName>bar</ModelName></Invented>',source)
        registry=[{'key':f'0x{model_key("foo"):016X}','model_type':5},{'key':f'0x{model_key("bar"):016X}','model_type':3}]
        result=resolve_registered(refs,registry)
        self.assertEqual(len(result['rows']),1);self.assertEqual(result['rows'][0]['internal_name'],'foo')
    def test_unregistered_and_false_name_relationships(self):
        refs=xml_references(b'<Invented><other>foo</other><ModelName>bar</ModelName></Invented>',{})
        registry=[{'key':f'0x{model_key("foo"):016X}','model_type':5}]
        result=resolve_registered(refs,registry);self.assertFalse(result['rows']);self.assertEqual(len(result['unresolved']),1)
        refs[0]['model_key']=f'0x{model_key("foo"):016X}'
        with self.assertRaises(ValueError):resolve_registered(refs,registry)
    def test_declarations_and_invalid_names_refused(self):
        with self.assertRaises(ValueError):xml_references(b'<!DOCTYPE root><root/>',{})
        with self.assertRaises(ValueError):model_key('not a model')
    def test_explicit_additional_kind_requires_exact_identity(self):
        refs=xml_references(b'<Invented><ModelName>invented_actor</ModelName></Invented>',{})
        registry=[{'key':f'0x{model_key("invented_actor"):016X}','model_type':6}]
        self.assertFalse(resolve_registered(refs,registry)['rows'])
        self.assertEqual(resolve_registered(refs,registry,model_types=(6,))['rows'][0]['internal_name'],'invented_actor')
        with self.assertRaises(ValueError):resolve_registered(refs,registry,model_types=(True,))
if __name__=='__main__':unittest.main()
