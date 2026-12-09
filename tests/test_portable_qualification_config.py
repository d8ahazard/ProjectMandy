"""Original portable configuration seam; synthetic package fixtures only."""
import unittest
import os
from unittest.mock import patch
from test_portable import PortableTests
import portable_launch as launcher


class QualificationConfigTests(unittest.TestCase):
    def setUp(self):
        self.fixture=PortableTests(methodName='test_relocation_and_no_private_game_data')
        self.fixture.setUp();self.addCleanup(self.fixture.doCleanups)
        self.fixture.assemble()

    def test_explicit_external_manifest_forwarded_without_embedding_data(self):
        f=self.fixture;manifest=f.create(f.root/'private/catalog-manifest.json',b'{"invented":true}')
        config=dict(f.config,catalog_mode='qualification',qualification_session=True,disposable_data=True,
            qualification_catalog_manifest={'path':str(manifest),'sha256':'a'*64})
        result=launcher.prepare(f.bundle,config);profile=launcher.load(result['profile'])
        self.assertEqual(profile['catalog_mode'],'qualification');self.assertTrue(profile['disposable_data'])
        self.assertEqual(profile['qualification_catalog_manifest'],config['qualification_catalog_manifest'])
        self.assertEqual(profile['portable_root'],str(f.bundle))
        self.assertFalse((f.bundle/'catalog-manifest.json').exists())

    def test_partial_config_cannot_silently_enable_qualification(self):
        f=self.fixture
        with self.assertRaisesRegex(ValueError,'qualification_session'):
            launcher.prepare(f.bundle,dict(f.config,qualification_catalog_manifest={'path':str(f.root/'private.json'),'sha256':'a'*64}))

    def test_normal_prepared_manifest_forwarded_without_disposable_flags(self):
        f=self.fixture;manifest=f.create(f.root/'private/prepared.json',b'{}')
        result=launcher.prepare(f.bundle,dict(f.config,catalog_mode='prepared',prepared_catalog_manifest={'path':str(manifest),'sha256':'b'*64}))
        profile=launcher.load(result['profile']);self.assertEqual(profile['catalog_mode'],'prepared')
        self.assertEqual(profile['prepared_catalog_manifest']['path'],str(manifest));self.assertEqual(profile['portable_root'],str(f.bundle))
        self.assertNotIn('disposable_data',profile);self.assertNotIn('qualification_session',profile)
        with self.assertRaisesRegex(ValueError,'explicitly selected'):
            launcher.prepare(f.bundle,dict(f.config,catalog_mode='installation',prepared_catalog_manifest={'path':str(manifest),'sha256':'b'*64}))

    def test_manifest_inside_package_is_refused(self):
        f=self.fixture;manifest=f.create(f.bundle/'private.json',b'{}')
        with self.assertRaisesRegex(ValueError,'outside'):
            launcher.prepare(f.bundle,dict(f.config,catalog_mode='qualification',qualification_session=True,disposable_data=True,
                qualification_catalog_manifest={'path':str(manifest),'sha256':'a'*64}))

    def test_data_entrypoint_keeps_outer_catalog_boundary(self):
        f=self.fixture;manifest=f.create(f.bundle/'beside-data/catalog.json',b'{}')
        with self.assertRaisesRegex(ValueError,'outside'):
            launcher.prepare(f.bundle/'Data',dict(f.config,catalog_mode='qualification',qualification_session=True,disposable_data=True,
                qualification_catalog_manifest={'path':str(manifest),'sha256':'a'*64}))

    def test_state_cache_and_data_cannot_use_any_package_subdirectory(self):
        f=self.fixture
        for entry in (f.bundle,f.bundle/'Data'):
            for setting,relative in (('state_root','Data/state'),('state_root','state'),('cache_directory','cache'),('data_directory','saves'),('frontend_cache_directory','frontend')):
                with self.subTest(entry=entry,setting=setting,relative=relative),self.assertRaisesRegex(ValueError,'immutable'):
                    launcher.prepare(entry,dict(f.config,**{setting:str(f.bundle/relative)}))

    def test_packaged_game_folder_is_refused_at_outer_boundary(self):
        f=self.fixture;f.create(f.bundle/'game/game_scarlett_master.exe',b'invented')
        with self.assertRaisesRegex(ValueError,'outside the portable package'):
            launcher.prepare(f.bundle/'Data',dict(f.config,game_directory=str(f.bundle/'game')))

    def test_data_directory_override_cannot_restore_internal_state_exception(self):
        f=self.fixture
        with patch.dict(os.environ,{'PROJECTMANDY_DATA_DIR':str(f.bundle/'Data/state')}):
            with self.assertRaisesRegex(ValueError,'immutable'):launcher.prepare(f.bundle,f.config)

    def test_relative_state_cannot_escape_data_into_outer_package(self):
        f=self.fixture
        with self.assertRaisesRegex(ValueError,'immutable'):
            launcher.prepare(f.bundle/'Data',dict(f.config,state_root='../state'))

    def test_external_catalog_keeps_whole_boundary_after_relocation(self):
        f=self.fixture;manifest=f.create(f.root/'private/catalog.json',b'{}');moved=f.root/'moved package';f.bundle.rename(moved)
        config=dict(f.config,catalog_mode='qualification',qualification_session=True,disposable_data=True,
            qualification_catalog_manifest={'path':str(manifest),'sha256':'a'*64})
        profile=launcher.load(launcher.prepare(moved/'Data',config)['profile'])
        self.assertEqual(profile['portable_root'],str(moved))
        self.assertEqual(profile['qualification_catalog_manifest']['path'],str(manifest))
        import cached_qualification_catalog as catalogs
        with self.assertRaisesRegex(ValueError,'outside'):
            catalogs._external(moved/'beside-Data/wardrobe.json',profile)


if __name__=='__main__':unittest.main()
