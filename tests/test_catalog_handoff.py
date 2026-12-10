"""Game-free nonce, progress and native catalog handoff regressions."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import catalog_handoff as h


class CatalogHandoffTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name).resolve();self.job=self.root/'job';self.job.mkdir()
        self.patch=mock.patch('pm_runtime.PRIVATE',self.root);self.patch.start();self.addCleanup(self.patch.stop)
        self.nonce='a'*32;self.receipt=dict(pid=731,identity={'created':919},persistent_preparation=True,
            explicit_env={'PROJECTMANDY_CATALOG_ONLY':'1'})
        self.counts=dict(wardrobe=4,models=3,weapons=2,vehicles=1,armor=0)
        self.alive=lambda pid:self.receipt['identity'];self.now=0.

    def installed(self,**updates):
        value=dict(schema=h.SCHEMA,version=1,pid=731,nonce=self.nonce,state='installed',counts=self.counts)
        value.update(updates);h.write_json(self.job/'installed.json',value);return value

    def test_exact_counts_then_five_scalar_release_and_no_resend(self):
        h.authorize_install_only(self.receipt,self.job,self.nonce,alive=self.alive)
        with self.assertRaisesRegex(ValueError,'already authorized'):
            h.authorize_install_only(self.receipt,self.job,self.nonce,alive=self.alive)
        self.assertFalse((self.job/'release.json').exists())
        self.installed()
        self.assertEqual(h.wait_installed(self.receipt,self.job,self.nonce,self.counts,alive=self.alive)['counts']['armor'],0)
        value=h.release_installed(self.receipt,self.job,self.nonce,self.counts,alive=self.alive)
        self.assertEqual(set(value),{'schema','version','pid','nonce','state'})
        self.assertEqual(value['state'],'released')
        with self.assertRaisesRegex(ValueError,'already exists'):
            h.release_installed(self.receipt,self.job,self.nonce,self.counts,alive=self.alive)

    def test_wrong_identity_counts_and_failed_receipt_never_release(self):
        cases=[dict(pid=732),dict(nonce='b'*32),dict(counts=dict(self.counts,models=2)),dict(state='failed',reason='bad model input')]
        for update in cases:
            with self.subTest(update=update):
                self.installed(**update)
                with self.assertRaises(ValueError):h.wait_installed(self.receipt,self.job,self.nonce,self.counts,alive=self.alive)
                self.assertFalse((self.job/'release.json').exists())
        self.installed()
        with self.assertRaisesRegex(ValueError,'identity changed'):
            h.release_installed(self.receipt,self.job,self.nonce,self.counts,alive=lambda _:None)

    def test_pending_timeout_does_not_authorize_or_release(self):
        def advance(value):self.now+=value
        with self.assertRaisesRegex(TimeoutError,'pending'):
            h.wait_installed(self.receipt,self.job,self.nonce,self.counts,alive=self.alive,
                timeout=.2,clock=lambda:self.now,sleep=advance)
        self.assertFalse((self.job/'continue.json').exists());self.assertFalse((self.job/'release.json').exists())

    def test_progress_sanitized_bounded_and_rate_limited(self):
        publisher=h.ProgressPublisher(self.receipt,self.job,self.nonce,clock=lambda:self.now)
        publisher.update('mapping','Quoted "thing" at C:\\private\n\x00path',completed=2,total=7)
        first=(self.job/'progress.json').read_bytes()
        value=json.loads(first)
        self.assertEqual(value['elapsed_ms'],0);self.assertIs(type(value['elapsed_ms']),int)
        self.assertNotIn(b'\\',first);self.assertNotIn('\x00',value['message'])
        publisher.update('index','New progress')
        self.assertEqual((self.job/'progress.json').read_bytes(),first)
        self.now=1;publisher.update('index','x'*30000)
        self.assertLess((self.job/'progress.json').stat().st_size,16384)
        self.assertLessEqual(len(json.loads((self.job/'progress.json').read_text())['message']),1024)
        publisher.update('index','failure',failed=True)
        self.assertEqual(h.read_json(self.job/'progress.json')['state'],'failed')
        publisher.close()

    def test_progress_worker_is_owned_and_joins(self):
        publisher=h.ProgressPublisher(self.receipt,self.job,self.nonce).start()
        self.assertTrue(publisher.worker.is_alive());publisher.close()
        self.assertFalse(publisher.worker.is_alive())

    def test_staged_counts_include_explicit_blocked_models(self):
        home=self.root/'home';home.mkdir()
        for name,value in [('wardrobe-prepared.json',{'items':[{},{}]}),
                ('user_models.json',{'models':[{'blocked':True},{'blocked':False}]}),
                ('feature_catalogue.json',{'entries':[{'kind':'weapon'},{'kind':'vehicle'}]})]:
            h.write_json(home/name,value)
        profile={'projectmandy_addon':{'home':str(home)}}
        self.assertEqual(h.staged_counts(profile),dict(wardrobe=2,models=2,weapons=1,vehicles=1,armor=0))
        h.write_json(home/'feature_catalogue.json',{'entries':[{'kind':'invalid'}]})
        with self.assertRaisesRegex(ValueError,'unsupported domain'):h.staged_counts(profile)

    def test_generation_probe_reads_only_stamp_and_inventory(self):
        import installation_catalog as catalog
        profile=dict(game='synthetic',catalog_directory=str(self.root/'catalog-index'),catalog_mode='prepared')
        stamp=dict(mapper_version=catalog.MAPPER_VERSION,source={'title_sha256':'synthetic'},locale='en-US',
            reader_sha256=None,mapping_source={'mapper':'synthetic'},catalog_mode='prepared')
        folder=self.root/'catalog-index'/'prepared'/catalog._digest(stamp);folder.mkdir(parents=True)
        h.write_json(folder/'generation.private.json',stamp)
        # Deliberately not valid JSON: the tiny probe must not parse the catalog.
        (folder/'catalog.private.json').write_text('not yet deeply validated')
        with mock.patch.object(catalog,'archive_inventory',return_value=stamp['source']),\
                mock.patch.object(catalog,'mapping_identity',return_value=stamp['mapping_source']):
            self.assertTrue(h.cached_generation_available(profile))
            changed=dict(stamp,locale='other');h.write_json(folder/'generation.private.json',changed)
            self.assertFalse(h.cached_generation_available(profile))


if __name__=='__main__':unittest.main()
