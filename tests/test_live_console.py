import sys
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import live_console as lc


def scene(x=0):
    return {"persona": "1", "partner_persona": "2",
            "player": {"position": [0, x, 0]}, "partner": {"position": [0, 1, 0]}}


class ConsoleTests(unittest.TestCase):
    def setUp(self):
        self.c = object.__new__(lc.Console)
        self.c.state = {}
        self.c.pending = None

    def run_line(self, text):
        return list(self.c.run(text))

    def test_discovery(self):
        index = lc.source_index(lc.ROOT / "src/trainer")
        self.assertEqual(index["world.weather.type.am_clear"], "Clear")
        self.assertIn("police", index["wanted.crossfire"].lower())
        self.assertIn("vehicle.controls.gravity.off", index)
        self.assertNotIn("gravity.off", index)
        self.assertIn("weapons.giveall", index)

    @patch.object(lc.menu, "call")
    def test_sampling(self, call):
        self.c.cached = Mock(return_value={"input_capture": {"open": True}})
        call.side_effect = [{"ok": True, "result": {"input_capture": {"open": v}}} for v in (True, False)]
        samples = self.run_line("watch 2 50 show input_capture.open")
        self.assertEqual([s["sample"] for s in samples], [True, False])
        self.assertEqual(call.call_count, 2)
        self.c.cached.assert_not_called()
        self.assertEqual(self.run_line("snapshot input_capture.open"), [True])

    @patch.object(lc.menu, "call", return_value={"ok": False, "message": "unavailable"})
    def test_no_cached_fallback(self, call):
        self.c.cached = Mock(return_value={"input_capture": {"open": False}})
        with self.assertRaisesRegex(RuntimeError, "unavailable"):
            self.run_line("show input_capture.open")
        self.c.cached.assert_not_called()

    @patch.object(lc.lab, "execute")
    @patch.object(lc.menu, "call")
    def test_reject_before_sending(self, call, execute):
        for line in ("motion INPUT_ENTER 1 200", "watch 2 100 activate wanted.clear",
                     "watch 1000 10 status", "pulse INPUT_MOVE_LR nan 200",
                     "pulse INPUT_MOVE_UD 1 9999", 'activate tests.live.{}'):
            with self.assertRaises(ValueError):
                self.run_line(line)
        call.assert_not_called()
        execute.assert_not_called()

    @patch.object(lc.menu, "poll")
    @patch.object(lc.menu, "call")
    def test_poll_once(self, call, poll):
        call.return_value = dict(id="a", pending=True)
        poll.return_value = dict(id="a", ok=True)
        self.assertEqual(self.run_line("activate wanted.read")[0]["pending"], "a")
        with self.assertRaises(ValueError):
            self.run_line("activate wanted.read")
        self.assertEqual(self.run_line("poll"), [{"id": "a"}])
        call.assert_called_once()
        poll.assert_called_once_with({}, "a", "activate", "wanted.read", timeout=5)

    @patch.object(lc.lab, "execute")
    def test_motion(self, execute):
        for x in (0, .25):
            execute.side_effect = [scene(), {}, {"value": 0},
                                   dict(action="INPUT_MOVE_UD", source="1", frames=5, stage="released"),
                                   scene(x)]
            report, = self.run_line("motion INPUT_MOVE_UD -.85 525")
            self.assertEqual(report["meters"], {"player": x, "partner": 0})
        with self.assertRaises(ValueError):
            lc.displacement(scene(), {**scene(), "persona": "2"})

    @patch.object(lc.lab.live, "Process")
    def test_memory_bounds(self, process):
        self.c.title = (5000, 16)
        for arg in ("-1", "13"):
            with self.assertRaises(ValueError):
                self.run_line("memory u32 " + arg)
        process.return_value.read.assert_not_called()
        process.return_value.read.return_value = bytes([1, 0, 0, 0])
        self.assertEqual(self.run_line("memory u32 12")[0]["value"], 1)
        process.return_value.read.assert_called_once_with(5012, 4)
        process.return_value.verify.assert_called_once()
        self.assertEqual(process.return_value.close.call_count, 3)


if __name__ == "__main__":
    unittest.main()
