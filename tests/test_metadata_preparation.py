import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from metadata_preparation import wait_ready,SCHEMA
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


if __name__=='__main__':unittest.main()
