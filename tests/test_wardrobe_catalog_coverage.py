"""Synthetic exporter completeness accounting, no process or installation."""
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from wardrobe_catalog_export import coverage

class CoverageTests(unittest.TestCase):
    def row(self,**changes):return dict(metadata_complete=True,ancestry_complete=True,record_snapshot_verified=True,metadata_errors=[],**changes)
    def test_strict_clean_generation_is_complete(self):
        result=coverage([self.row()],False)
        self.assertTrue(result['registered_registry_complete']);self.assertEqual(result['rows_verified'],1)
    def test_runtime_rows_never_claim_a_simultaneous_complete_generation(self):
        result=coverage([self.row()],True)
        self.assertFalse(result['registered_registry_complete']);self.assertEqual(result['rows_discovered'],1)
        self.assertEqual(result['snapshot_mode'],'per-record-runtime')
    def test_every_failed_row_is_counted_with_reasons(self):
        good=self.row();bad=dict(good,metadata_complete=False,record_snapshot_verified=False,
            metadata_errors=[{'reason':'runtime-record-unresolved'}]);inherited=dict(good,ancestry_complete=False)
        result=coverage([good,bad,inherited],False)
        self.assertEqual((result['rows_discovered'],result['rows_verified'],result['rows_unresolved']),(3,2,2))
        self.assertEqual(result['metadata_error_occurrences'],{'runtime-record-unresolved':1})
        self.assertFalse(result['registered_registry_complete'])

if __name__=='__main__':unittest.main()
