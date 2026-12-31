"""Local trainer console for a single running test session. See docs/LIVE_CONSOLE.md."""
import argparse
import json
import math
import re
import struct
import sys
import time
from pathlib import Path

import live_game as lab
import menu

ROOT = Path(__file__).resolve().parents[1]
HELP = """find TEXT | fields | show FIELD[.KEY] | snapshot FIELD[.KEY] | observe | status
read player|partner GET_ENTITY_SPEED | input INPUT_NAME | memory TYPE RVA
watch COUNT INTERVAL_MS <observation> | motion INPUT_MOVE_UD -0.85 525
pulse INPUT_NAME LEVEL MS | stop | page ID | activate ID | set ID NUMBER
poll | exit
Use find to discover IDs. Page, activate, set, motion, pulse and stop change the game."""


def source_index(folder):
    bundled = Path(__file__).with_name("gtamcp-menu.json")
    if not folder.is_dir() and bundled.is_file():
        return json.loads(bundled.read_bytes())
    model = (folder / "trainer_model.hpp").read_text(encoding="utf8")
    weather = (folder / "weather_types.hpp").read_text(encoding="utf8")
    pairs = re.findall(r'\{\s*"([a-z][\w.]+)"\s*,\s*"([^"]+)"', model)
    entries = {}
    for key, label in pairs:
        if "." in key and not re.fullmatch(r"[\w-]+\.[\w.-]+", label):
            entries.setdefault(key, label)
    for key, label in re.findall(r'\{"(\w+)","([^"]+)"', weather):
        entries["world.weather.type." + key] = label
    for name in ("gravity.off", "gravity.on"):
        if ('"' + name + '"') in model:
            entries["vehicle.controls." + name] = entries.pop(name, "Vehicle gravity")
    return entries


def displacement(before, after):
    if any(not before.get(k) or before[k] != after.get(k)
           for k in ("persona", "partner_persona")):
        raise ValueError("Actor changed during observation")
    return {actor: math.dist(before[actor]["position"], after[actor]["position"])
            for actor in ("player", "partner")}


