import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from metadata_preparation import wait_ready,wait_prepared,continue_prepared,retry_generation_snapshot,registered_leaf_snapshot,SCHEMA
from appearance_live_probe import Refusal,BudgetReader
from pm_runtime import PRIVATE


class MetadataPreparationTests(unittest.TestCase):
    def test_stable_enumeration_does_not_advertise_unresolved_qualifiers_as_complete_metadata(self):
        good=dict(key='synthetic.good',snapshot_complete=True,record_snapshot_verified=True,
            metadata_complete=True,ancestry_complete=True,qualifier_lookup_verified=True)
        bad=dict(good,key='synthetic.unresolved',metadata_complete=False,qualifier_lookup_verified=False,
            metadata_errors=[dict(reason='unavailable-qualifier-payload')])
        report=registered_leaf_snapshot([good,bad],'synthetic-title')
        self.assertTrue(report['enumeration_complete']);self.assertFalse(report['metadata_complete'])
        self.assertFalse(report['complete']);self.assertEqual(report['rows_unresolved'],1)
        self.assertEqual(len(report['items']),2)
        self.assertEqual(report['items'][1]['metadata_errors'][0]['reason'],'unavailable-qualifier-payload')
        self.assertTrue(registered_leaf_snapshot([good],'synthetic-title')['complete'])
        self.assertFalse(registered_leaf_snapshot([dict(good,snapshot_complete=False)],'synthetic-title')['complete'])

    def test_changed_generation_discards_attempt_and_uses_fresh_read_budget(self):
        readers=[];messages=[]
        def attempt():
            reader=BudgetReader(lambda _,size:b'x'*size,budget=8,calls=1);readers.append(reader)
            reader.read(0x10000,8)
            if len(readers)==1:raise Refusal('Bucket changed during snapshot; discard graph')
            return {'synthetic':'stable'}
        self.assertEqual(retry_generation_snapshot(attempt,deadline=10,clock=lambda:0,sleep=lambda _:None,
            emit=lambda message,**_:messages.append(message)),{'synthetic':'stable'})
        self.assertEqual(len(readers),2);self.assertIsNot(readers[0],readers[1])
        self.assertEqual([r.bytes_read for r in readers],[8,8]);self.assertEqual(len(messages),1)

    def test_continual_generation_change_stops_at_four_or_deadline(self):
        changing=mock.Mock(side_effect=Refusal('Bucket changed during snapshot; discard graph'))
        with self.assertRaisesRegex(Refusal,'Bucket changed'):
            retry_generation_snapshot(changing,deadline=10,clock=lambda:0,sleep=lambda _:None)
        self.assertEqual(changing.call_count,4)
        changing.reset_mock()
        with self.assertRaisesRegex(Refusal,'Bucket changed'):
            retry_generation_snapshot(changing,deadline=.2,clock=lambda:0,sleep=lambda _:None)
        self.assertEqual(changing.call_count,1)

    def test_bad_layout_decode_pointer_budget_and_identity_errors_are_not_retried(self):
        for error in (ValueError('Mapped preparation metadata layout differs'),ValueError('Invalid qualifier encoding'),
                      Refusal('Noncanonical/null pointer or invalid size'),Refusal('Read budget exhausted'),
                      ValueError('Preparation identity changed before snapshot attempt')):
            attempt=mock.Mock(side_effect=error)
            with self.subTest(error=str(error)),self.assertRaises(type(error)):
                retry_generation_snapshot(attempt,deadline=10,clock=lambda:0,sleep=lambda _:None)
            self.assertEqual(attempt.call_count,1)

    def fixture(self,folder,**changes):
        value=dict(schema=SCHEMA,version=1,pid=731,nonce='a'*32,state='ready')
        value.update(changes);(folder/'ready.json').write_text(json.dumps(value))

    def test_exact_owned_marker(self):
        PRIVATE.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);self.fixture(folder)
            receipt=dict(mode='preload',pid=731,identity={'image':'invented.exe','created':919})
            self.assertGreater(wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity']),0)

    def test_explicit_bootstrap_mode_is_allowed_but_gameplay_is_not(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);self.fixture(folder)
            receipt=dict(mode='metadata',pid=731,identity={'image':'invented.exe','created':919})
            self.assertGreater(wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity']),0)
            receipt['mode']='play'
            with self.assertRaises(ValueError):wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity'])
            receipt['mode']='metadata'
            with self.assertRaises(ValueError):wait_ready(receipt,folder,'a'*32,timeout=181,alive=lambda p:receipt['identity'])

    def test_wrong_nonce_pid_or_process_cannot_acknowledge(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);receipt=dict(mode='preload',pid=731,identity={'image':'invented.exe','created':919})
            for changes in ({'nonce':'b'*32},{'pid':732},{'state':'exported'},{'schema':'other'}):
                self.fixture(folder,**changes)
                with self.subTest(changes=changes),self.assertRaises(ValueError):
                    wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity'])
            self.fixture(folder)
            with self.assertRaises(ValueError):wait_ready(receipt,folder,'a'*32,alive=lambda p:None)

    def test_bounded_not_ready_does_not_start_another_process(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            receipt=dict(mode='preload',pid=731,identity={'image':'invented.exe','created':919})
            moments=iter((0,0,2))
            with self.assertRaises(TimeoutError):
                wait_ready(receipt,td,'a'*32,timeout=1,alive=lambda p:receipt['identity'],clock=lambda:next(moments),sleep=lambda _:None)

    def test_persistent_play_requires_exact_two_step_ack_then_one_continuation(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);self.fixture(folder)
            receipt=dict(mode='play',persistent_preparation=True,pid=731,identity={'image':'invented.exe','created':919})
            alive=lambda _:receipt['identity']
            wait_ready(receipt,folder,'a'*32,alive=alive)
            with self.assertRaisesRegex(ValueError,'before native acknowledgement'):
                continue_prepared(receipt,folder,'a'*32,alive=alive)
            value=dict(schema=SCHEMA,version=1,pid=731,nonce='a'*32,state='exported')
            (folder/'prepared.json').write_text(json.dumps(value))
            wait_prepared(receipt,folder,'a'*32,alive=alive)
            result=continue_prepared(receipt,folder,'a'*32,alive=alive)
            self.assertEqual(result['state'],'continue');self.assertEqual(result['pid'],731)
            with self.assertRaisesRegex(ValueError,'already published'):
                continue_prepared(receipt,folder,'a'*32,alive=alive)

    def test_continuation_rejects_stale_marker_and_changed_process(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td)
            receipt=dict(mode='play',persistent_preparation=True,pid=731,identity={'image':'invented.exe','created':919})
            value=dict(schema=SCHEMA,version=1,pid=731,nonce='a'*32,state='exported')
            for changes in ({'nonce':'b'*32},{'pid':732},{'version':True},{'state':'ready'}):
                (folder/'prepared.json').write_text(json.dumps(dict(value,**changes)))
                with self.subTest(changes=changes),self.assertRaises(ValueError):
                    wait_prepared(receipt,folder,'a'*32,alive=lambda _:receipt['identity'])
                with self.subTest(changes=changes),self.assertRaises(ValueError):
                    continue_prepared(receipt,folder,'a'*32,alive=lambda _:receipt['identity'])
            with self.assertRaises(ValueError):continue_prepared(receipt,folder,'a'*32,failed=True,alive=lambda _:None)
            self.assertFalse((folder/'continue.json').exists())
            result=continue_prepared(receipt,folder,'a'*32,failed=True,alive=lambda _:receipt['identity'])
            self.assertEqual(result['state'],'failed')


if __name__=='__main__':unittest.main()
