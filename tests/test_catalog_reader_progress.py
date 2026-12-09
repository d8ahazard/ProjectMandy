"""Invented reader output only; no game archives, bindings or process control."""
import json,sys,tempfile,threading,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from catalog_preparation import catalog_progress_event,reader_progress
from installation_catalog import runtime_handoff_ready,mapping_identity


class ProgressTests(unittest.TestCase):
    def test_actual_reader_counts_are_forwarded_without_inventing_completion(self):
        value=catalog_progress_event('LARP_CATALOG_PROGRESS '+json.dumps(dict(message='Archive 2 of 4',completed=2,total=4)))
        self.assertEqual((value['stage'],value['state'],value['completed'],value['total']),('catalogs','running',2,4))
        self.assertNotIn('total',catalog_progress_event('LARP_PROGRESS Inspecting invented.rpf'))
        self.assertNotIn('completed',catalog_progress_event('LARP_CATALOG_PROGRESS '+json.dumps(dict(message='No estimate',completed=8,total=2))))
        self.assertIsNone(catalog_progress_event('LARP_CATALOG_PROGRESS not json'))
        self.assertIsNone(catalog_progress_event('unrelated output'))

    def test_live_log_is_mirrored_and_thread_is_released(self):
        seen=[];received=threading.Event()
        def emit(line,**_):seen.append(line);received.set()
        with tempfile.TemporaryDirectory()as temp:
            with reader_progress(temp,emit,interval=.01,heartbeat=.05):
                Path(temp,'reader-console.private.log').write_text('LARP_PROGRESS Indexing invented.rpf\n',encoding='utf-8')
                self.assertTrue(received.wait(1))
            self.assertTrue(any('invented.rpf'in value for value in seen))
        self.assertFalse(any(t.name=='catalog-progress' for t in threading.enumerate()))

    def test_progress_supervision_is_not_a_metadata_cache_dependency(self):
        self.assertNotIn('tools/catalog_preparation.py',mapping_identity())

    def test_deferred_handoff_is_explicit_bounded_and_never_strict(self):
        archives=[{'path':'invented.rpf'}]
        report=dict(status='runtime_required',scan_policy='metadata-first',archive_directories_complete=True,
            runtime_handoff_ready=True,archive_inventory_complete=False,nested_inventory_complete=False,
            deferred_archives=[dict(archive='invented.rpf',entries=3,reason='Runtime-assisted metadata preparation')])
        self.assertTrue(runtime_handoff_ready(report,'prepared',archives))
        for mode in ('installation','qualification','legacy'):self.assertFalse(runtime_handoff_ready(report,mode,archives))
        for change in ({'archive_directories_complete':False},{'nested_inventory_complete':True},
                {'deferred_archives':report['deferred_archives']*2},
                {'deferred_archives':[dict(archive='other.rpf',entries=3,reason='Missing')]}):
            self.assertFalse(runtime_handoff_ready(dict(report,**change),'prepared',archives))


if __name__=='__main__':unittest.main()
