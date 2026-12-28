"""Synthetic portable trees only; WiX is not invoked."""
from pathlib import Path
import re
import sys
import tempfile
import unittest
import uuid
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import build_msi

NS={'w':'http://wixtoolset.org/schemas/v4/wxs'}


def portable(root,names):
    for name in names:
        path=Path(root,name);path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(name.encode())
    return Path(root)


class VersionMappingTests(unittest.TestCase):
    def test_revision_is_encoded_in_the_compared_build_field(self):
        self.assertEqual(build_msi.msi_version('v1.3.1-r4'),'1.3.104')
        self.assertEqual(build_msi.msi_version('v1.3.1-r5'),'1.3.105')
        self.assertEqual(build_msi.msi_version('1.3.1-r4'),'1.3.104')
        self.assertEqual(build_msi.msi_version('v1.4.0'),'1.4.0')
        self.assertEqual(build_msi.msi_version('v1.3.0-r99'),'1.3.99')

    def test_ordering_matches_release_ordering(self):
        labels=['v1.3.0-r99','v1.3.1','v1.3.1-r4','v1.3.1-r5','v1.3.2','v1.4.0','v2.0.0']
        versions=[tuple(int(x) for x in build_msi.msi_version(l).split('.')) for l in labels]
        self.assertEqual(versions,sorted(versions))
        self.assertEqual(len(set(versions)),len(versions))

    def test_unrepresentable_versions_are_refused(self):
        for label in ('','v1.3','v1.3.1-r100','v256.0.0','v1.256.0','v1.0.656','v1.3.1-beta','nightly',None):
            with self.assertRaises(build_msi.MsiError,msg=label):build_msi.msi_version(label)


class IdentityTests(unittest.TestCase):
    def test_component_guids_are_stable_and_path_derived(self):
        first=build_msi.component_guid('Data/app/bin/ProjectMandy.exe')
        self.assertEqual(first,build_msi.component_guid('Data/app/bin/ProjectMandy.exe'))
        self.assertEqual(first,build_msi.component_guid('DATA/App/Bin/PROJECTMANDY.exe'))
        self.assertNotEqual(first,build_msi.component_guid('Data/app/bin/other.exe'))
        self.assertEqual(first,str(uuid.uuid5(build_msi.UPGRADE_CODE,'component:data/app/bin/projectmandy.exe')).upper())

    def test_identifiers_are_valid_msi_identifiers(self):
        value=build_msi.identifier('f','Data/some folder/ünïcode-name.txt')
        self.assertRegex(value,r'^[A-Za-z_][A-Za-z0-9_.]{0,71}$')

    def test_upgrade_code_matches_package_source(self):
        package=ET.parse(build_msi.PACKAGE_SOURCE).getroot().find('w:Package',NS)
        self.assertEqual(uuid.UUID(package.get('UpgradeCode')),build_msi.UPGRADE_CODE)
        self.assertEqual(package.get('Scope'),'perUser')
        upgrade=package.find('w:MajorUpgrade',NS)
        self.assertEqual(upgrade.get('AllowSameVersionUpgrades'),'yes')
        self.assertTrue(upgrade.get('DowngradeErrorMessage'))

    def test_package_never_authors_the_user_data_folder(self):
        text=build_msi.PACKAGE_SOURCE.read_text(encoding='utf-8')
        body=re.sub(r'<!--.*?-->','',text,flags=re.S)
        package=ET.fromstring(text).find('w:Package',NS)
        names=[d.get('Name') for d in package.iter('{%s}Directory'%NS['w'])]
        self.assertEqual(names,['Programs','ProjectMandy'])
        self.assertNotIn('RemoveFolderEx',body)
        self.assertNotIn('RemoveFile ',body)


