"""Serve bounded wardrobe metadata requests for one owned Project Mandy session."""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import time

from pm_runtime import REPO, identity, read_json, write_json
from wardrobe_owned_broker import context_lock
sys.path.insert(0, str(REPO / 'python'))
from projectmandy_wardrobe.service import dispatch

FIELDS = {'op', 'source', 'body', 'category', 'offset', 'limit'}
CONTEXT = {'scene_input', 'catalog_inputs', 'save_input', 'owner', 'label_input',
           'expected_pid', 'expected_creation', 'scene_origin'}


def load_context(path, fallback=None):
    with context_lock(path):
        return read_json(path) if Path(path).exists() else dict(fallback or {})


def publish_scene_context(path, capture):
    """Keep a concurrently refreshed mapping pair while installing the scene."""
    fields = {'scene_input', 'expected_pid', 'expected_creation', 'scene_origin'}
    with context_lock(path):
        current = read_json(path) if Path(path).exists() else {}
        current.update({key: capture[key] for key in fields if key in capture})
        write_json(path, current)
        return current

def capture_scene(state, state_path, context, request_id):
    """Capture current selected states through the qualified read-only probe."""
    destination = Path(state['run']) / 'wardrobe' / (request_id + '-selected.json')
    result = subprocess.run([sys.executable, str(REPO/'tools/appearance_active_probe.py'),
                             '--state', str(state_path), '--out', str(destination)],
                            capture_output=True, text=True, timeout=90,
                            creationflags=subprocess.CREATE_NO_WINDOW)
    if result.returncode:
        raise ValueError('Current scene snapshot refused: ' + result.stdout[-250:])
    report = read_json(destination)
    if (report.get('status') != 'snapshot' or report.get('read_only') is not True or
            report.get('pid') != state['pid'] or report.get('identity') != state['identity']):
        raise ValueError('Current scene snapshot identity differs from this session')
    current = dict(context)
    current.update(scene_input=str(destination), expected_pid=state['pid'],
                   expected_creation=str(state['identity']['created']),
                   scene_origin='Current player selected outfit, captured in this owned session')
    return current

def serve(request, context, run):
    request_id = request.get('id')
    if not isinstance(request_id, str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,96}', request_id):
        raise ValueError('Invalid wardrobe request identifier')
    if request.get('op') not in {'catalog', 'scene_snapshot', 'capabilities'}:
        raise ValueError('Wardrobe mutation backend is not qualified')
    if request.get('op') == 'scene_snapshot' and request.get('source', 'scene') != 'scene':
        raise ValueError('Choose the Scene source before capturing its outfit')
    query = {key: value for key, value in request.items() if key in FIELDS}
    query.update({key: value for key, value in context.items() if key in CONTEXT})
    if request.get('source', 'scene') == 'owned':
        # The plugin supplies the qualified logical player persona. Its model,
        # body filter and the frozen context's default owner are independent.
        # Older local clients may omit the field; preserve their trusted
        # context owner. An explicitly unknown persona never falls back.
        owner = request.get('owner', query.get('owner'))
        if owner not in ('lucia', 'jason'):
            raise ValueError('Owned wardrobe requires the active Lucia or Jason persona')
        query['owner'] = owner
    query['id'] = request_id
    query['limit'] = min(50, int(query.get('limit', 50)))
    if query['op'] == 'scene_snapshot':
        query['output_dir'] = str(Path(run) / 'wardrobe' / request_id)
    result = dispatch(query)
    if len(json.dumps(result, ensure_ascii=True).encode('utf-8')) > 65536:
        raise ValueError('Wardrobe reply exceeds the bounded metadata transport')
    return result

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', required=True)
    parser.add_argument('--context')
    args = parser.parse_args()
    state = read_json(args.state)
    run = Path(state['run'])
    context_path = Path(args.context) if args.context else run / 'wardrobe-context.json'
    context = load_context(context_path)
    home = Path(state['native_environment']['SHVI_HOME'])
    pending, outgoing = home / 'wardrobe_request.json', home / 'wardrobe_reply.json'
    handled = set()
    reply = None
    while identity(state['pid']) == state['identity']:
        if reply is not None:
            try:
                write_json(outgoing, reply)
                reply = None
            except PermissionError:
                time.sleep(.05)
                continue
        if pending.exists():
            request_id = None
            try:
                if pending.stat().st_size > 65536:
                    raise ValueError('Wardrobe request exceeds transport budget')
                request = read_json(pending)
                request_id = request.get('id')
                pending.unlink()
                if request_id in handled:
                    continue
                handled.add(request_id)
                # Auto-owned refresh updates the RUN-private evidence after
                # startup. Reload it for the actual request, not just once when
                # the broker launches. Menu paths remain untrusted/ignored.
                context = load_context(context_path, context)
                if request.get('op') == 'scene_snapshot':
                    if request.get('source', 'scene') != 'scene':
                        raise ValueError('Choose the Scene source before capturing its outfit')
                    # Validate the identifier before using it in a private path.
                    if not isinstance(request_id, str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,96}', request_id):
                        raise ValueError('Invalid wardrobe request identifier')
                    captured = capture_scene(state, args.state, context, request_id)
                    context = publish_scene_context(context_path, captured)
                reply = serve(request, context, run)
            except PermissionError:
                pass
            except Exception as error:
                reply = {'id': request_id, 'ok': False, 'result': {}, 'error': str(error)[:350]}
        time.sleep(.25)

if __name__ == '__main__':
    main()
