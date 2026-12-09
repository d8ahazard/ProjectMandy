import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import ui_preferences as prefs


class OverlayPreferences(unittest.TestCase):
    def test_saved_graphics_and_invalid_positions_are_not_applied(self):
        self.assertEqual(prefs.positions('VICTORY_DLSS_MODE=quality\nVICTORY_PANEL_X=25\n'
                                        'VICTORY_PANEL_Y=101\nVICTORY_SETTINGS_X=-1\n'
                                        'VICTORY_SETTINGS_Y=\n'),
                         {'VICTORY_PANEL_X': '25', 'VICTORY_SETTINGS_Y': ''})

    def test_layout_rejects_nonfinite_or_boolean_coordinates(self):
        for value in (True, float('nan'), float('inf'), '0.5', None):
            self.assertIsNone(prefs.layout({'schema': 1, 'x': value, 'y': .1}))
        self.assertEqual(prefs.layout({'schema': 1, 'x': 5, 'y': -5}),
                         {'schema': 1, 'x': .51, 'y': .01})

    def test_disabled_preferences_preserve_the_profile(self):
        original = {'VICTORY_DLSS_MODE': 'dlaa'}
        result, receipt = prefs.prepare(original, 'unused', None)
        self.assertEqual(result, original)
        self.assertIsNot(result, original)
        self.assertFalse(receipt['enabled'])

    def test_fresh_run_restores_only_ui_state_and_keeps_pointer_private(self):
        with tempfile.TemporaryDirectory() as temporary, patch.object(prefs, 'PRIVATE', Path(temporary)):
            root = Path(temporary)
            old, new = root/'runs/old/shvi', root/'runs/new/shvi'
            old.mkdir(parents=True)
            new.mkdir(parents=True)
            shared = root/'preferences'
            shared.mkdir()
            (shared/'runtime-settings.txt').write_text('VICTORY_PANEL_X=75\nVICTORY_DLSS_MODE=quality\n')
            (shared/'last-overlay-session.json').write_text(json.dumps({'schema': 1, 'shvi': str(old)}))
            (old/'menu_layout.json').write_text(json.dumps({'schema': 1, 'x': .2, 'y': .1}))
            result, receipt = prefs.prepare({'VICTORY_DLSS_MODE': 'dlaa'}, new, shared)
            self.assertEqual(result['VICTORY_DLSS_MODE'], 'dlaa')
            self.assertEqual(result['VICTORY_PANEL_X'], '75')
            self.assertTrue(receipt['addon_layout_restored'])
            self.assertFalse(receipt['graphics_choices_applied'])
            self.assertEqual(json.loads((new/'menu_layout.json').read_text())['x'], .2)
            self.assertEqual(Path(json.loads((shared/'last-overlay-session.json').read_text())['shvi']), new)

    def test_pointer_outside_owned_sessions_is_ignored(self):
        with tempfile.TemporaryDirectory() as temporary, patch.object(prefs, 'PRIVATE', Path(temporary)):
            root = Path(temporary)
            new = root/'runs/new/shvi'
            new.mkdir(parents=True)
            shared = root/'preferences'
            shared.mkdir()
            (shared/'last-overlay-session.json').write_text(json.dumps({'schema': 1, 'shvi': str(root/'foreign')}))
            _, receipt = prefs.prepare({}, new, shared)
            self.assertFalse(receipt['addon_layout_restored'])
            self.assertTrue(receipt['warnings'])
            self.assertFalse((new/'menu_layout.json').exists())

    def test_pinned_default_survives_removed_previous_session(self):
        with tempfile.TemporaryDirectory() as temporary, patch.object(prefs, 'PRIVATE', Path(temporary)):
            root = Path(temporary)
            new = root/'runs/new/shvi'
            new.mkdir(parents=True)
            shared = root/'preferences'
            shared.mkdir()
            (shared/'default-menu-layout.json').write_text(json.dumps({'schema': 1, 'x': .175, 'y': .01}))
            _, receipt = prefs.prepare({}, new, shared)
            self.assertTrue(receipt['addon_layout_restored'])
            self.assertEqual(json.loads((new/'menu_layout.json').read_text()),
                             {'schema': 1, 'x': .175, 'y': .01})

    def test_oversized_file_is_bounded(self):
        with tempfile.TemporaryDirectory() as temporary:
            file = Path(temporary)/'large'
            file.write_bytes(b'x' * 20)
            with self.assertRaises(ValueError):
                prefs.bounded(file, 10)


if __name__ == '__main__':
    unittest.main()
