from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from audit_runtime_bindings import audit


class BindingTransferTests(unittest.TestCase):
    def test_safe_context_and_button_names(self):
        self.assertEqual(audit("Horn = N\nY = F\nMoveUp = W\n; blocked = F4"), (3, []))

    def test_keyboard_aliases_and_secondary_keys(self):
        rows, issues = audit("X = Space, f4\nA=pgdn\nFire=n\nBrake=F11\nRoll=Apostrophe")
        self.assertEqual((rows, len(issues)), (5, 5))
        self.assertIn("trainer", issues[0])
        self.assertIn("closer", issues[1])
        self.assertIn("pull", issues[2])

    def test_missing_and_malformed(self):
        self.assertTrue(audit("[Bindings]")[1])
        self.assertTrue(audit("A=Enter\nFire f4")[1])
