import ctypes
import os
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from pm_runtime import PRIVATE, active_titles, identity, inventory, snapshot, write_json

class RuntimeChecks(unittest.TestCase):
    def test_process_identity_binds_creation_and_image(self):
        current = identity(os.getpid())
        self.assertIsNotNone(current)
        self.assertGreater(current['created'],0)
        self.assertEqual(Path(current['image']).name.lower(),Path(sys.executable).name.lower())
        self.assertIsNone(identity(0))

    def test_stable_snapshot_and_reject_nested_target(self):
        import tempfile
        with tempfile.TemporaryDirectory(dir=PRIVATE) as directory:
            folder = Path(directory)
            source = folder/'source'
            source.mkdir()
            (source/'0').write_bytes(b'authored synthetic save')
            receipt = snapshot(source,folder/'copy')
            self.assertEqual(receipt['files'],inventory(source))
            self.assertEqual(inventory(source),inventory(folder/'copy/data'))
            self.assertFalse(receipt['runtime_qualified'])
            with self.assertRaises(ValueError):snapshot(source,source/'nested')

    def test_host_abi_invalid_requests_preserve_win32_error(self):
        dll = PRIVATE/'host/ProjectMandyHost.dll'
        if not dll.exists():self.skipTest('Build the optional host DLL first')
        host = ctypes.CDLL(str(dll))
        host.victory_on_title_mapped.argtypes=[ctypes.c_void_p]
        host.victory_on_title_mapped.restype=ctypes.c_int
        kernel = ctypes.WinDLL('kernel32')
        kernel.SetLastError(4123)
        self.assertEqual(host.victory_on_title_mapped(None),-1)
        self.assertEqual(kernel.GetLastError(),4123)
        self.assertEqual(host.pm_get_appearance_status(None,0),0)
        self.assertEqual(host.pm_set_appearance_mode(99),-1)

    def test_reload_profile_keeps_selected_slot_and_composed_edit(self):
        import tempfile
        from reload_edit import prepare
        with tempfile.TemporaryDirectory(dir=PRIVATE) as directory:
            root=Path(directory)
            data=root/'snapshot/data'
            selected=data/'title/saves/user/scid/SARC0001~abcd/v1'
            selected.mkdir(parents=True)
            for name in ('0','1','manifest'):(selected/name).write_bytes(b'original-'+name.encode())
            other=data/'title/saves/user/scid/SARC0015~def/v1'
            other.mkdir(parents=True)
            (other/'0').write_bytes(b'other autosave')
            (data/'profile').write_bytes(b'own settings')
            from pm_runtime import sha256,read_json
            prior=selected/'0'
            edits=[]
            for i in range(2):
                edit=root/f'edit-{i}'
                (edit/'container').mkdir(parents=True)
                for name in ('0','1','manifest'):(edit/'container'/name).write_bytes(b'edited-'+str(i).encode()+name.encode())
                write_json(edit/'edit-manifest.json',{'input':str(prior),'input_sha256':sha256(prior),'output_sha256':sha256(edit/'container/0')})
                prior=edit/'container/0'
                edits.append(edit)
            profile=root/'base.json'
            write_json(profile,{'source_commit':'synthetic'})
            result=read_json(prepare({'profile_path':str(profile)},data,selected/'0',edits[-1]))
            target=Path(result['seed_data'])
            self.assertEqual((target/'profile').read_bytes(),b'own settings')
            self.assertEqual(len(list(target.glob('**/SARC*/v*/0'))),1)
            self.assertEqual(next(target.glob('**/SARC*/v*/0')).read_bytes(),b'edited-10')
            self.assertFalse(result['seed_runtime_verified'])

if __name__=='__main__':unittest.main()
