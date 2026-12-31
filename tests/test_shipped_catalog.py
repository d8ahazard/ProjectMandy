"""Portable release catalogs. Synthetic inputs, no title or desktop calls."""
import contextlib
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import pm_larp_backend as backend
import pm_larp_addon as addon
import shipped_catalog as display
import freeze_display_catalog as freeze
import pm_runtime


class ShippedCatalogTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.game = self.root/'game'
        self.game.mkdir()
        self.title = self.game/'game_scarlett_master.exe'
        self.title.write_bytes(b'synthetic')
        self.home = self.root/'addon/shvi'
        self.home.mkdir(parents=True)
        folder = self.root/'display'
        folder.mkdir()
        rows = {}
        for key, (name, _, _) in display.FILES.items():
            data = name.encode()
            (folder/name).write_bytes(data)
            rows[key] = (name, len(data), hashlib.sha256(data).hexdigest())
        files = mock.patch.object(display, 'FILES', rows)
        files.start()
        self.addCleanup(files.stop)
        self.profile = dict(game=str(self.game), display_catalog=display.GENERATION,
                            catalog_mode='prepared', native_binding_preparation=dict(title_sha256=display.TITLE))

    def stage(self):
        m = display.stage(self.root, self.home, self.profile['native_binding_preparation'],
                          display.title_stamp(self.game))
        return {'prepared_metadata': m}

    def test_game_change_invalidates_binding_without_second_title_hash(self):
        m = self.stage()
        with mock.patch.object(addon, 'sha256', wraps=addon.sha256) as sha:
            addon.validate_prepared_metadata(self.profile, self.home, m)
            self.assertNotIn(mock.call(self.title), sha.call_args_list)
        self.title.write_bytes(b'replaced game build')
        with self.assertRaisesRegex(ValueError, 'changed since setup'):
            addon.validate_prepared_metadata(self.profile, self.home, m)

    def test_bad_title_or_tampered_staging_never_starts_discovery(self):
        with self.assertRaises(ValueError):
            display.stage(self.root, self.home, {'title_sha256':'wrong'}, [])
        m = self.stage()
        (self.home/'user_models.json').write_bytes(b'X'*len('user_models.json'))
        with self.assertRaisesRegex(ValueError, 'metadata changed'):
            addon.validate_prepared_metadata(self.profile, self.home, m)

    def test_mixed_package_is_refused_even_with_rewritten_manifest(self):
        rows = [dict(path='display/'+name, bytes=size, sha256=sha) for name,size,sha in display.FILES.values()]
        rows.append(dict(path='display/'+display.SALON[0], bytes=display.SALON[1], sha256=display.SALON[2]))
        manifest = dict(display_catalog=display.GENERATION, files=rows)
        display.check_manifest(manifest)
        rows[0]['sha256'] = 'a'*64
        with self.assertRaises(ValueError):
            display.check_manifest(manifest)
        rows.pop(0)
        with self.assertRaises(ValueError):
            display.check_manifest(manifest)

    def test_salon_install_and_upgrade(self):
        data = b'example'
        source = self.root/'display'/'hairstyles.txt'
        source.write_bytes(data)
        settings = self.root/'new settings'
        target = settings/'hairstyles.private.txt'
        with mock.patch.object(display, 'SALON', (source.name, len(data), hashlib.sha256(data).hexdigest())):
            display.install_salon(self.root, settings)
            self.assertEqual(target.read_bytes(), data)
            display.install_salon(self.root, settings)
            self.assertEqual(list(settings.iterdir()), [target])
            target.write_bytes(b'prior')
            display.install_salon(self.root, settings)
            self.assertEqual(next(settings.glob('*.bak')).read_bytes(), b'prior')
            source.write_bytes(b'changed')
            with self.assertRaises(ValueError):
                display.install_salon(self.root, settings)
            self.assertEqual(target.read_bytes(), data)

    def test_freeze_removes_paths_and_live_authority(self):
        wardrobe = dict(title_sha256=freeze.TITLE, catalog_id='g', status='available', total_items=1,
                        offset=0, has_more=False, categories=[dict(id='c', label='Shirts', kind='clothing')],
                        items=[dict(id='shirt', category='c', application_mapped=True, owned=True, pid=23,
                                    compatible=True, label_source={'path':'private'})])
        features = dict(installation_generation='g', build=1794606036, entries=[
            dict(kind='vehicle', spawn_candidate=True), dict(kind='weapon', address=13)])
        models = dict(schema='ProjectMandy.UserModels',models=[dict(key='test', spawn_blocked_reason='blocked', owner=23)])
        result = freeze.project(wardrobe,features,models,'g')
        self.assertEqual(result['user_models']['models'], [dict(key='test', spawn_blocked_reason='blocked')])
        self.assertEqual(result['feature_catalogue']['entries'], [dict(kind='vehicle'),dict(kind='weapon')])
        self.assertEqual(result['wardrobe_browse']['items'], [dict(id='shirt',category='c',application_mapped=True)])

    def test_launch_and_preload_never_wait_for_catalogs(self):
        for preload, enabled in ((False,True), (True,True), (False,False)):
            with self.subTest(preload=preload,enabled=enabled), contextlib.ExitStack() as ctx:
                def patch(module, name, **kwargs):
                    return ctx.enter_context(mock.patch.object(module, name, **kwargs))
                patch(pm_runtime, 'PRIVATE', new=self.root)
                patch(backend.launch_settings, 'apply_graphics')
                patch(backend, 'plan', return_value=dict(warnings=[], backend='test', release='v1.1.6',settings={}))
                patch(backend, 'active_titles', return_value=[])
                patch(backend, 'identity', return_value={'created': '1'})
                patch(backend, 'start_addon_qualification', return_value=None)
                for name in ('prepare_profile','start'):
                    patch(backend.catalog_preparation, name, side_effect=AssertionError('discovery service called'))
                target=self.root/f'run-{preload}-{enabled}'
                def start(p,mode,at):
                    self.assertNotIn('_metadata_preparation',p)
                    self.assertNotIn('_persistent_preparation',p)
                    at.mkdir(parents=True)
                    (at/'stdout.log').write_text('blobs_not_written=0 pipelines: preload done, continuing in same process')
                    return mock.Mock(poll=lambda:0), {'catalog_preparation':display.preparation() if enabled else None}
                p=dict(self.profile,projectmandy_addon=dict(enabled=enabled))
                once=mock.Mock(side_effect=start)
                result=backend.session(p,target,starter=once,preload=preload,emit=lambda *a,**k:None)
                once.assert_called_once()
                self.assertEqual(result['state'],'completed')
                self.assertFalse((target/'catalog-install').exists())
