"""Synthetic per-run label freezing; no launch, process inspection or game data."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import project_mandy as launcher
from appearance_live_probe import TITLE_SHA256


class WardrobeProfile(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name); self.run = self.root/'run'; self.run.mkdir()
        self.context = self.root/'context.json'
        self.original = {'label_input': 'unchanged-historical-overlay', 'owner': 'lucia'}
        self.context.write_text(json.dumps(self.original))
        self.labels = self.root/'labels.json'
        self.overlay = dict(schema=1, status='runtime_item_display_names', read_only=True,
                            title_sha256=TITLE_SHA256, rows=[dict(key='0x1', category='0x2',
                                item_name_text='Synthetic dress', runtime_text_verified=True)])
        self.labels.write_text(json.dumps(self.overlay), encoding='utf-8')
        self.profile = {'wardrobe_context': str(self.context), 'wardrobe_label_input': str(self.labels)}

    def prepare(self, profile=None):
        with patch.object(launcher, 'PRIVATE', self.root):
            return launcher.prepare_wardrobe_context(profile or self.profile, self.run)

    def test_explicit_override_is_frozen_without_mutating_context_or_source(self):
        original = self.labels.read_bytes(); digest = hashlib.sha256(original).hexdigest()
        context, receipt = self.prepare({**self.profile, 'wardrobe_label_input_sha256': digest})
        self.assertEqual(context['label_input_sha256'], digest)
        self.assertEqual(Path(context['label_input']).read_bytes(), original)
        self.assertEqual(receipt['frozen_sha256'], digest)
        self.assertEqual(json.loads(self.context.read_text()), self.original)
        self.labels.write_text('source changed after freeze')
        self.assertEqual(Path(context['label_input']).read_bytes(), original)

    def test_absent_override_preserves_existing_default_and_missing_context(self):
        context, receipt = self.prepare({'wardrobe_context': str(self.context)})
        self.assertEqual(context, self.original); self.assertIsNone(receipt)
        context, receipt = self.prepare({'wardrobe_context': str(self.root/'missing.json')})
        self.assertIsNone(context); self.assertIsNone(receipt)
        self.assertFalse((self.run/'wardrobe-labels.private.json').exists())

    def test_preload_reuses_identical_labels_but_versions_changed_inputs(self):
        with patch.object(launcher, 'PRIVATE', self.root):
            first, _ = launcher.prepare_wardrobe_context(self.profile, self.run, reuse_staged=True)
            again, _ = launcher.prepare_wardrobe_context(self.profile, self.run, reuse_staged=True)
            self.assertEqual(first, again)
            original = Path(first['label_input']).read_bytes()
            self.overlay['rows'][0]['item_name_text'] = 'Another synthetic dress'
            self.labels.write_text(json.dumps(self.overlay), encoding='utf-8')
            changed, _ = launcher.prepare_wardrobe_context(self.profile, self.run, reuse_staged=True)
            self.assertNotEqual(changed['label_input'], first['label_input'])
            self.assertEqual(Path(first['label_input']).read_bytes(), original)

    def test_preload_refuses_corrupt_existing_labels_and_runs_remain_exclusive(self):
        with patch.object(launcher, 'PRIVATE', self.root):
            context, _ = launcher.prepare_wardrobe_context(self.profile, self.run, reuse_staged=True)
            frozen = Path(context['label_input']); frozen.write_bytes(b'corrupt')
            with self.assertRaisesRegex(ValueError, 'differ'):
                launcher.prepare_wardrobe_context(self.profile, self.run, reuse_staged=True)
            self.assertEqual(frozen.read_bytes(), b'corrupt')
            launcher.prepare_wardrobe_context(self.profile, self.run)
            with self.assertRaises(FileExistsError):
                launcher.prepare_wardrobe_context(self.profile, self.run)

    def test_fingerprint_wrong_title_unverified_or_outside_cache_refuse_before_freeze(self):
        with self.assertRaisesRegex(ValueError, 'fingerprint'):
            self.prepare({**self.profile, 'wardrobe_label_input_sha256': '0'*64})
        self.overlay['rows'][0]['runtime_text_verified'] = False
        self.labels.write_text(json.dumps(self.overlay))
        with self.assertRaisesRegex(ValueError, 'unverified'): self.prepare()
        with self.assertRaisesRegex(ValueError, 'private cache'):
            self.prepare({**self.profile, 'wardrobe_label_input': str(self.root.parent/'outside.json')})
        self.assertFalse((self.run/'wardrobe-labels.private.json').exists())


class WardrobeSaveSnapshot(unittest.TestCase):
    """Invented bytes exercise snapshot lifecycle, not actual save validity."""
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.source=self.root/'source';self.source.mkdir()
        self.run=self.root/'run';self.run.mkdir()
        self.primary=self.source/'0';self.primary.write_bytes(b'ASAV invented primary; not a valid game fixture')
        (self.source/'1').write_bytes(b'invented original metadata')
        (self.source/'manifest').write_bytes(b'invented original manifest')
        self.context={'save_input':str(self.primary),'owner':'lucia'}

    def test_all_original_companions_preserved_and_reused(self):
        result=launcher.freeze_wardrobe_save(self.context,self.run)
        folder=Path(result['save_input']).parent
        self.assertEqual(Path(result['save_input']).name,'0')
        self.assertEqual(set(p.name for p in folder.iterdir()),{'0','1','manifest'})
        for name in ('0','1','manifest'):self.assertEqual((folder/name).read_bytes(),(self.source/name).read_bytes())
        self.assertEqual(launcher.freeze_wardrobe_save(self.context,self.run),result)
        self.assertEqual({r['name'] for r in result['save_snapshot']['files']},{'0','1','manifest'})
        self.assertEqual(self.context['save_input'],str(self.primary))

    def test_context_preparation_freezes_directory_input_without_labels(self):
        context=self.root/'context.json';context.write_text(json.dumps(dict(self.context,save_input=str(self.source))))
        value,labels=launcher.prepare_wardrobe_context({'wardrobe_context':str(context)},self.run,reuse_staged=True)
        self.assertIsNone(labels);self.assertEqual(Path(value['save_input']).name,'0')
        self.assertEqual(Path(value['save_input']).with_name('manifest').read_bytes(),b'invented original manifest')
        self.assertEqual(json.loads(context.read_text())['save_input'],str(self.source))

    def test_companion_change_versions_generation_without_changing_previous(self):
        first=launcher.freeze_wardrobe_save(self.context,self.run)
        (self.source/'1').write_bytes(b'different invented metadata')
        second=launcher.freeze_wardrobe_save(self.context,self.run)
        self.assertNotEqual(first['save_snapshot']['generation'],second['save_snapshot']['generation'])
        self.assertNotEqual(first['save_input'],second['save_input'])
        self.assertEqual(Path(first['save_input']).with_name('1').read_bytes(),b'invented original metadata')

    def test_missing_required_companion_is_not_recreated(self):
        (self.source/'1').unlink()
        with self.assertRaisesRegex(ValueError,'requires original companion 1'):launcher.freeze_wardrobe_save(self.context,self.run)
        self.assertFalse((self.run/'save-inputs').exists())
        (self.source/'1').write_bytes(b'metadata');(self.source/'manifest').unlink()
        with self.assertRaisesRegex(ValueError,'requires original companion manifest'):launcher.freeze_wardrobe_save(self.context,self.run)

    def test_noncontainer_input_is_unchanged(self):
        self.primary.write_bytes(b'JSAV invented standalone snapshot')
        self.assertEqual(launcher.freeze_wardrobe_save(self.context,self.run),self.context)
        self.assertFalse((self.run/'save-inputs').exists())

    def test_source_change_before_publication_refuses_pair(self):
        original=Path.read_bytes;changed=[False]
        def read(path):
            result=original(path)
            if path==self.source/'1' and not changed[0]:
                changed[0]=True;self.primary.write_bytes(b'ASAV changed during original pair read')
            return result
        with patch.object(Path,'read_bytes',read):
            with self.assertRaisesRegex(ValueError,'changed before snapshot publication'):
                launcher.freeze_wardrobe_save(self.context,self.run)
        self.assertFalse(any((self.run/'save-inputs').iterdir()))


if __name__ == '__main__': unittest.main()
