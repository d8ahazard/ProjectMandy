import hashlib
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from package import addon_payloads

class PackagePayloadChecks(unittest.TestCase):
    def test_exact_profile_payloads_only(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            host=root/'new-host.dll'; host.write_bytes(b'new host')
            trainer=root/'new-trainer.asi'; trainer.write_bytes(b'new trainer')
            profile={'payloads':{key:{'path':str(path),'sha256':hashlib.sha256(path.read_bytes()).hexdigest()}
                                  for key,path in (('host_dll',host),('trainer',trainer))}}
            profile['payloads']['core']={'path':'external dependency excluded'}
            self.assertEqual(addon_payloads(profile),{'ProjectMandyHost.dll':host,'project_mandy.asi':trainer})
            trainer.write_bytes(b'changed after qualification')
            with self.assertRaisesRegex(ValueError,'trainer'):
                addon_payloads(profile)

if __name__=='__main__':unittest.main()
