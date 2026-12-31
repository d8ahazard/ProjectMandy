import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import gtamcp as m


class Tests(unittest.TestCase):
    @unittest.skipUnless(sys.platform == "win32", "Windows launcher path")
    def test_launcher_profile(self):
        profile = Path(__file__).resolve().parent
        self.assertEqual(m.profile_path("\\\\?\\" + str(profile)), profile)
        self.assertEqual(m.profile_path(profile), profile)

    def test_signatures(self):
        base = dict(namespace="ENTITY", ret="vector3", params=["entity", "bool"],
                    args=3, confidence="verified-medium")
        table = dict(GET_ENTITY_COORDS=base, WRONG=dict(base, args=2),
                     WEAK=dict(base, confidence="guide"), RAW=dict(base, params=["any"]*3),
                     ONLINE=dict(base, namespace="NETWORK"), SET_TEST=dict(base, ret=None))
        self.assertEqual(m.signatures(table), {"GET_ENTITY_COORDS": "veb", "SET_TEST": "xeb"})

    def test_offline(self):
        requests = [{"id": 1, "method": "initialize"}, {"method": "notifications/initialized"},
                    {"id": 2, "method": "tools/list"}]
        hello, nothing, tools = [m.handle(r, None) for r in requests]
        self.assertEqual(hello["result"]["serverInfo"]["name"], "GTAMCP")
        self.assertIsNone(nothing)
        self.assertEqual(len(tools["result"]["tools"]), 5)

    def test_no_repeat(self):
        calls = []
        def invoke(name, args):
            calls.append(name)
            raise RuntimeError("Waiting for launcher")
        reply = m.handle({"id": 3, "method": "tools/call", "params": {"name": "game_status"}}, invoke)
        self.assertEqual(calls, ["game_status"])
        self.assertTrue(reply["result"]["isError"])

    def test_send_values(self):
        reply = m.handle({"id": 0, "method": "tools/call", "params": {"name": "game_native",
                          "arguments": {"args": ["partner", False]}}}, lambda name, args: args)
        self.assertEqual(json.loads(reply["result"]["content"][0]["text"])["args"], ["partner", False])


if __name__ == "__main__":
    unittest.main()
