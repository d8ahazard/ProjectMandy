"""Invented name reports only; no game, memory reader or extracted fixtures."""
import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.prepared_names import weapon_display_snapshot,runtime_name_source,verified_name_source


class PreparedNamesTests(unittest.TestCase):
    def report(self):
        return dict(schema=1,status='runtime_weapon_display_names',read_only=True,no_native_calls=True,
            title_sha256='synthetic-title',locale='en-US',code_profiles=[],
            rows=[dict(key='0x1',label_key='0x11',display_name='Invented Launcher',runtime_text_verified=True)],
            unresolved_keys=['0x2'],ambiguous_keys=['0x3'])
    def collect(self,value):return weapon_display_snapshot(value,{1,2,3},locale='en-US',title_sha256='synthetic-title')
    def test_exact_name_and_explicit_unresolved_ambiguous_survive_without_addresses(self):
        raw=self.report();raw.update(pid=999,address='0x1234');snapshot=self.collect(raw)
        self.assertEqual(snapshot['unresolved_keys'],['0x00000002']);self.assertEqual(snapshot['ambiguous_keys'],['0x00000003'])
        self.assertNotIn('pid',snapshot);self.assertNotIn('address',snapshot)
        source=runtime_name_source(snapshot,snapshot['rows'][0])
        self.assertTrue(verified_name_source(source,title_sha256='synthetic-title'))
        self.assertFalse(verified_name_source(source,title_sha256='other-title'))
        self.assertNotIn('archive',source) # Runtime provenance does not invent an archive.
    def test_missing_outcome_bad_locale_or_unverified_text_is_not_ready(self):
        for field,value in [('unresolved_keys',[]),('locale','other'),('code_profiles',None)]:
            report=self.report();report[field]=value
            with self.subTest(field=field),self.assertRaises(ValueError):self.collect(report)
        report=self.report();report['rows'][0]['runtime_text_verified']=False
        with self.assertRaises(ValueError):self.collect(report)
    def test_overlap_and_invented_identity_refuse(self):
        report=self.report();report['unresolved_keys']=['0x1']
        with self.assertRaises(ValueError):self.collect(report)
        report=self.report();report['rows'][0]['key']='0x4'
        with self.assertRaises(ValueError):self.collect(report)


if __name__=='__main__':unittest.main()
