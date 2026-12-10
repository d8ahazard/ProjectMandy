"""Invented name/id records only; no recovered fixtures."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog import bundled


class BundledTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name);self.title='a'*64
        self.doc=dict(schema=bundled.SCHEMA,version=1,domain='vehicles',title_sha256=self.title,locale='und',
                      entries=[dict(key='0x0000000000000123',name='invented_ride')])
    def publish(self):
        (self.root/(self.doc['domain']+'.json')).write_text(json.dumps(self.doc),encoding='utf-8')
    def load(self):return bundled.load(self.doc['domain'],title_sha256=self.title,root=self.root)
    def test_applicable_names_and_other_installation_are_separate(self):
        self.assertEqual(self.load(),[]);self.publish();self.assertEqual(len(self.load()),1)
        self.assertEqual(bundled.load('vehicles',title_sha256='b'*64,root=self.root),[])
    def test_private_fields_duplicate_ids_and_non_ids_are_rejected(self):
        for change in ({'address':1234},{'key':'0x0'},{'name':'C:/private/table'}):
            self.doc['entries']=[dict(key='0x0000000000000123',name='invented_ride',**{})]
            self.doc['entries'][0].update(change);self.publish()
            with self.assertRaises(ValueError):self.load()
        self.doc['entries']=[dict(key='0x0000000000000123',name='invented_ride')]*2;self.publish()
        with self.assertRaises(ValueError):self.load()
    def test_clothing_base_name_is_not_color_ownership_or_fit(self):
        self.doc.update(domain='clothing',locale='en-US',entries=[dict(key='0x00000123',category='0x00000456',label='Invented shirt',scope='base_garment_key_category')]);self.publish()
        self.assertEqual(self.load()[0]['label'],'Invented shirt')
        self.assertEqual(bundled.load('clothing',title_sha256=self.title,locale='fr-FR',root=self.root),[])
        self.doc['entries'][0]['compatible']=True;self.publish()
        with self.assertRaises(ValueError):self.load()
    def test_vehicle_categories_need_explicit_bounded_evidence(self):
        self.doc['entries'][0].update(category='Invented vehicle type',category_basis='Synthetic qualified model-kind predicate',model_kind=3)
        self.publish();self.assertEqual(self.load()[0]['model_kind'],3)
        del self.doc['entries'][0]['category_basis'];self.publish()
        with self.assertRaises(ValueError):self.load()
    def test_models_require_name_and_both_id_widths_without_authority(self):
        self.doc.update(domain='models',entries=[dict(kind='ped',model_key='0x0000000000000123',name32='0x00000456',internal_name='invented_creature')]);self.publish()
        self.assertEqual(len(self.load()),1)
        self.doc['entries'][0]['pid']=123;self.publish()
        with self.assertRaises(ValueError):self.load()
    def test_duplicate_json_fields_are_not_silently_overwritten(self):
        self.publish();p=self.root/'vehicles.json';p.write_text(p.read_text()[:-1]+',"entries":[]}',encoding='utf-8')
        with self.assertRaises(ValueError):self.load()


if __name__=='__main__':unittest.main()
