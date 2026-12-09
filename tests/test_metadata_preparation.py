import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from metadata_preparation import wait_ready,wait_prepared,continue_prepared,SCHEMA
from pm_runtime import PRIVATE


class MetadataPreparationTests(unittest.TestCase):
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
