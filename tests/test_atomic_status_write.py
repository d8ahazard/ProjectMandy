import json,sys,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pm_runtime

class AtomicStatusChecks(unittest.TestCase):
    def test_transient_reader_lock_retries_same_snapshot(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'status.json';path.write_text('{"old":true}')
            replace=pm_runtime.os.replace;attempts=[]
            def locked(source,target):
                attempts.append(source)
                if len(attempts)<3:
                    self.assertEqual(json.loads(path.read_text()),{'old':True})
                    raise PermissionError('reader holds rename lock')
                replace(source,target)
            with patch.object(pm_runtime.os,'replace',side_effect=locked),patch.object(pm_runtime.time,'sleep'):
                pm_runtime.write_json(path,{'ready':True})
            self.assertEqual(len(set(attempts)),1)
            self.assertEqual(json.loads(path.read_text()),{'ready':True})
            self.assertEqual(list(Path(folder).glob('*.tmp')),[])

    def test_permanent_lock_is_bounded_preserves_previous_generation(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'status.json';path.write_text('{"old":true}')
            with patch.object(pm_runtime.os,'replace',side_effect=PermissionError('locked')) as replace,patch.object(pm_runtime.time,'sleep'):
                with self.assertRaises(PermissionError):pm_runtime.write_json(path,{'ready':True})
            self.assertEqual(replace.call_count,21)
            self.assertEqual(json.loads(path.read_text()),{'old':True})
            self.assertEqual(list(Path(folder).glob('*.tmp')),[])

    def test_other_io_failure_is_not_retried(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'status.json'
            with patch.object(pm_runtime.os,'replace',side_effect=OSError(28,'disk full')) as replace:
                with self.assertRaises(OSError):pm_runtime.write_json(path,{})
            self.assertEqual(replace.call_count,1)
            self.assertEqual(list(Path(folder).glob('*.tmp')),[])

if __name__=='__main__':unittest.main()
