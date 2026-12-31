"""Synthetic-only portable lifecycle and relocation checks."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
import contextlib
import io
import os
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import build_portable as builder
import portable_launch as launcher


class PortableTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.source=self.root/'source';self.source.mkdir()
        environment=patch.dict(os.environ,{'LOCALAPPDATA':str(self.root/'LocalAppData'),'PROJECTMANDY_DATA_DIR':'','PROJECTMANDY_SAVE_PICKUP':'0'})
        environment.start();self.addCleanup(environment.stop)
        for name in builder.HELPERS+builder.PYTHON_PACKAGES+builder.CREATOR_DOCUMENTS+('tools/larp_settings_catalog.json','LICENSE','NOTICE.txt'):
            p=self.source/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_text('# invented fixture\n')
        for name in builder.BUNDLED_MAPPINGS:
            p=self.source/name;p.parent.mkdir(parents=True,exist_ok=True)
            p.write_text(json.dumps(dict(schema='ProjectMandy.BundledMappings',version=1,domain=p.stem,
                title_sha256='a'*64,locale='und',entries=[])))
        self.app=self.root/'original-app';self.binary=self.create(self.app/'bin/larp.exe',b'invented executable')
        self.create(self.app/'bin/dlss/test.dll',b'invented library')
        self.front=self.create(self.app/'ProjectMandyLauncher.exe',b'invented launcher')
        self.original=self.create(self.root/'original.exe',b'invented release')
        self.shader=self.create(self.root/'shader/test.compute.dxil',b'invented shader')
        self.runtime=self.root/'cp';self.create(self.runtime/'python.exe',b'invented interpreter')
        self.create(self.runtime/'LICENSE.txt',b'invented license');self.create(self.runtime/'Lib/json/__init__.py',b'# invented stdlib')
        self.create(self.runtime/'Lib/site-packages/secret.py',b'never copy')
        self.create(self.runtime/'Lib/test/secret.py',b'never copy')
        self.bindings=self.create(self.root/'private/bindings.json',b'{"invented":true}')
        payloads={}
        for name in ('core','host_dll','trainer','native_bindings'):
            p=self.bindings if name=='native_bindings' else self.create(self.root/'private'/name,('invented '+name).encode())
            payloads[name]={'path':str(p),'sha256':launcher.digest(p),'bytes':p.stat().st_size}
        self.profile={'version':1,'release':'synthetic','backend':'synthetic','source_revision':'invented',
                      'engine':{'path':str(self.binary),'sha256':launcher.digest(self.binary)},
                      'original_release':{'path':str(self.original),'sha256':launcher.digest(self.original)},
                      'shader_pack':str(self.shader.parent),'shader_files':[{'path':self.shader.name,'sha256':launcher.digest(self.shader),'bytes':self.shader.stat().st_size}],
                      'launcher_settings':{'console':'series-x','character':'mandy','graphics':{'resolution':'2560x1440'},'performance':{}},
                      'projectmandy_addon':{'payloads':payloads,'environment':{'PROJECT_MANDY_APPEARANCE':'observe'}},
                      'save_provenance':{'secret':'not packaged'},'wardrobe_context':'secret-scan'}
        self.profile_path=self.root/'profile.json';launcher.write(self.profile_path,self.profile)
        self.game=self.root/'game';self.create(self.game/'game_scarlett_master.exe',b'invented game')
        self.create(self.game/'MicrosoftGame.config',b'<Game><TitleId>1234ABCD</TitleId></Game>')
        self.config={'game_directory':str(self.game),'state_root':str(self.root/'state'),'native_bindings':str(self.bindings)}
        self.bundle=self.root/'bundle'

    def create(self,p,data):p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data);return p

    def assemble(self):
        result=builder.assemble(source=self.source,profile=self.profile_path,frontend=self.front,python_home=self.runtime,
                                output=self.bundle,assembly_commit='synthetic-commit',config_overrides=self.config)
        # UI-selected local preferences are mutable, never build-machine paths.
        launcher.write(self.bundle/'Data/portable-settings.json',self.config)
        return result

    def public_inputs(self):
        import types
        reader=self.create(self.root/'reader/catalog.exe',b'invented local reader')
        for name in ('NOTICE.md','LICENSE.forge9','LICENSE.sixng'):
            self.create(self.source/'tools/catalog_reader'/name,b'invented reader license')
        self.profile.update(installation_catalog_reader={'path':str(reader),'sha256':launcher.digest(reader)},shader_policy='translated-only')
        self.profile.pop('shader_pack');self.profile.pop('shader_files');launcher.write(self.profile_path,self.profile)
        notice=self.create(self.root/'review/LICENSE.txt',b'invented approved license')
        return {'components':[{'name':'invented-distribution','license':'invented-test-license','redistributable':True,
            'notice':{'path':str(notice),'sha256':launcher.digest(notice)},
            'source':{'url':'https://example.invalid/source/1234567','revision':'1234567'},
            'payloads':['app/bin','identity','payload','python-runtime','ProjectMandy_Launcher.exe']}]}

    def assemble_public(self,review=None,**kwargs):
        import types
        import shipped_catalog
        review=self.public_inputs()if review is None else review
        folder=self.root/'display'
        fixtures={}
        for key,(name,_,_) in shipped_catalog.FILES.items():
            path=self.create(folder/name,b'{}')
            fixtures[key]=(name,2,launcher.digest(path))
        review['display_catalog_directory']=str(folder)
        sample = self.create(folder/'hairstyles.txt', b'sample')
        salon = patch.object(shipped_catalog, 'SALON', (sample.name, 6, launcher.digest(sample)))
        salon.start()
        self.addCleanup(salon.stop)
        patched=patch.object(shipped_catalog,'FILES',fixtures)
        patched.start();self.addCleanup(patched.stop)
        with patch('larp_release_registry.profile_release',return_value=types.SimpleNamespace(name='v1.3.0')):
            return builder.assemble(source=self.source,profile=self.profile_path,frontend=self.front,python_home=self.runtime,
                output=self.bundle,assembly_commit='synthetic-public',public_release=review,**kwargs)

    def test_public_package_is_one_app_data_with_notices_and_no_private_inputs(self):
        manifest=self.assemble_public()
        self.assertEqual(set(p.name for p in self.bundle.iterdir()),{'ProjectMandy_Launcher.exe','Data'})
        self.assertEqual(manifest['schema'],'ProjectMandy.Portable');self.assertEqual(manifest['release_version'],'v1.3.0')
        self.assertEqual(manifest['native_bindings_policy'],'licensed-scripthook-db-v1')
        self.assertEqual(manifest['private_inputs'],{});self.assertFalse((self.bundle/'Data/setup').exists())
        self.assertTrue((self.bundle/'Data/licenses/components.json').is_file())
        self.assertEqual(launcher.load(self.bundle/'Data/profile-template.json')['catalog_mode'],'prepared')
        for flag in ('auto_start','preload_pipeline_diagnostics','skin_trace'):
            self.assertFalse(launcher.load(self.bundle/'Data/profile-template.json')[flag])
        for key in builder.PATH_SETTINGS:self.assertFalse(launcher.load(self.bundle/'Data/portable-settings.json').get(key))
        self.assertNotIn('Do not redistribute',(self.bundle/'Data/README.txt').read_text())
        launcher.verify(self.bundle)
        for name in builder.BUNDLED_MAPPINGS:
            self.assertEqual((self.bundle/'Data'/name).read_bytes(),(self.source/name).read_bytes())

    def test_bundle_rejects_unreviewed_mapping_authority(self):
        table=self.source/'data/catalogs/vehicles.json';value=json.loads(table.read_text());value['process_address']='0x12345'
        table.write_text(json.dumps(value))
        with self.assertRaisesRegex(ValueError,'metadata-only schema'):self.assemble()

    def test_public_package_requires_reviewed_binary_coverage(self):
        review=self.public_inputs();review['components'][0]['payloads']=['ProjectMandy_Launcher.exe']
        with self.assertRaisesRegex(ValueError,'lacks reviewed license/source coverage'):self.assemble_public(review)

    def test_product_revision_is_separate_from_backend_and_validated_before_copy(self):
        review=self.public_inputs();review['product_version']='v1.3.0-r2'
        manifest=self.assemble_public(review)
        self.assertEqual(manifest['release_version'],'v1.3.0')
        self.assertEqual(manifest['product_version'],'v1.3.0-r2')
        self.assertEqual(manifest['sdk_version'],'0.1.0')
        self.assertTrue((self.bundle/'Data/docs/sdk/CREATOR_QUICKSTART.md').is_file())

    def test_bad_product_revision_does_not_create_a_partial_package(self):
        review=self.public_inputs();review['product_version']='../invalid'
        with self.assertRaisesRegex(ValueError,'product version'):self.assemble_public(review)
        self.assertFalse(self.bundle.exists())

    def test_public_package_rejects_private_flags_and_inputs(self):
        review=self.public_inputs()
        with self.assertRaisesRegex(ValueError,'cannot bundle private'):self.assemble_public(review,private_inputs={})
        with self.assertRaisesRegex(ValueError,'private path'):self.assemble_public(review,config_overrides={'user_models':'invented.json'})
        with self.assertRaisesRegex(ValueError,'licensed native'):self.assemble_public(review,native_bindings_policy='required-file')

    def test_public_package_rejects_unreviewed_extra_files(self):
        self.assemble_public();self.create(self.bundle/'Data/setup/unreviewed.json',b'{}')
        with self.assertRaisesRegex(ValueError,'outside its reviewed manifest'):launcher.verify(self.bundle)

    def test_public_prepare_fetches_licensed_metadata_without_private_override(self):
        import types
        self.assemble_public()
        generated=self.create(self.root/'state/native-bindings/licensed.json',b'{"invented":"licensed public metadata"}')
        import shipped_catalog
        receipt={'path':str(generated),'sha256':launcher.digest(generated),'bytes':generated.stat().st_size,
            'title_sha256':shipped_catalog.TITLE,
            'contracts_hash':'a'*64,'contract_count':10000,'coverage':'licensed-scripthook-native-database','reused':False,
            'appearance_ready':True,'unsupported_required_contracts':[],'gameplay_qualification':False,'license':'CC-BY-4.0'}
        config=dict(self.config,native_bindings='')
        with patch.dict(sys.modules,{'native_binding_preparation':types.SimpleNamespace(prepare_licensed=lambda exe,state:receipt)}):
            result=launcher.prepare(self.bundle,config)
        self.assertEqual(result['setup']['native_binding_preparation']['license'],'CC-BY-4.0')
        self.assertTrue(any('not live gameplay qualification'in value for value in result['setup']['warnings']))
        self.assertEqual(launcher.load(result['profile'])['projectmandy_addon']['payloads']['native_bindings']['sha256'],receipt['sha256'])
        with self.assertRaisesRegex(ValueError,'private prerequisite'):launcher.prepare(self.bundle,self.config)

    def test_explicit_local_generation_uses_fresh_subset_hash_and_reports_coverage(self):
        import types
        self.profile['projectmandy_addon']['payloads'].pop('native_bindings')
        launcher.write(self.profile_path,self.profile)
        manifest=builder.assemble(source=self.source,profile=self.profile_path,frontend=self.front,python_home=self.runtime,
            output=self.bundle,assembly_commit='synthetic',native_bindings_policy='qualified-local-generation-v1')
        self.assertIsNone(manifest['native_bindings_sha256'])
        self.assertEqual(manifest['native_bindings_policy'],'qualified-local-generation-v1')
        self.assertTrue((self.bundle/'Data/tools/native_binding_preparation.py').is_file())
        self.assertFalse((self.bundle/'Data/setup/native_bindings.json').exists())
        generated=self.create(self.root/'state/native-bindings/invented.json',b'{"invented":"reviewed subset"}')
        receipt={'path':str(generated),'sha256':launcher.digest(generated),'bytes':generated.stat().st_size,
                 'contracts_hash':'a'*64,'contract_count':128,'coverage':'reviewed-source-contract-subset','reused':False,
                 'appearance_ready':False,'unsupported_required_contracts':['INVENTED_UNQUALIFIED_APPEARANCE'],'gameplay_qualification':False}
        config=dict(self.config,native_bindings='');launcher.write(self.bundle/'Data/portable-settings.json',config)
        with patch.dict(sys.modules,{'native_binding_preparation':types.SimpleNamespace(prepare=lambda exe,storage:receipt)}):
            result=launcher.prepare(self.bundle)
        profile=launcher.load(result['profile']);actual=profile['projectmandy_addon']['payloads']['native_bindings']
        self.assertEqual(actual['sha256'],receipt['sha256']);self.assertNotEqual(actual['sha256'],launcher.digest(self.bindings))
        self.assertEqual(Path(actual['path']).read_bytes(),generated.read_bytes())
        self.assertEqual(result['setup']['native_binding_preparation']['contract_count'],128)
        self.assertFalse(result['setup']['native_binding_preparation']['appearance_ready'])
        self.assertEqual(result['setup']['native_binding_preparation']['unsupported_required_contracts'],['INVENTED_UNQUALIFIED_APPEARANCE'])
        self.assertTrue(any('subset' in warning for warning in result['setup']['warnings']))

    def test_generation_failure_does_not_stage_addon_payloads_or_fall_back(self):
        import types
        builder.assemble(source=self.source,profile=self.profile_path,frontend=self.front,python_home=self.runtime,
            output=self.bundle,assembly_commit='synthetic',native_bindings_policy='qualified-local-generation-v1')
        launcher.write(self.bundle/'Data/portable-settings.json',dict(self.config,native_bindings=''))
        def reject(*_):raise ValueError('Unsupported invented executable identity')
        with patch.dict(sys.modules,{'native_binding_preparation':types.SimpleNamespace(prepare=reject)}):
            with self.assertRaisesRegex(ValueError,'Unsupported invented executable'):launcher.prepare(self.bundle)
        self.assertFalse(any((self.root/'state/portable-sessions').rglob('shvi_core.dll')))
        self.assertFalse(any((self.root/'state/portable-sessions').rglob('profile.private.json')))

    def test_native_generation_policy_is_explicit_and_required_file_remains_default(self):
        self.assertEqual(launcher.resolve_native_bindings_policy({}),'required-file')
        for value in ('auto','',False,None):
            with self.subTest(value=value),self.assertRaisesRegex(ValueError,'native_bindings_policy'):
                launcher.resolve_native_bindings_policy({'native_bindings_policy':value})
        self.assemble();launcher.write(self.bundle/'Data/portable-settings.json',dict(self.config,native_bindings=''))
        with self.assertRaisesRegex(ValueError,'Trainer requires local'):launcher.prepare(self.bundle)

    def test_translated_only_package_has_no_replacement_payload_or_directory(self):
        self.profile['shader_policy']='translated-only'
        self.profile.pop('shader_pack');self.profile.pop('shader_files')
        launcher.write(self.profile_path,self.profile)
        result=self.assemble();self.assertEqual(result['shader_policy'],'translated-only')
        self.assertEqual(result['shader_files'],[]);self.assertTrue(result['warnings'])
        self.assertFalse((self.bundle/'Data/payload/shader-replace').exists())
        moved=self.root/'translated portable moved';self.bundle.rename(moved)
        spec=launcher.prepare(moved);profile=launcher.load(spec['profile'])
        self.assertEqual(profile['shader_policy'],'translated-only');self.assertIsNone(profile['shader_pack'])
        self.assertEqual(profile['shader_files'],[]);self.assertEqual(spec['environment']['LARP_SHADER_REPLACE'],'0')
        self.assertEqual(spec['setup']['shader_policy'],'translated-only');self.assertTrue(spec['setup']['warnings'])
        self.assertTrue(Path(profile['cache']).name.endswith('-translated-only'))
        self.assertFalse((self.root/'state/portable-dependencies').exists())

    def test_runtime_update_reuses_cache_without_weakening_package_identity(self):
        first=self.assemble();before=launcher.prepare(self.bundle)
        cache=Path(launcher.load(before['profile'])['cache'])
        marker=cache/'synthetic-retained-cache';marker.write_bytes(b'invented cached entry')
        self.bundle.rename(self.root/'previous-portable')
        self.binary.write_bytes(b'invented updated runtime')
        self.profile['engine']['sha256']=launcher.digest(self.binary)
        launcher.write(self.profile_path,self.profile)
        second=self.assemble();after=launcher.prepare(self.bundle)
        self.assertNotEqual(first['runtime_sha256'],second['runtime_sha256'])
        self.assertEqual(launcher.load(after['profile'])['cache'],str(cache))
        self.assertEqual(marker.read_bytes(),b'invented cached entry')
        (self.bundle/'Data/app/bin/ProjectMandy.exe').write_bytes(b'tampered runtime')
        with self.assertRaises(ValueError):launcher.verify(self.bundle)

    def test_translated_policy_cannot_relabel_a_bundled_pack(self):
        self.assemble();path=self.bundle/'Data/portable-manifest.json';manifest=launcher.load(path)
        manifest['shader_policy']='translated-only';launcher.write(path,manifest)
        with self.assertRaisesRegex(ValueError,'must not contain'):launcher.verify(self.bundle)

    def test_shader_policy_rejects_invalid_values_without_changing_default(self):
        self.assertEqual(launcher.resolve_shader_policy({}),'replacement-pack')
        for value in ('off','',False,None):
            with self.subTest(value=value),self.assertRaisesRegex(ValueError,'shader_policy'):
                launcher.resolve_shader_policy({'shader_policy':value})

    def test_relocation_and_no_private_game_data(self):
        result=self.assemble();self.assertTrue(result['files'])
        self.assertFalse((self.bundle/'Data/python-runtime/Lib/site-packages').exists())
        self.assertFalse((self.bundle/'Data/python-runtime/Lib/test').exists())
        self.assertFalse(any(p.name=='bindings.json' for p in self.bundle.rglob('*')))
        template=launcher.load(self.bundle/'Data/profile-template.json');self.assertNotIn('save_provenance',template)
        moved=self.root/'another extracted folder';self.bundle.rename(moved)
        spec=launcher.prepare(moved)
        generated=launcher.load(spec['profile'])
        self.assertEqual(Path(generated['engine']['path']),moved/'Data/app/bin/ProjectMandy.exe')
        self.assertEqual(Path(generated['data']),self.root/'state/game-data')
        self.assertEqual(Path(spec['environment']['PYTHONPYCACHEPREFIX']),self.root/'state/python-bytecode')
        self.assertEqual(Path(generated['projectmandy_addon']['home']).parent.parent,Path(spec['profile']).parent)
        self.assertNotIn(str(self.source),json.dumps(generated))
        self.assertEqual(launcher.load(moved/'Data/portable-settings.json')['game_directory'],str(self.game))

    def test_modified_binary_refused(self):
        self.assemble();(self.bundle/'Data/app/bin/ProjectMandy.exe').write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError,'payload changed'):launcher.prepare(self.bundle)

    def test_installation_reader_is_portable_and_no_index_is_bundled(self):
        reader=self.create(self.root/'compiled-reader.exe',b'invented original mapping tool')
        self.profile['installation_catalog_reader']={'path':str(reader),'sha256':launcher.digest(reader)}
        self.profile['native_trainer']=True # Old profiles migrate to standalone F4.
        launcher.write(self.profile_path,self.profile)
        for name in ('NOTICE.md','LICENSE.forge9','LICENSE.sixng'):
            self.create(self.source/'tools/catalog_reader'/name,b'invented source/license notice')
        result=self.assemble();self.assertEqual(result['catalog_reader']['sha256'],launcher.digest(reader))
        moved=self.root/'moved app';self.bundle.rename(moved)
        spec=launcher.prepare(moved);profile=launcher.load(spec['profile'])
        self.assertEqual(profile['catalog_mode'],'prepared');self.assertFalse(profile['native_trainer'])
        self.assertEqual(Path(profile['installation_catalog_reader']['path']),moved/'Data/payload/catalog-reader.exe')
        self.assertFalse(any(p.name.endswith('private.json')for p in moved.rglob('*'))) # State configured external in this legacy preference fixture.
        self.assertTrue((moved/'Data/licenses/catalog-reader/LICENSE.forge9').is_file())

    def test_no_reused_process_authority_and_settings_persist(self):
        self.assemble();first=launcher.prepare(self.bundle);path=Path(first['profile'])
        settings=self.root/'state/portable-frontend/launcher/settings.ini';settings.write_text('preload=0\n')
        second=launcher.prepare(self.bundle)
        self.assertNotEqual(first['profile'],second['profile']);self.assertEqual(settings.read_text(),'preload=0\n')
        for spec in (first,second):
            profile=launcher.load(spec['profile']);home=Path(profile['projectmandy_addon']['home'])
            self.assertFalse((home/'feature_qualification.json').exists());self.assertFalse((home/'ui_request.json').exists())

    def test_reader_does_not_override_explicit_tested_catalog_mode(self):
        reader=self.create(self.root/'compiled-reader.exe',b'invented mapping tool')
        self.profile.update(catalog_mode='legacy',installation_catalog_reader={'path':str(reader),'sha256':launcher.digest(reader)})
        launcher.write(self.profile_path,self.profile)
        for name in ('NOTICE.md','LICENSE.forge9','LICENSE.sixng'):
            self.create(self.source/'tools/catalog_reader'/name,b'invented notice')
        self.assemble();spec=launcher.prepare(self.bundle);profile=launcher.load(spec['profile'])
        self.assertEqual(profile['catalog_mode'],'legacy')
        self.assertTrue(profile['manage_addon_home'])
        self.assertEqual(profile['addon_home_state_root'],str(self.root/'state'))

    def test_no_overwrite_or_internal_state(self):
        self.assemble()
        with self.assertRaisesRegex(ValueError,'must be new'):self.assemble()
        config=dict(self.config,state_root=str(self.bundle/'data'))
        with self.assertRaisesRegex(ValueError,'immutable'):launcher.prepare(self.bundle,config)

    def test_isolated_frontend_defaults_do_not_inherit_old_preload(self):
        self.assemble()
        old=self.create(self.root/'state/portable-frontend/launcher/settings.ini',b'preload=1\n')
        selected=self.root/'state/portable-frontend-current'
        config=dict(self.config,frontend_cache_directory=str(selected))
        spec=launcher.prepare(self.bundle,config)
        self.assertEqual(Path(spec['environment']['VICTORY_CACHE_DIR']),selected)
        settings=selected/'launcher/settings.ini'
        self.assertIn('preload=0\n',settings.read_text())
        self.assertEqual(old.read_bytes(),b'preload=1\n')
        settings.write_text('preload=0\ncharacter=3\n')
        launcher.prepare(self.bundle,config)
        self.assertEqual(settings.read_text(),'preload=0\ncharacter=3\n')

    def test_frontend_cache_cannot_escape_private_state(self):
        self.assemble()
        config=dict(self.config,frontend_cache_directory=str(self.root/'elsewhere'))
        with self.assertRaisesRegex(ValueError,'inside state_root'):launcher.prepare(self.bundle,config)

    def test_wrong_external_bindings_refused(self):
        self.assemble();self.bindings.write_bytes(b'{"wrong":true}')
        with self.assertRaisesRegex(ValueError,'bindings differ'):launcher.prepare(self.bundle)

    def test_optional_layout_sanitized_and_first_settings_initialized(self):
        # Exercise the authored parser, not an invented recovered game fixture.
        self.assemble();layout=self.create(self.root/'private/menu.json',b'{"schema":1,"x":0.175,"y":0.01,"pid":123,"request":"never copy"}')
        config=dict(self.config,menu_layout=str(layout))
        first=launcher.prepare(self.bundle,config);p=Path(first['profile']);profile=launcher.load(p)
        home=Path(profile['projectmandy_addon']['home'])
        self.assertEqual(launcher.load(home/'menu_layout.json'),{'schema':1,'x':0.175,'y':0.01})
        setup=launcher.load(p.parent/'portable-setup.private.json')
        self.assertTrue(setup['settings_file_present']);self.assertIsNone(setup['limitation'])
        self.assertTrue((Path(profile['data'])/'1234ABCD/settings.ini').is_file())
        data=Path(profile['data']);self.create(data/'invented-account/settings.ini',b'[picture]\n')
        second=launcher.prepare(self.bundle,config)
        self.assertTrue(launcher.load(Path(second['profile']).parent/'portable-setup.private.json')['settings_file_present'])

    def test_missing_optional_layout_does_not_block_preparation(self):
        self.assemble();config=dict(self.config,menu_layout=str(self.root/'private/never-created-menu.json'))
        result=launcher.prepare(self.bundle,config);profile=launcher.load(Path(result['profile']))
        self.assertFalse((Path(profile['projectmandy_addon']['home'])/'menu_layout.json').exists())

    def test_invalid_or_oversize_layout_refused(self):
        self.assemble();layout=self.create(self.root/'private/menu.json',b'{"schema":1,"x":"bad","y":0.01}')
        config=dict(self.config,menu_layout=str(layout))
        with self.assertRaisesRegex(ValueError,'Invalid menu_layout'):launcher.prepare(self.bundle,config)
        layout.write_bytes(b' '*4097)
        with self.assertRaisesRegex(ValueError,'exceeds'):launcher.prepare(self.bundle,config)

    def test_path_traversal_and_shader_payload_refused(self):
        for name in ('../outside','C:/outside','foo\\bar'):
            with self.assertRaises(ValueError):launcher.member(self.bundle,name)
        self.profile['shader_files'][0]['path']='../outside'
        launcher.write(self.profile_path,self.profile)
        with self.assertRaises(ValueError):self.assemble()

    def test_new_defaults_one_app_and_shared_local_app_data(self):
        result=builder.assemble(source=self.source,profile=self.profile_path,frontend=self.front,python_home=self.runtime,
            output=self.bundle,assembly_commit='synthetic',config_overrides=self.config)
        self.assertEqual({p.name for p in self.bundle.iterdir()},{'ProjectMandy_Launcher.exe','Data'})
        self.assertEqual(result['version'],2)
        config=launcher.load(self.bundle/'Data/portable-settings.json')
        self.assertEqual(config['game_directory'],'');self.assertEqual(config['state_root'],'')
        self.assertEqual(config['native_bindings'],'')
        self.assertNotIn(str(self.root),json.dumps(config))
        config.update(enable_addon=False)
        launcher.write(self.bundle/'Data/portable-settings.json',config)
        moved=self.root/'moved new app';self.bundle.rename(moved)
        spec=launcher.prepare(moved/'Data',game_directory=str(self.game),emit_notice=False)
        profile=launcher.load(spec['profile']);state=self.root/'LocalAppData/ProjectMandy'
        self.assertEqual(Path(profile['data']),state/'game-data')
        self.assertEqual(Path(spec['frontend']),moved/'ProjectMandy_Launcher.exe')
        self.assertTrue(profile['allow_owned_home_migration'])
        self.assertIn(str(state),profile['cache']);self.assertEqual(launcher.verify(moved),launcher.verify(moved/'Data'))
        launcher.verify(moved) # New mutable files must not invalidate payload verification.
        self.assertFalse((moved/'Data/state').exists())
        with self.assertRaisesRegex(ValueError,'immutable'):launcher.external(moved/'Data/app/bin',moved/'Data')

    def test_json_prepare_contract_is_clean_and_no_environment_secrets(self):
        self.assemble();output=io.StringIO()
        with patch.dict('os.environ',{'SUPER_SECRET':'must-not-leak','PROJECTMANDY_TOKEN':'also-secret'}),contextlib.redirect_stdout(output):
            code=launcher.main(['--root',str(self.bundle/'Data'),'--game-directory',str(self.game),'--prepare-only','--json'])
        self.assertEqual(code,0);value=json.loads(output.getvalue());self.assertTrue(value['ok'])
        self.assertEqual(value['schema'],'ProjectMandy.PortablePreparation')
        self.assertNotIn('SUPER_SECRET',value['environment']);self.assertNotIn('PROJECTMANDY_TOKEN',value['environment'])
        self.assertNotIn('First-launch notice',output.getvalue())
        self.assertEqual(value['environment']['PROJECTMANDY_PORTABLE_ROOT'],str(self.bundle/'Data'))
        config,path=launcher.preferences(self.bundle/'Data')
        self.assertEqual(config['game_directory'],str(self.game))
        self.assertEqual(path,self.root/'state/portable-settings.json')

    def test_older_package_settings_do_not_block_a_public_launch(self):
        self.assemble_public();stale=launcher.preferences(self.bundle/'Data')[1]
        launcher.write(stale,{'game_directory':str(self.game),'replacement_profile':'D:/old/Data/payload/profile.json',
                              'prepared_catalog_manifest':'D:/old/manifest.json','catalog_mode':'legacy','frame_rate':60})
        errors=io.StringIO()
        with contextlib.redirect_stderr(errors):config=launcher.preferences(self.bundle/'Data')[0]
        self.assertIn('replacement_profile, prepared_catalog_manifest, catalog_mode',errors.getvalue())
        for key in ('replacement_profile','prepared_catalog_manifest'):self.assertFalse(config.get(key),key)
        self.assertIn(config.get('catalog_mode'),launcher.PUBLIC_CATALOG_MODES)
        self.assertEqual((config['frame_rate'],config['game_directory']),(60,str(self.game)),'ordinary preferences are kept')
        packaged=dict(config,replacement_profile='inside-package.json')
        with self.assertRaisesRegex(ValueError,'private prerequisite'):launcher.prepare(self.bundle,packaged)

    def test_empty_game_json_has_actionable_error_and_no_launch(self):
        self.assemble();config=dict(self.config,game_directory='');launcher.write(self.bundle/'Data/portable-settings.json',config)
        output=io.StringIO()
        with contextlib.redirect_stdout(output),patch.object(launcher.subprocess,'Popen') as spawn:
            code=launcher.main(['--root',str(self.bundle),'--prepare-only','--json'])
        self.assertEqual(code,1);self.assertEqual(json.loads(output.getvalue())['code'],'game_directory_required');spawn.assert_not_called()

    def test_private_inputs_transitive_metadata_no_scene_save_addresses(self):
        report=self.create(self.root/'private/catalog.json',json.dumps({'schema':1,'status':'runtime_wardrobe_catalogue','read_only':True,
            'pid':8,'identity':{'created':'12','image':'C:/secret/source.exe'},'title_sha256':'invented','registry_owner':0,
            'rows':[{'key':'0x12345678','category':'0x99887766','state_keys':['0x44e21c90'],
                     'address':'0x123456789','definition_pointer':'0x999999999','compatible':True,
                     'pedtype_policy':{'schema':'ProjectMandy.PedtypePolicy','version':1,'read_only':True,'no_native_calls':True,
                       'property_key':'0x3a57a0fc','mode':0,'guard_sha256':['synthetic']}}]}).encode())
        labels=self.create(self.root/'private/labels.json',b'{"schema":1,"rows":[],"source_path":"C:/private/original"}')
        context=self.create(self.root/'private/context.json',json.dumps({'catalog_inputs':[str(report)],'label_input':str(labels),
            'label_input_sha256':launcher.digest(labels),'save_input':'C:/private/save','scene_input':'C:/private/scene',
            'expected_pid':8,'expected_creation':'12','catalog_index':'C:/private/index'}).encode())
        inputs={'native_bindings':str(self.bindings),'wardrobe_context':str(context)}
        result=builder.assemble(source=self.source,profile=self.profile_path,frontend=self.front,python_home=self.runtime,
            output=self.bundle,assembly_commit='synthetic',private_inputs=inputs)
        self.assertEqual(result['distribution'],'private-only')
        self.assertTrue(all(r.get('redistributable')is False for r in result['files'] if r['path'].startswith('setup/')))
        for p in (self.bundle/'Data/setup').glob('*.json'):
            self.assertNotIn('C:/private',p.read_text());self.assertNotIn('definition_pointer',p.read_text());self.assertNotIn('address',p.read_text())
        moved=self.root/'private moved';self.bundle.rename(moved)
        spec=launcher.prepare(moved,game_directory=str(self.game),emit_notice=False);profile=launcher.load(spec['profile'])
        clean=launcher.load(profile['wardrobe_context'])
        self.assertNotIn('save_input',clean);self.assertNotIn('scene_input',clean);self.assertNotIn('expected_pid',clean)
        self.assertTrue(all(Path(p).is_file() for p in clean['catalog_inputs']))
        self.assertEqual(launcher.digest(profile['wardrobe_label_input']),profile['wardrobe_label_input_sha256'])
        semantic=launcher.load(clean['catalog_inputs'][0]);self.assertEqual(semantic['rows'][0]['pedtype_policy']['no_native_calls'],True)
        self.assertFalse(semantic['rows'][0].get('compatible',False))
        self.assertNotIn(str(self.root/'private'),json.dumps(profile))

    def test_private_fingerprint_and_frontend_tamper_rejected(self):
        wrong=self.create(self.root/'wrong.json',b'{"invented":false}')
        with self.assertRaisesRegex(ValueError,'fingerprint'):
            builder.assemble(source=self.source,profile=self.profile_path,frontend=self.front,python_home=self.runtime,
                output=self.bundle,assembly_commit='synthetic',private_inputs={'native_bindings':str(wrong)})
        other=self.root/'other';self.bundle=other;self.assemble()
        (self.bundle/'ProjectMandy_Launcher.exe').write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError,'frontend'):launcher.verify(self.bundle)

    def test_frontend_and_runtime_names_are_distinct_full_paths(self):
        self.assemble();data=self.bundle/'Data'
        self.assertTrue((self.bundle/'ProjectMandy_Launcher.exe').is_file())
        self.assertEqual((data/'app/bin/ProjectMandy.exe').read_bytes(),b'invented executable')
        self.assertFalse((self.bundle/'ProjectMandy.exe').exists());self.assertFalse((data/'app/bin/larp.exe').exists())
        path=data/'portable-manifest.json';manifest=launcher.load(path)
        self.assertEqual(manifest['frontend']['path'],'ProjectMandy_Launcher.exe')
        for name in ('app/bin/ProjectMandy.exe','Data/app/bin/ProjectMandy.exe','ProjectMandy.exe'):
            launcher.write(path,dict(manifest,frontend=dict(manifest['frontend'],path=name)))
            with self.subTest(name=name),self.assertRaisesRegex(ValueError,'frontend'):launcher.verify(self.bundle)

    def test_pre_rename_package_still_verifies_and_launches(self):
        self.assemble();data=self.bundle/'Data'
        (self.bundle/'ProjectMandy_Launcher.exe').rename(self.bundle/'ProjectMandy.exe')
        (data/'app/bin/ProjectMandy.exe').rename(data/'app/bin/larp.exe')
        path=data/'portable-manifest.json';manifest=launcher.load(path)
        manifest['frontend']['path']='ProjectMandy.exe'
        for row in manifest['files']:
            if row['path']=='app/bin/ProjectMandy.exe':row['path']='app/bin/larp.exe'
        launcher.write(path,manifest)
        launcher.verify(self.bundle)
        spec=launcher.prepare(self.bundle,emit_notice=False);profile=launcher.load(spec['profile'])
        self.assertEqual(Path(spec['frontend']),self.bundle/'ProjectMandy.exe')
        self.assertEqual(Path(profile['engine']['path']),data/'app/bin/larp.exe')
        self.assertEqual(spec['environment']['PROJECTMANDY_RUNTIME'],str(data/'app/bin/larp.exe'))

    def test_one_storage_override_drives_every_generated_location(self):
        self.assemble()
        chosen=self.root/'Chosen storage'
        with patch.dict(os.environ,{'PROJECTMANDY_DATA_DIR':str(chosen)}):
            spec=launcher.prepare(self.bundle,emit_notice=False)
        profile=launcher.load(spec['profile'])
        self.assertEqual(Path(spec['environment']['PROJECTMANDY_PRIVATE_DIR']),chosen)
        for path in (profile['cache'],profile['data'],profile['catalog_directory'],profile['wardrobe_context'] if profile.get('wardrobe_context') else spec['profile'],
                     spec['environment']['VICTORY_CACHE_DIR'],spec['environment']['VICTORY_DATA_DIR'],spec['environment']['PYTHONPYCACHEPREFIX']):
            self.assertIn(chosen,Path(path).parents)

    def test_preferences_survive_relocation_without_writing_application_files(self):
        self.assemble()
        original=(self.bundle/'Data/portable-settings.json').read_bytes()
        output=io.StringIO()
        with contextlib.redirect_stdout(output):
            code=launcher.main(['--root',str(self.bundle),'--game-directory',str(self.game),'--prepare-only','--json'])
        self.assertEqual(code,0,output.getvalue())
        self.assertEqual((self.bundle/'Data/portable-settings.json').read_bytes(),original)
        moved=self.root/'Moved again';self.bundle.rename(moved)
        preferences,path=launcher.preferences(moved)
        self.assertEqual(preferences['game_directory'],str(self.game))
        self.assertEqual(path,self.root/'state/portable-settings.json')

    def test_missing_local_app_data_is_actionable_without_silent_fallback(self):
        with patch.dict(os.environ,{'LOCALAPPDATA':'','PROJECTMANDY_DATA_DIR':''}):
            with self.assertRaisesRegex(ValueError,'PROJECTMANDY_DATA_DIR'):
                launcher.state_root(self.root,{})

    def test_private_user_models_stage_before_launch_without_process_authority(self):
        models=self.create(self.root/'models.json',json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[{'kind':'ped','label':'Invented test creature','key':'0x123456789abcdef0','category':'Animals'}]}).encode())
        self.assemble();config=dict(self.config,user_models=str(models))
        spec=launcher.prepare(self.bundle,config,emit_notice=False)
        profile=launcher.load(spec['profile']);home=Path(profile['projectmandy_addon']['home'])
        self.assertEqual(launcher.load(home/'user_models.json')['models'][0]['label'],'Invented test creature')
        self.assertEqual(launcher.load(home/'user_models.json')['models'][0]['category'],'Animals')
        row={'kind':'ped','label':'Unidentified model 0x123456789abcdef0','key':'0x123456789abcdef0','category':'x'*96}
        models.write_text(json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[row]}))
        accepted=launcher.prepare(self.bundle,config,emit_notice=False)
        accepted_home=Path(launcher.load(accepted['profile'])['projectmandy_addon']['home'])
        self.assertEqual(launcher.load(accepted_home/'user_models.json')['models'][0],row)
        family=dict(row,family_id='invented_family',family_label='Invented animal',variant_label='Female')
        models.write_text(json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[family]}))
        accepted=launcher.prepare(self.bundle,config,emit_notice=False)
        family_home=Path(launcher.load(accepted['profile'])['projectmandy_addon']['home'])
        self.assertEqual(launcher.load(family_home/'user_models.json')['models'][0],family)
        rejected=dict(family,spawn_blocked_reason='Unavailable: local actor qualification failed')
        models.write_text(json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[rejected]}))
        prepared=launcher.prepare(self.bundle,config,emit_notice=False)
        rejected_home=Path(launcher.load(prepared['profile'])['projectmandy_addon']['home'])
        self.assertEqual(launcher.load(rejected_home/'user_models.json')['models'][0],rejected)
        for reason in ('x'*385,'\u00e9'*193,'bad\nreason',127,None):
            models.write_text(json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[dict(family,spawn_blocked_reason=reason)]}))
            with self.assertRaisesRegex(ValueError,'spawn rejection'):launcher.prepare(self.bundle,config,emit_notice=False)
        for field,value in [('family_id','x'*129),('family_label','bad\nname'),('variant_label',None)]:
            bad=dict(family,**{field:value});models.write_text(json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[bad]}))
            with self.assertRaisesRegex(ValueError,'family'):launcher.prepare(self.bundle,config,emit_notice=False)
        for category in ('x'*97,'\u00e9'*49,'bad\ncategory',127,None):
            with self.subTest(category=repr(category)):
                bad=dict(row,category=category)
                models.write_text(json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[bad]}))
                with self.assertRaisesRegex(ValueError,'category'):launcher.prepare(self.bundle,config,emit_notice=False)
        models.write_text(json.dumps({'schema':'ProjectMandy.UserModels','version':1,'models':[{'kind':'ped','label':'Invented','key':'0x123456789abcdef0','pid':99}]}))
        with self.assertRaisesRegex(ValueError,'typed user model'):launcher.prepare(self.bundle,config,emit_notice=False)

    def test_old_v1_manifest_reader_remains_usable(self):
        self.assemble();data=self.bundle/'Data'
        manifest=launcher.load(data/'portable-manifest.json');manifest['version']=1
        manifest.pop('frontend');launcher.write(data/'portable-manifest.json',manifest)
        self.assertEqual(launcher.verify(data)['version'],1)
        spec=launcher.prepare(data,emit_notice=False)
        self.assertEqual(Path(spec['frontend']),data/'app/ProjectMandyLauncher.exe')


if __name__=='__main__':unittest.main()