class Console:
    def __init__(self, path):
        self.path = path
        self.state = json.loads(path.read_bytes())
        self.home = menu._owned_home(self.state)
        self.pending = None
        self.title = None

    def cached(self):
        menu._owned_home(self.state)
        return menu._read_reply(self.home / "ui_status.json")

    def find(self, term):
        matches = {}
        status = self.cached()
        sources = {"source": source_index(ROOT / "src/trainer"),
                   "visible_rows": {r["id"]: r for r in status.get("rows", [])},
                   "fields": dict.fromkeys(status, "snapshot")}
        profile = self.home / "live-test.private.json"
        if profile.exists():
            info = json.loads(profile.read_bytes())
            if (info.get("pid"), info.get("created")) == (
                    str(self.state["pid"]), str(self.state["identity"]["created"])):
                for k in ("reads", "actions"):
                    sources[k] = info[k]
        for group, items in sources.items():
            found = {k: v for k, v in items.items() if term.lower() in (k + " " + str(v)).lower()}
            if found:
                matches[group] = found
        return matches

    def memory(self, kind, offset):
        # Only scalar observations in the verified title image. Never follow pointers.
        fmt = {"u8": "<B", "i32": "<i", "u32": "<I", "f32": "<f"}[kind]
        size = struct.calcsize(fmt)
        rva = int(offset, 0)
        live = lab.live
        process = live.Process(self.state)
        try:
            if self.title is None:
                exe = Path(self.state["launcher_settings"]["game"]) / "game_scarlett_master.exe"
                length, tails = live.profile(exe)
                reader = live.BudgetReader(process.read, 4 << 20)
                self.title = live.find_title(reader, process, self.path, length, tails), length
            base, extent = self.title
            if not 0 <= rva <= extent - size:
                raise ValueError("Outside verified title image")
            value, = struct.unpack(fmt, process.read(base + rva, size))
            process.verify()
            if not math.isfinite(value):
                raise ValueError("Nonfinite value")
            return {"type": kind, "rva": offset, "value": value}
        finally:
            process.close()

    def request(self, action, value, number=None):
        if action == "poll":
            if not self.pending:
                raise ValueError("Nothing pending")
            reply = menu.poll(self.state, *self.pending, timeout=5)
        else:
            reply = menu.call(self.state, action, value, number=number, timeout=8)
        if reply.get("pending"):
            self.pending = (reply["id"], action, value) if not self.pending else self.pending
            return {"pending": self.pending[0], "next": "poll"}
        self.pending = None
        if not reply.get("ok"):
            raise RuntimeError(reply.get("message") or "Trainer rejected request")
        return {k: reply[k] for k in ("id", "message", "verified", "confirmed") if k in reply}

    def query(self, words):
        op, *args = words
        if op == "observe" or op == "status":
            if not args:
                return lab.execute(self.state, {"op": op})
        if op == "read" and len(args) == 2:
            return lab.execute(self.state, dict(op=op, actor=args[0], name=args[1]))
        if op == "input" and len(args) == 1:
            return lab.execute(self.state, dict(op=op, action=args[0]))
        if op == "memory" and len(args) == 2:
            return self.memory(*args)
        if op in ("show", "snapshot") and len(args) == 1:
            if op == "snapshot":
                value = self.cached()
            else:
                reply = menu.call(self.state, "status", timeout=8)
                if not reply.get("ok") or not isinstance(reply.get("result"), dict):
                    raise RuntimeError(reply.get("message") or "No current trainer status")
                value = reply["result"]
            for key in args[0].split("."):
                value = value[int(key)] if isinstance(value, list) else value[key]
            return value
        raise ValueError("Expected an observation. Type help for syntax.")

    def run(self, line):
        op, *args = line.split()
        if op == "help":
            yield HELP
            return
        if op == "fields":
            yield sorted(self.cached())
            return
        if op == "find" and args:
            yield self.find(" ".join(args))
            return
        if self.pending and op != "poll":
            raise ValueError("Poll the pending action before continuing")
        if op == "poll" and not args:
            yield self.request(op, "")
        elif op in ("activate", "page", "set") and len(args) == (2 if op == "set" else 1):
            if not re.fullmatch(r"[a-zA-Z0-9_.-]+", args[0]) or args[0].startswith("tests.live."):
                raise ValueError("Expected a menu identifier")
            yield self.request(op, args[0], float(args[1]) if op == "set" else None)
        elif op == "watch" and len(args) >= 3:
            count, ms = map(int, args[:2])
            if not (1 <= count <= 600 and 50 <= ms <= 10000):
                raise ValueError("Use 1..600 samples and 50..10000 ms")
            for i in range(count):
                if i:
                    time.sleep(ms / 1000)
                yield {"time": time.time(), "sample": self.query(args[2:])}
        elif op == "stop" and not args:
            yield lab.execute(self.state, {"op": op})
        elif op in ("pulse", "motion") and len(args) == 3:
            action, level, duration = args[0], float(args[1]), int(args[2])
            if not (-1 <= level <= 1 and 16 <= duration <= 1200):
                raise ValueError("Use level -1..1 and duration 16..1200 ms")
            if op == "motion":
                if action not in ("INPUT_MOVE_LR", "INPUT_MOVE_UD"):
                    raise ValueError("Motion requires a movement axis")
                before = self.query(["observe"])
                displacement(before, before)
            queued = lab.execute(self.state, dict(op="pulse", action=action, ms=duration,
                                                  level=level, enable=op == "motion"))
            if op == "pulse":
                yield queued
                return
            sampled = self.query(["input", action])
            end = time.monotonic() + 5
            while True:
                status = self.query(["status"])
                if status["stage"] not in ("pressed", "queued") or time.monotonic() >= end:
                    break
                time.sleep(.08)
            if (status["stage"] != "released" or status["action"] != action
                    or status["source"] != before["persona"] or not status["frames"]):
                raise RuntimeError(f"Motion inconclusive: {status}")
            time.sleep(.25)
            after = self.query(["observe"])
            yield {"source": before["persona"], "input_sample": sampled, "pulse": status,
                   "meters": displacement(before, after)}
        else:
            yield self.query([op, *args])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--state", required=True, type=Path)
    parser.add_argument("-c", "--command", action="append")
    args = parser.parse_args()
    session = Console(args.state)
    interactive = not args.command and sys.stdin.isatty()
    if interactive:
        print(HELP)
    commands = iter(args.command) if args.command else iter(sys.stdin)
    while True:
        try:
            line = (input("mandy> ") if interactive else next(commands)).strip()
            if not line or line.startswith("#"):
                continue
            if line in ("exit", "quit"):
                return 0
            for value in session.run(line):
                print(json.dumps(value, allow_nan=False), flush=True)
        except (StopIteration, EOFError):
            return 0
        except KeyboardInterrupt:
            return 130
        except (KeyError, ValueError, TypeError, RuntimeError, OSError, IndexError) as exc:
            print(f"Console error: {exc}", file=sys.stderr)
            if not interactive:
                return 1


if __name__ == "__main__":
    raise SystemExit(main())
