"""Relocated catalog regressions using invented metadata and real helper imports."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from build_portable import python_package_files
PYTHON_PACKAGES = python_package_files(ROOT)


class PortableCatalogPaths(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='ProjectMandy relocated ')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.data = self.root / 'nested archive' / 'ProjectMandy' / 'Data'
        self.data.mkdir(parents=True)
        for name in PYTHON_PACKAGES:
            target = self.data / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT / name, target)
        (self.data.parent / 'ProjectMandy_Launcher.exe').write_bytes(b'invented frontend')
        self.manifest = self.data / 'portable-manifest.json'
        self.manifest.write_text(json.dumps({'schema': 'ProjectMandy.PrivatePortable', 'version': 2}))
        state = self.root / 'LocalAppData' / 'ProjectMandy'
        self.state = state
        state.mkdir(parents=True)
        self.catalog = state / 'synthetic-catalog.json'
        self.catalog.write_text(json.dumps({'rows': [{'key': '0x1001', 'category': '0x2001',
            'included_kits': [{'key': '0x1001', 'state': '0x1'}]}]}))

    def run_child(self, body, *, portable=True):
        env = {k: v for k, v in os.environ.items()
               if not k.upper().startswith(('PROJECTMANDY', 'PROJECT_MANDY', 'PYTHON', 'VICTORY', 'LARP', 'SHVI'))}
        if portable:
            env['PROJECTMANDY_PORTABLE_ROOT'] = str(self.data)
        env['PROJECTMANDY_DATA_DIR'] = str(self.state)
        prelude = ('import sys\nfrom pathlib import Path\n'
                   f'data=Path({str(self.data)!r})\n'
                   f'state=Path({str(self.state)!r})\n'
                   'sys.path.insert(0,str(data/"python"))\n'
                   'from projectmandy_wardrobe import index,service\n')
        result = subprocess.run([sys.executable, '-I', '-B', '-c', prelude + body],
                                cwd=self.root, env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result

    def assert_rejected(self, *, portable=True):
        self.run_child('''
try:
    index.prepare({'catalog_inputs':[str(data/'state/synthetic-catalog.json')]},data/'state/catalog-index')
except ValueError as error:
    assert 'outside source' in str(error), str(error)
else:
    raise AssertionError('Unverified package admitted a private index')
''', portable=portable)
        self.assertFalse((self.data / 'state/catalog-index').exists())

    def test_relocated_preparation_reuses_real_sqlite_index(self):
        self.run_child('''
context={'catalog_inputs':[str(state/'synthetic-catalog.json')]}
first,receipt=index.prepare(context,state/'catalog-index')
assert receipt['item_count']==1 and not receipt['reused'], receipt
second,reused=index.prepare(context,state/'catalog-index')
assert reused['reused'] and reused['path']==receipt['path'], reused
page=index.query(dict(second,body='current'))
assert len(page['items'])==1 and not page['catalog_complete'], page
''')

    def test_relocated_bundled_names_resolve_relative_to_the_data_folder(self):
        self.run_child('''
import json
from projectmandy_catalog.bundled import load
table=data/'data/catalogs/vehicles.json'
table.parent.mkdir(parents=True)
table.write_text(json.dumps(dict(schema='ProjectMandy.BundledMappings',version=1,domain='vehicles',title_sha256='a'*64,locale='und',entries=[dict(key='0x0000000000000001',name='invented_sedan')])))
assert load('vehicles',title_sha256='a'*64)==[dict(key='0x0000000000000001',name='invented_sedan')]
assert load('vehicles',title_sha256='b'*64)==[]
''')

    def test_snapshot_output_uses_same_portable_boundary(self):
        self.run_child('''
report={'selected_kits':[{'key':'0x1001','selected_state':'0x1'}]}
output=service.snapshot_output({'output_dir':str(state/'snapshots/one')},[{}],report,{})
assert Path(output['path']).is_file(), output
''')

    def test_payload_source_and_state_named_sibling_remain_read_only(self):
        self.run_child('''
context={'catalog_inputs':[str(state/'synthetic-catalog.json')]}
for target in (data,data/'python/unsafe',data/'tools/unsafe',data/'setup/unsafe',data/'state/unsafe',data/'state-other/unsafe',data.parent/'catalog-index'):
    try:
        index.prepare(context,target)
    except ValueError as error:
        assert 'outside source' in str(error), str(error)
    else:
        raise AssertionError('Immutable payload accepted: '+str(target))
try:
    service.snapshot_output({'output_dir':str(data/'setup/unsafe')},[{}],{'selected_kits':[]},{})
except ValueError:
    pass
else:
    raise AssertionError('Snapshot escaped writable state')
''')

    def test_environment_is_required_for_portable_exception(self):
        self.assert_rejected(portable=False)

    def test_missing_or_wrong_version_manifest_rejected(self):
        self.manifest.unlink()
        self.assert_rejected()
        self.manifest.write_text(json.dumps({'schema': 'ProjectMandy.PrivatePortable', 'version': 1}))
        self.assert_rejected()

    def test_malformed_and_non_object_manifest_rejected(self):
        for contents in ('{broken', '[]', 'null'):
            self.manifest.write_text(contents)
            self.assert_rejected()

    def test_top_level_application_required(self):
        (self.data.parent / 'ProjectMandy_Launcher.exe').unlink()
        self.assert_rejected()


if __name__ == '__main__':
    unittest.main()
