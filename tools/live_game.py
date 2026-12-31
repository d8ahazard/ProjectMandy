"""Opt-in local controls and typed observations for one running trainer session.

python tools/live_game.py --state PATH --enable --bindings PATH
python tools/live_game.py --state PATH --run recipe.json
Recipes are JSON arrays of menu commands, native input pulses, typed actor reads,
short waits and observations. Output is JSON Lines. No code runs inside a recipe.
"""
import argparse
import json
import re
import time
from pathlib import Path
import menu
import input_action_registry as registry
import appearance_live_probe as live


def key(name):
    h = 0
    for c in name.lower().encode("ascii"):
        h = ((h+c)*1025) & 0xffffffff
        h ^= h >> 6
    h = (h*9) & 0xffffffff
    h ^= h >> 11
    return f"0x{(h*32769) & 0xffffffff:08X}"


def readable(natives):
    prefixes = ("IS_PED_", "GET_PED_", "HAS_PED_", "IS_ENTITY_", "GET_ENTITY_", "HAS_ENTITY_")
    types = ("bool", "int", "uint", "float")
    return {k: a["ret"] for k, a in natives.items()
            if k.startswith(prefixes) and a.get("params") == ["entity"]
            and a.get("args") == 2 and a.get("ret") in types
            and a.get("confidence", "").startswith(("verified", "corroborated"))}


def enable(state, path, profile, table, actions):
    process = live.Process(state)
    try:
        reader = live.BudgetReader(process.read, 4 << 20)
        size, tails = live.profile(Path(state["launcher_settings"]["game"]) / "game_scarlett_master.exe")
        title = live.find_title(reader, process, path, size, tails)
        registered = {row["key"] for row in registry.collect(reader, title)["rows"]}
        process.verify()
    finally:
        process.close()
    valid = {s: True for s in actions if re.fullmatch("INPUT_[A-Z0-9_]{1,85}", s) and key(s) in registered}
    allowed = readable(json.loads(table.read_bytes())["natives"])
    payload = dict(pid=str(state["pid"]), created=str(state["identity"]["created"]), actions=valid, reads=allowed)
    menu._owned_home(state)
    profile.write_text(json.dumps(payload), encoding="utf8")
    return dict(reads=len(allowed), controls=sorted(valid))


def execute(state, step):
    op = step["op"]
    if op == "wait":
        ms = int(step["ms"])
        if not 0 <= ms <= 30000:
            raise ValueError("Wait outside 0..30000 ms")
        time.sleep(ms/1000)
        return {"waited": ms}
    if op == "switch_script":
        if step.get("confirm") != "isolated-test" or step.get("method") not in ("standard", "alternate"):
            raise ValueError("The experimental story call can crash the game. Use an isolated test.")
        if not step.get("from"):
            raise ValueError("Expected current character required")
    if op == "observe":
        action, value = "status", "bed.observe"
    elif op == "menu":
        action, value = step["action"], step.get("value", "")
    else:
        action, value = "activate", "tests.live." + json.dumps(step, allow_nan=False, separators=(",", ":"))
    reply = menu.call(state, action, value, number=step.get("number"), timeout=8)
    if reply.get("pending") or not reply.get("ok"):
        raise RuntimeError(str(reply.get("result", {}).get("error") or reply.get("error") or reply.get("message")))
    if op == "menu":
        return {"message": reply.get("message")} if not step.get("full") else reply
    return reply["result"]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--state", required=True, type=Path)
    p.add_argument("--bindings", type=Path)
    p.add_argument("--enable", action="store_true")
    p.add_argument("--action", action="append", default=[])
    p.add_argument("--disable", action="store_true")
    p.add_argument("--run", type=Path)
    args = p.parse_args()
    state = json.loads(args.state.read_bytes())
    home = menu._owned_home(state)
    profile = home / "live-test.private.json"
    if args.disable:
        if profile.exists():
            execute(state, {"op": "stop"})
            profile.unlink()
        return
    if args.enable:
        if not args.bindings:
            p.error("--enable requires --bindings")
        controls = ["INPUT_"+k for k in "SWITCH_CHARACTER MOVE_UD MOVE_LR LOOK_UD LOOK_LR ENTER CONTEXT CONTEXT_Y CONTEXT_ACTION SPRINT JUMP".split()]
        print(json.dumps(enable(state, args.state, profile, args.bindings, controls+args.action)))
    if args.run:
        plan = json.loads(args.run.read_bytes())
        if not isinstance(plan, list) or len(plan) > 256:
            raise ValueError("Expected up to 256 steps")
        for step in plan:
            print(json.dumps(execute(state, step)), flush=True)


if __name__ == "__main__":
    main()
