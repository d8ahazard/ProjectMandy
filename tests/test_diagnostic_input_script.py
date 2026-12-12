"""Synthetic private PAD replay profile boundary tests. No process starts."""
import hashlib,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pm_larp_backend as b
class ReplayTests(unittest.TestCase):
 def setUp(self):
  self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
  self.path=Path(self.temp.name)/'input.txt';self.raw=b'i150s press X 150\ni150.5s stick l 0 0.15\ni151s stick l 0 0\ni600s press A 100\n';self.path.write_bytes(self.raw)
  self.profile={'diagnostic_input_script':{'path':str(self.path),'sha256':hashlib.sha256(self.raw).hexdigest()}}
  self.env={'PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE':'1'}
 def test_explicit_private_profile(self):
  out=b.diagnostic_input_script(self.profile,'play',self.env)
  self.assertEqual(out['path'],str(self.path.resolve()));self.assertEqual(out['sha256'],hashlib.sha256(self.raw).hexdigest());self.assertEqual(out['bytes'],len(self.raw))
 def test_absent_does_not_inherit(self):
  self.assertIsNone(b.diagnostic_input_script({},'play',self.env));self.assertNotIn('LARP_INPUT_SCRIPT',b.clean_environment({'LARP_INPUT_SCRIPT':str(self.path),'PATH':'kept'}))
 def test_relative_refused(self):
  self.profile['diagnostic_input_script']['path']='input.txt'
  with self.assertRaisesRegex(ValueError,'absolute'):b.diagnostic_input_script(self.profile,'play',self.env)
 def test_missing_refused(self):
  self.path.unlink()
  with self.assertRaisesRegex(ValueError,'missing'):b.diagnostic_input_script(self.profile,'play',self.env)
 def test_oversized_refused(self):
  self.path.write_bytes(b'x'*65537)
  with self.assertRaisesRegex(ValueError,'64KiB'):b.diagnostic_input_script(self.profile,'play',self.env)
 def test_no_lease_refused(self):
  with self.assertRaisesRegex(ValueError,'lease'):b.diagnostic_input_script(self.profile,'play',{})
 def test_nonplay_and_public_refused(self):
  with self.assertRaisesRegex(ValueError,'play-only'):b.diagnostic_input_script(self.profile,'preload',self.env)
  with self.assertRaisesRegex(ValueError,'Public'):b.diagnostic_input_script(self.profile,'play',dict(self.env,PROJECTMANDY_PUBLIC_RELEASE='1'))
 def test_modified_file_refused(self):
  self.path.write_bytes(self.raw+b'#changed\n')
  with self.assertRaisesRegex(ValueError,'SHA changed'):b.diagnostic_input_script(self.profile,'play',self.env)
 def test_binary_or_nul_refused(self):
  for raw in (b'\xff\xfe',b'i1s press A\0'):
   self.path.write_bytes(raw);self.profile['diagnostic_input_script']['sha256']=hashlib.sha256(raw).hexdigest()
   with self.assertRaises(ValueError):b.diagnostic_input_script(self.profile,'play',self.env)
 def test_public_packager_refuses_before_assembling(self):
  from unittest.mock import patch
  import build_portable as portable
  import json
  profile=Path(self.temp.name)/'profile.json';profile.write_text(json.dumps(self.profile))
  with patch.object(portable,'validate_helper_contracts'),self.assertRaisesRegex(ValueError,'Public release cannot include'):
   portable.assemble(source=Path(__file__).resolve().parents[1],profile=profile,frontend='unused',python_home='unused',output=Path(self.temp.name)/'out',assembly_commit='synthetic',public_release={})
class LiveInputTests(unittest.TestCase):
 def setUp(self):
  self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
  self.path=Path(self.temp.name)/'live.input'
  self.profile={'diagnostic_live_input':{'path':str(self.path)}};self.env={'PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE':'1'}
 def test_explicit_private_profile(self):
  out=b.diagnostic_live_input(self.profile,'play',self.env)
  self.assertEqual(out['path'],str(self.path.resolve()))
 def test_absent_and_inherited_are_ignored(self):
  self.assertIsNone(b.diagnostic_live_input({},'play',self.env))
  self.assertNotIn('LARP_INPUT_LIVE',b.clean_environment({'LARP_INPUT_LIVE':str(self.path),'PATH':'kept'}))
 def test_guards(self):
  with self.assertRaisesRegex(ValueError,'lease'):b.diagnostic_live_input(self.profile,'play',{})
  with self.assertRaisesRegex(ValueError,'play-only'):b.diagnostic_live_input(self.profile,'preload',self.env)
  with self.assertRaisesRegex(ValueError,'Public'):b.diagnostic_live_input(self.profile,'play',dict(self.env,PROJECTMANDY_PUBLIC_RELEASE='1'))
  with self.assertRaisesRegex(ValueError,'absolute'):b.diagnostic_live_input({'diagnostic_live_input':{'path':'live.input'}},'play',self.env)
  with self.assertRaisesRegex(ValueError,'exactly a path'):b.diagnostic_live_input({'diagnostic_live_input':{'path':str(self.path),'extra':1}},'play',self.env)
  self.path.mkdir()
  with self.assertRaisesRegex(ValueError,'not a file'):b.diagnostic_live_input(self.profile,'play',self.env)
 def test_public_packager_refuses_before_assembling(self):
  from unittest.mock import patch
  import build_portable as portable
  import json
  profile=Path(self.temp.name)/'profile.json';profile.write_text(json.dumps(self.profile))
  with patch.object(portable,'validate_helper_contracts'),self.assertRaisesRegex(ValueError,'Public release cannot include diagnostic live input'):
   portable.assemble(source=Path(__file__).resolve().parents[1],profile=profile,frontend='unused',python_home='unused',output=Path(self.temp.name)/'out',assembly_commit='synthetic',public_release={})
if __name__=='__main__':unittest.main()
