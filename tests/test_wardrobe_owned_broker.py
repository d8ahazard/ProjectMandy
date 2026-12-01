"""Synthetic session refresh, checkpoint binding and concurrent scene merging."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import wardrobe_owned_broker as broker

TITLE = 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'


class OwnedRefreshTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.run = Path(self.temp.name); self.save = self.run/'frozen-save'; self.save.write_bytes(b'synthetic immutable checkpoint')
        self.sha = hashlib.sha256(self.save.read_bytes()).hexdigest()
        self.state = {'pid': 1234, 'identity': {'image': 'synthetic.exe', 'created': 999},
            'run': str(self.run), 'native_environment': {'SHVI_HOME': str(self.run/'SHVI')}}
        self.state_path = self.run/'state.json'; broker.write_json(self.state_path, self.state)
        self.config = self.run/'wardrobe-context.json'
        self.base = []
        for index in range(6):
            path = self.run/f'base-{index}.json'; broker.write_json(path, [] if index == 0 else {'status': 'synthetic_catalog'})
            self.base.append(str(path))
        broker.write_json(self.config, {'catalog_inputs': self.base, 'save_input': str(self.save),
            'scene_input': 'original-scene', 'owner': 'jason'})
        broker.write_json(self.run/'SHVI/appearance_qualification.json', self.qualification())

    def qualification(self):
        return {'qualified': True, 'pid': 1234, 'creation_filetime': '999',
                'program': '48391B87', 'title_sha256': TITLE}

    def reports(self, folder):
        folder.mkdir(parents=True, exist_ok=True); paths = []
        for index, inv in enumerate(('0xc0000002', '0xc0000003')):
            path = folder/f'owner-{index}.json'
            broker.write_json(path, {'status': 'ownership_item_mapping', 'schema': 1,
                'read_only': True, 'pid': 1234, 'identity': self.state['identity'],
                'title_sha256': TITLE, 'source_save_sha256': self.sha, 'inventory_id': inv,
                'runtime_item_links': [{'guid': str(index + 1), 'item_hash': '0x1234'}]})
            paths.append(str(path))
        return paths

    def test_qualification_requires_exact_pid_creation_and_title(self):
        value = self.qualification(); self.assertTrue(broker.qualification_matches(value, self.state))
        for member, bad in (('pid', 1235), ('creation_filetime', '1000'), ('qualified', False), ('title_sha256', 'other')):
            changed = dict(value); changed[member] = bad
            self.assertFalse(broker.qualification_matches(changed, self.state))

    def test_merge_replaces_old_session_pair_and_preserves_latest_scene(self):
        stale = self.reports(self.run/'stale'); paths = self.reports(self.run/'fresh')
        context = broker.read_json(self.config); context['catalog_inputs'] += stale
        context['scene_input'] = 'new-user-capture'
        merged, _ = broker.merge_reports(context, paths, self.state, self.sha)
        self.assertEqual(len(merged['catalog_inputs']), 8)
        self.assertEqual(merged['catalog_inputs'][:6], self.base)
        self.assertTrue(all(path not in merged['catalog_inputs'] for path in stale))
        self.assertEqual(merged['scene_input'], 'new-user-capture'); self.assertEqual(merged['owner'], 'jason')

    def test_experimental_candidate_pair_is_published_without_mapping_forgery(self):
        paths = self.reports(self.run/'candidate')
        for path in paths:
            value = broker.read_json(path)
            value['status'] = 'ownership_catalog_candidates'
            value['projection'] = 'experimental_same_key_catalog'
            value['runtime_catalog_candidates'] = value.pop('runtime_item_links')
            broker.write_json(path, value)
        reports = broker.install_reports(self.config, paths, self.state, self.save, self.sha,
                                         alive=lambda _: self.state['identity'])
        self.assertEqual(len(broker.read_json(self.config)['catalog_inputs']), 8)
        self.assertTrue(all(r['status'] == 'ownership_catalog_candidates' for r in reports))

    def test_stale_report_and_changed_checkpoint_never_publish(self):
        paths = self.reports(self.run/'fresh'); before = self.config.read_bytes()
        value = broker.read_json(paths[0]); value['identity']['created'] = 1000; broker.write_json(paths[0], value)
        with self.assertRaisesRegex(ValueError, 'does not belong'):
            broker.install_reports(self.config, paths, self.state, self.save, self.sha, alive=lambda _: self.state['identity'])
        self.assertEqual(self.config.read_bytes(), before)
        paths = self.reports(self.run/'fresh2'); self.save.write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError, 'checkpoint changed'):
            broker.install_reports(self.config, paths, self.state, self.save, self.sha, alive=lambda _: self.state['identity'])
        self.assertEqual(self.config.read_bytes(), before)

    def test_process_exit_before_publication_keeps_original_context(self):
        paths = self.reports(self.run/'fresh'); before = self.config.read_bytes()
        with self.assertRaisesRegex(ValueError, 'exited'):
            broker.install_reports(self.config, paths, self.state, self.save, self.sha, alive=lambda _: None)
        self.assertEqual(self.config.read_bytes(), before)

    def test_loading_retry_then_two_stable_snapshots_update_actual_run_context(self):
        now = [0]; calls = [0]
        def sleep(seconds): now[0] += seconds
        def export(state_path, qualification, save, out):
            calls[0] += 1
            if calls[0] == 1: raise ValueError('Registry is still loading')
            # Simulate the user capturing a scene while the exporter works.
            context = broker.read_json(self.config); context['scene_input'] = 'captured-during-export'
            broker.write_json(self.config, context)
            paths = self.reports(out)
            return paths, {'counts': {'lucia': {'owned': 1, 'mapped_registered_states': 1}}}
        self.assertTrue(broker.refresh(self.state_path, self.config, max_wait=90, interval=5,
            alive=lambda _: self.state['identity'], sleeper=sleep, clock=lambda: now[0], exporter=export))
        context = broker.read_json(self.config); status = broker.read_json(self.run/'wardrobe-owned-status.json')
        self.assertEqual(calls[0], 3); self.assertEqual(len(context['catalog_inputs']), 8)
        self.assertEqual(context['scene_input'], 'captured-during-export')
        self.assertTrue(status['stable_two_snapshots']); self.assertEqual(status['pid'], 1234)

    def test_stale_qualification_waits_without_opening_exporter(self):
        value = self.qualification(); value['pid'] = 1235
        broker.write_json(self.run/'SHVI/appearance_qualification.json', value)
        now = [0]
        def sleep(seconds): now[0] += seconds
        def forbidden(*_): self.fail('Stale qualification must not start memory export')
        self.assertFalse(broker.refresh(self.state_path, self.config, max_wait=3,
            alive=lambda _: self.state['identity'], sleeper=sleep, clock=lambda: now[0], exporter=forbidden))
        self.assertEqual(broker.read_json(self.run/'wardrobe-owned-status.json')['attempts'], 0)


if __name__ == '__main__': unittest.main()