class FragmentTests(unittest.TestCase):
    NAMES=['ProjectMandy_Launcher.exe','Data/portable-manifest.json','Data/app/bin/ProjectMandy.exe','Data/app/bin/vcruntime140.dll',
           'Data/python-runtime/Lib/os.py','Data/docs/Read Me & notes.txt']

    def test_layout_requires_exactly_frontend_and_data(self):
        with tempfile.TemporaryDirectory() as folder:
            root=portable(folder,self.NAMES)
            self.assertEqual(build_msi.payload_files(root),sorted(self.NAMES,key=str.casefold))
            Path(folder,'state').mkdir()
            with self.assertRaises(build_msi.MsiError):build_msi.payload_files(root)

    def test_pre_rename_frontend_layout_is_not_packaged(self):
        with tempfile.TemporaryDirectory() as folder:
            root=portable(folder,['ProjectMandy.exe','Data/portable-manifest.json','Data/app/bin/larp.exe'])
            with self.assertRaisesRegex(build_msi.MsiError,'ProjectMandy_Launcher.exe'):build_msi.payload_files(root)

    def test_shortcuts_and_finish_action_target_the_launcher(self):
        text=build_msi.PACKAGE_SOURCE.read_text(encoding='utf-8')
        targets=re.findall(r'\[#([A-Za-z0-9_.]+)\]',text)
        self.assertEqual(len(targets),3)
        self.assertEqual(set(targets),{build_msi.FRONTEND_FILE_ID})

    def test_wix_variable_syntax_in_file_names_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            root=portable(folder,['ProjectMandy_Launcher.exe','Data/$(bad).txt'])
            with self.assertRaises(build_msi.MsiError):build_msi.payload_files(root)

    def test_fragment_has_one_file_per_component_and_every_folder(self):
        tree=ET.fromstring(build_msi.fragment(self.NAMES))
        group=tree.find('w:Fragment/w:ComponentGroup',NS)
        files=[]
        for component in group.findall('w:Component',NS):
            contained=component.findall('w:File',NS)
            self.assertLessEqual(len(contained),1)
            files+=contained
            key=[c for c in component if c.get('KeyPath')=='yes']
            self.assertEqual(len(key),1)
            self.assertEqual(key[0].tag,'{%s}RegistryValue'%NS['w'])
            self.assertEqual(key[0].get('Root'),'HKCU')
        sources=[f.get('Source').replace('$(var.PortableDir)\\','').replace('\\','/') for f in files]
        self.assertEqual(sorted(sources),sorted(self.NAMES))
        ids={f.get('Id'):f.get('Source') for f in files}
        self.assertEqual(ids[build_msi.FRONTEND_FILE_ID],'$(var.PortableDir)\\ProjectMandy_Launcher.exe')
        folders={d.get('Name') for d in tree.iter('{%s}Directory'%NS['w'])}
        self.assertEqual(folders,{'Data','app','bin','python-runtime','Lib','docs'})
        self.assertEqual(len(group.findall('w:Component/w:RemoveFolder',NS)),len(folders))

    def test_fragment_is_deterministic_and_order_independent(self):
        first=build_msi.fragment(self.NAMES)
        self.assertEqual(first,build_msi.fragment(list(reversed(self.NAMES))))
        guids=re.findall(r'Guid="([^"]+)"',first)
        self.assertEqual(len(guids),len(set(guids)))
        ids=[i for i in re.findall(r' Id="([^"]+)"',first) if i!='INSTALLFOLDER']
        self.assertEqual(len(ids),len(set(ids)))

    def test_existing_paths_keep_their_component_across_releases(self):
        old=build_msi.fragment(self.NAMES)
        new=build_msi.fragment([n for n in self.NAMES if n!='Data/docs/Read Me & notes.txt']+['Data/docs/new.txt'])
        component=re.compile(r'<Component Id="(c[0-9a-f]+)" Directory="[^"]+" Guid="([^"]+)">\s*<File Id="[^"]+" Source="([^"]+)"')
        before={m.group(3):m.group(2) for m in component.finditer(old)}
        after={m.group(3):m.group(2) for m in component.finditer(new)}
        for source in set(before)&set(after):self.assertEqual(before[source],after[source])
        self.assertTrue(any('new.txt' in s for s in after) and not any('Read Me' in s for s in after))

    def test_ice_summary_counts_by_severity(self):
        text=('x.msi : warning WIX1076: ICE61: This product should remove only older versions of itself.\n'
              'x.msi : warning WIX1076: ICE91: The file a\nx.msi : warning WIX1076: ICE91: The file b\n'
              'x.msi : error WIX0204: ICE64: The directory LocalProgramsFolder\n')
        self.assertEqual(build_msi.summarize_ice(text),{'error ICE64':1,'warning ICE61':1,'warning ICE91':2})


class PublicSourceTests(unittest.TestCase):
    SOURCES=('distribution/msi/ProjectMandy.wxs','tools/build_msi.py','tests/test_build_msi.py')

    def test_installer_sources_are_reviewed_and_inside_both_boundaries(self):
        import json
        import package_source
        import public_source
        reviewed={row['source'] for row in json.loads((ROOT/'distribution/public-source-files.json').read_text(encoding='utf-8'))['files']}
        listed=(ROOT/'distribution/source-files.txt').read_text(encoding='utf-8').splitlines()
        for name in self.SOURCES:
            self.assertTrue(public_source.boundary(name,source=True),name)
            self.assertTrue(package_source.boundary_allowed(name),name)
            self.assertIn(name,reviewed)
            self.assertIn(name,listed)
        self.assertFalse(public_source.boundary('distribution/msi/PortablePayload.wxs'))
        self.assertFalse(package_source.boundary_allowed('distribution/msi/other.wxs'))


if __name__=='__main__':
    unittest.main()
