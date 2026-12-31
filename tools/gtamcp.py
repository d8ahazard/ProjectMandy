"""GTAMCP local MCP stdio adapter and launcher-owned game broker."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import sys
import threading
import time
from multiprocessing import AuthenticationError
from multiprocessing.connection import Client, Listener

DATA = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(DATA / "tools"), str(DATA / "python")]
import live_console
import live_game
import menu

PIPE = r"\\.\pipe\ProjectMandy-GTAMCP-"
LIMIT = 1 << 20
TYPES = {"int": "i", "uint": "u", "float": "f", "bool": "b", "entity": "e", "vector3": "v"}
GROUPS = set("PED TASK ENTITY VEHICLE PLAYER CAM GRAPHICS WEAPON OBJECT INTERIOR PAD CLOCK FIRE "
             "PHYSICS POPULATION LAW WATER INVENTORY ATTRIBUTE AUDIO PATHFIND MISC HUD MAP EVENT".split())
CONTROLS = ["INPUT_" + name for name in (
    "MOVE_UD MOVE_LR LOOK_LR LOOK_UD ENTER CONTEXT CONTEXT_Y CONTEXT_ACTION CONTEXT_SECONDARY "
    "INTERACT_OPTION1 INTERACT_OPTION2 SWITCH_CHARACTER FRONTEND_CANCEL JUMP SPRINT AIM ATTACK").split()]


def signatures(table):
    calls = {}
    for key, entry in table.items():
        params, ret = entry.get("params"), entry.get("ret")
        if (not re.fullmatch(r"[A-Z_][A-Z0-9_]{1,95}", key)
                or not entry.get("confidence", "").startswith(("verified", "corroborated"))
                or (entry.get("namespace") not in GROUPS and key != "GET_ID_OF_THIS_THREAD")
                or key.startswith(("NETWORK_", "_NETWORK_", "DELETE_", "TERMINATE_"))
                or not isinstance(params, list) or any(p not in TYPES for p in params)
                or (ret is not None and ret not in TYPES)):
            continue
        width = sum(2 if p in ("entity", "vector3") else 1 for p in params)
        if width == entry.get("args") and width <= 12:
            calls[key] = TYPES.get(ret, "x") + "".join(TYPES[p] for p in params)
    return calls


def encode(obj):
    return json.dumps(obj, allow_nan=False, separators=(",", ":")).encode()


def publish(path, obj):
    temp = path.with_name(path.name + "." + secrets.token_hex(8))
    try:
        temp.write_bytes(encode(obj))
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


def profile_path(path):
    # Rust canonicalize() supplies a verbatim Windows path. Python can
    # preserve that prefix on only one side of our containment comparison.
    value = str(path)
    if value.startswith("\\\\?\\UNC\\"):
        value = "\\\\" + value[8:]
    elif re.match(r"^\\\\\?\\[A-Za-z]:\\", value):
        value = value[4:]
    return Path(value).resolve()


def current(root):
    found = []
    for path in (root / "portable-sessions").glob("*/addon/qualification-state-*.private.json"):
        try:
            state = json.loads(path.read_bytes())
            if Path(state["identity"]["image"]).resolve() != (DATA / "app/bin/ProjectMandy.exe").resolve():
                continue
            home = menu._owned_home(state).resolve()
            if home == (path.parent / "shvi").resolve() and home.is_relative_to(root):
                found.append(path)
        except (KeyError, ValueError, OSError):
            continue
    if len(found) != 1:
        raise RuntimeError("Waiting for exactly one game in this launcher profile")
    return found[0]


class Session:
    def __init__(self, path):
        self.console = live_console.Console(path)
        self.state = self.console.state
        home = self.console.home
        q = json.loads((home / "feature_qualification.json").read_bytes())
        if (not q.get("qualified") or q["pid"] != self.state["pid"]
                or int(q["creation_filetime"]) != int(self.state["identity"]["created"])
                or q["title_sha256"] != live_game.live.TITLE_SHA256):
            raise RuntimeError("Waiting for game qualification")
        self.table = home / "natives/1794606036.json"
        data = self.table.read_bytes()
        expected = self.state["addon"]["payloads"]["native_bindings"]["sha256"]
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError("Game binding table changed")
        self.natives = json.loads(data)["natives"]
        self.calls = signatures(self.natives)
        self.profile = home / "live-test.private.json"
        self.register(CONTROLS)
        self.lease = os.open(home / "gtamcp.active", os.O_CREAT | os.O_RDWR | os.O_TEMPORARY)

    def close(self):
        os.close(self.lease)

    def register(self, actions):
        temp = self.profile.with_name("gtamcp-" + secrets.token_hex(8) + ".tmp")
        try:
            info = live_game.enable(self.state, self.console.path, temp, self.table, actions)
            profile = json.loads(temp.read_bytes())
            profile["calls"] = self.calls
            if len(encode(profile)) > 262144:
                raise ValueError("Profile too large")
            menu._owned_home(self.state)
            publish(self.profile, profile)
            self.controls = info["controls"]
        finally:
            temp.unlink(missing_ok=True)

    def run(self, tool, args):
        menu._owned_home(self.state)
        if tool == "game_status":
            return dict(ready=True, pid=self.state["pid"], catalog=len(self.natives),
                        callable=len(self.calls), controls=self.controls)
        if tool == "game_search":
            term = args["term"]
            if not isinstance(term, str) or not term.strip():
                raise ValueError("Provide a search term")
            keys = sorted(k for k in self.natives if term.upper() in k)
            offset = args.get("offset", 0)
            if type(offset) is not int or offset < 0:
                raise ValueError("Invalid offset")
            page = {k: dict(params=self.natives[k].get("params"), returns=self.natives[k].get("ret"),
                            callable=k in self.calls) for k in keys[offset:offset+40]}
            return dict(matches=len(keys), natives=page, trainer=self.console.find(term) if not offset else {})
        if self.console.pending and (tool != "game_console" or args.get("command") != "poll"):
            raise ValueError("Poll the previous trainer action first")
        if tool == "game_native":
            name = args["name"]
            if name not in self.calls:
                raise ValueError("No qualified game signature")
            values = args["args"]
            if not isinstance(values, list) or len(values) != len(self.calls[name])-1:
                raise ValueError("Wrong argument count")
            return live_game.execute(self.state, dict(op="native", name=name, args=values))
        if tool == "game_control":
            name = args["name"]
            if not re.fullmatch(r"INPUT_[A-Z0-9_]{1,85}", name):
                raise ValueError("Expected INPUT_NAME")
            if name not in self.controls:
                self.register(self.controls + [name])
            if name not in self.controls:
                raise ValueError("Input not in game registry")
            return {"name": name, "key": int(live_game.key(name), 16)}
        if tool == "game_console":
            command = args["command"]
            if not isinstance(command, str) or not command.strip() or len(command) > 240:
                raise ValueError("Expected a single console command")
            if command.split()[0] == "watch":
                raise ValueError("Use separate observations over MCP")
            return list(self.console.run(command))
        raise ValueError("Unknown tool")


def tool(name, description, /, **params):
    return dict(name=name, description=description,
                inputSchema=dict(type="object", properties={k: {"type": v} for k, v in params.items()},
                                 required=list(params), additionalProperties=False))


TOOLS = [
    tool("game_status", "Check readiness, current game process and registered controls."),
    tool("game_search", "Search trainer IDs and game signatures by substring. Offset starts at 0.",
         term="string", offset="integer"),
    tool("game_native", "Call one qualified offline game function. Search first. Entity values are player, "
         "partner or vehicle. Vectors use [x,y,z]. Calls can change gameplay. Verify by observation.",
         name="string", args="array"),
    tool("game_control", "Resolve and enable a local game INPUT_NAME for input tests.", name="string"),
    tool("game_console", "Run one command. Try help, observe, show FIELD, read player GET_ENTITY_SPEED, "
         "activate ID, set ID NUMBER, motion INPUT_MOVE_UD -0.85 525, status, stop, poll. "
         "Commands may mutate the game. Never repeat a pending action.", command="string")
]


def handle(request, invoke):
    if "id" not in request:
        return None
    reply = {"jsonrpc": "2.0", "id": request["id"]}
    method = request.get("method")
    if method == "initialize":
        version = request.get("params", {}).get("protocolVersion")
        if version not in ("2024-11-05", "2025-03-26", "2025-06-18", "2025-11-25"):
            version = "2025-06-18"
        result = dict(protocolVersion=version, capabilities={"tools": {}},
                      serverInfo={"name": "GTAMCP", "version": "1.0.0"})
    elif method == "ping":
        result = {}
    elif method == "tools/list":
        result = {"tools": TOOLS}
    elif method == "tools/call":
        try:
            params = request["params"]
            result = invoke(params["name"], params.get("arguments", {}))
            result = dict(content=[dict(type="text", text=encode(result).decode())])
        except Exception as error:
            result = dict(isError=True, content=[dict(type="text", text=str(error))])
    else:
        return dict(reply, error=dict(code=-32601, message="Method not found"))
    return dict(reply, result=result)


def serve(root):
    root.mkdir(parents=True, exist_ok=True)
    token = secrets.token_bytes(32)
    address = PIPE + secrets.token_hex(16)
    lease = root / "gtamcp.private.json"
    def shutdown():
        sys.stdin.buffer.read()
        os._exit(0)
    threading.Thread(target=shutdown, daemon=True).start()
    session = None
    with Listener(address, family="AF_PIPE", authkey=token) as listener:
        publish(lease, dict(address=address, key=token.hex(), pid=os.getpid()))
        while True:
            try:
                with listener.accept() as client:
                    if not client.poll(3):
                        continue
                    try:
                        request = json.loads(client.recv_bytes(8192))
                        if session is None or menu.identity(session.state["pid"]) != session.state["identity"]:
                            if session is not None:
                                session.close()
                            session = None
                            session = Session(current(root))
                        response = encode(dict(value=session.run(request["name"], request["args"])))
                        if len(response) > LIMIT:
                            raise ValueError("Request a smaller result")
                    except Exception as exc:
                        response = encode(dict(error=str(exc)))
                    client.send_bytes(response)
            except (EOFError, OSError, AuthenticationError):
                continue


def connect(root, name, args):
    lease = root / "gtamcp.private.json"
    try:
        info = json.loads(lease.read_bytes())
        if not re.fullmatch(re.escape(PIPE) + "[0-9a-f]{32}", info["address"]):
            raise ValueError("Invalid local endpoint")
        connection = Client(info["address"], family="AF_PIPE", authkey=bytes.fromhex(info["key"]))
    except OSError as error:
        raise RuntimeError("Enable GTAMCP in the launcher's Advanced tab") from error
    with connection:
        payload = encode(dict(name=name, args=args))
        if len(payload) > 8192:
            raise ValueError("Request too long")
        connection.send_bytes(payload)
        if not connection.poll(25):
            raise RuntimeError("Outcome unknown. Check status before taking another action.")
        reply = json.loads(connection.recv_bytes(LIMIT))
        if "error" in reply:
            raise RuntimeError(reply["error"])
        return reply["value"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serve", action="store_true")
    parser.add_argument("--state-root", type=Path, default=Path(os.getenv("LOCALAPPDATA", ".")) / "ProjectMandy")
    args = parser.parse_args()
    root = profile_path(args.state_root)
    if args.serve:
        try:
            serve(root)
        except Exception:
            import traceback
            (root / "gtamcp-error.log").write_text(traceback.format_exc(), encoding="utf8")
            raise
    else:
        for raw in sys.stdin.buffer:
            try:
                reply = handle(json.loads(raw), lambda name, args: connect(root, name, args))
            except (ValueError, TypeError, AttributeError):
                reply = dict(jsonrpc="2.0", id=None, error=dict(code=-32700, message="Invalid request"))
            if reply is not None:
                sys.stdout.buffer.write(encode(reply) + b"\n")
                sys.stdout.buffer.flush()


if __name__ == "__main__":
    main()
