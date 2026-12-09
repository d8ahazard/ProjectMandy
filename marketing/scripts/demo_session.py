"""Typed, identity-bound demo recipes. Dry-run is the default; no general VM/RPC.

Runtime catalogues, receipts and images stay outside this repository. This module
never moves the player, injects input, starts/stops the title, or requests a frame.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
from typing import Any, Literal, Protocol
import re
import subprocess
import sys
import time
import uuid

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import menu as menu_api
import pm_runtime

Recipe = Literal['mandywardrobe', 'ride', 'loadout', 'photo']
Receipt = dict[str, Any]

class Transport(Protocol):
    def command(self, action: str, value: str = '', number: int | None = None, timeout: float = 90) -> Receipt: ...

class Refused(RuntimeError): pass
class Pending(Refused):
    """The first request may still run. Never resubmit it automatically."""


def read_object(path, limit=1 << 20):
    raw = Path(path).read_bytes()
    if len(raw) > limit: raise Refused('Metadata exceeds its bounded size')
    value = json.loads(raw.decode('utf-8-sig'))
    if not isinstance(value, dict): raise Refused('Expected a metadata object')
    return value


def digest(path):
    return pm_runtime.sha256(path)


class PinnedSession:
    def __init__(self, path, identity_reader=pm_runtime.identity):
        self.path = Path(path).resolve()
        self.state_bytes = self.path.read_bytes()
        if len(self.state_bytes) > 1 << 20: raise Refused('State manifest exceeds 1 MiB')
        self.state = json.loads(self.state_bytes.decode('utf-8-sig'))
        if not isinstance(self.state, dict) or not isinstance(self.state.get('identity'), dict): raise Refused('Malformed state identity')
        self.pid = self.state.get('pid')
        self.identity = self.state.get('identity', {})
        self.binary = Path(self.state.get('binary', '')).resolve()
        self.expected_hash = self.state.get('binary_sha256', '')
        if (type(self.pid) is not int or self.pid <= 0 or
            type(self.identity.get('created')) is not int or self.identity['created'] <= 0 or
            not re.fullmatch(r'[0-9a-fA-F]{64}', self.expected_hash)):
            raise Refused('State lacks exact process creation and executable hash')
        if Path(self.identity.get('image', '')).resolve() != self.binary:
            raise Refused('Process image and configured binary disagree')
        self.run = Path(self.state['run']).resolve()
        if self.run == ROOT or ROOT in self.run.parents: raise Refused('Runtime data must remain outside the source repository')
        self.home = Path(self.state['native_environment']['SHVI_HOME']).resolve()
        if self.home != self.run / 'shvi': raise Refused('Transport must belong to this run')
        before = self.binary.stat()
        if digest(self.binary).lower() != self.expected_hash.lower(): raise Refused('Executable hash differs')
        after = self.binary.stat()
        self.binary_stamp = (after.st_size, after.st_mtime_ns)
        if (before.st_size, before.st_mtime_ns) != self.binary_stamp: raise Refused('Binary changed while hashing')
        self.identity_reader = identity_reader
        self.state_hash = hashlib.sha256(self.state_bytes).hexdigest()

    def verify(self):
        if self.path.read_bytes() != self.state_bytes: raise Refused('State changed; refusing to retarget')
        now = self.binary.stat()
        if (now.st_size, now.st_mtime_ns) != self.binary_stamp: raise Refused('Executable changed after hash validation')
        actual = self.identity_reader(self.pid)
        if actual != self.identity: raise Refused('Owned process ended or identity changed')


class MenuTransport:
    """One existing menu.py invocation, then reads of that exact pending request."""
    def __init__(self, session, runner=subprocess.run, clock=time.monotonic, sleep=time.sleep):
        self.session, self.runner, self.clock, self.sleep = session, runner, clock, sleep

    def command(self, action, value='', number=None, timeout=90):
        self.session.verify()
        argv = [sys.executable, str(ROOT / 'tools/menu.py'), action]
        if value: argv.append(value)
        if number is not None: argv += ['--number', str(number)]
        argv += ['--state', str(self.session.path), '--timeout', '1']
        try:
            result = self.runner(argv, capture_output=True, text=True, timeout=10, shell=False)
        except subprocess.TimeoutExpired as error:
            raise Pending('Menu client timed out after possible submission; inspect the existing request, do not rerun') from error
        try: initial = json.loads(result.stdout)
        except (ValueError, TypeError) as error: raise Refused('Menu client returned no valid receipt: ' + (result.stderr or '')[:160]) from error
        if result.returncode not in (0, 1, 2): raise Refused('Menu transport failed')
        if not isinstance(initial, dict) or not isinstance(initial.get('id'), str): raise Refused('Missing request correlation ID')
        if initial.get('completed') is True and initial.get('pending') is not True:
            if not initial.get('ok'): raise Refused(initial.get('message', 'Action refused'))
            return initial
        if result.returncode == 1 and not initial.get('pending'): raise Refused(initial.get('message', 'Action refused'))
        # A normal immediate reply may omit completed. An asynchronous Mandy
        # request also returns here; its recipe waits on a new intent revision.
        if result.returncode == 0 and not menu_api.gameplay_job(initial, action, value):
            if not initial.get('ok'): raise Refused(initial.get('message', 'Action refused'))
            return initial
        return self.finish_pending(initial, action, value, timeout)

    def finish_pending(self, initial, action, value, timeout):
        request_id = initial['id']; deadline = self.clock() + timeout
        known = initial if initial.get('result') is not None else None
        if known is not None and not known.get('ok'): raise Refused(known.get('message', 'Action refused'))
        while self.clock() < deadline:
            self.session.verify()
            if known is None:
                try: reply = read_object(self.session.home / 'ui_reply.json')
                except (FileNotFoundError, PermissionError, ValueError): reply = {}
                if reply.get('id') != request_id:
                    self.sleep(.1); continue
                known = reply
                if not known.get('ok'): raise Refused(known.get('message', 'Action refused'))
            job = menu_api.gameplay_job(known, action, value)
            if not job:
                if known.get('pending') and action == 'activate' and value in menu_api.GAMEPLAY_ACTIONS | menu_api.FEATURE_ACTIONS:
                    raise Pending('Accepted action has no exact job ID; inspect its original receipt, do not repeat it')
                return known
            target = 'feature_gameplay_reply.json' if value in menu_api.FEATURE_ACTIONS else 'wardrobe_gameplay_reply.json'
            try: final = read_object(self.session.home / target)
            except (FileNotFoundError, PermissionError, ValueError): final = {}
            complete = menu_api.completed_reply(known, final)
            if complete:
                if not complete.get('ok'): raise Refused(complete.get('message', 'Gameplay readback failed'))
                return complete
            self.sleep(.1)
        raise Pending(f'Request {request_id} remains pending; no request was resubmitted')


def resolve_catalogue(rows: list[Receipt], kind: str, name: str | None = None, key: str | None = None, state: str | None = None) -> tuple[int, Receipt]:
    """Exact runtime name/key match; variant ambiguity is never auto-selected."""
    group = [row for row in rows if row.get('kind') == kind]
    found = []
    for index, row in enumerate(group):
        if name is not None and row.get('label', '').casefold() != name.casefold(): continue
        if key is not None and int(row['key'], 0) != int(key, 0): continue
        if state is not None and int(row.get('state', '0'), 0) != int(state, 0): continue
        found.append((index, row))
    if name is None and key is None: raise Refused('Choose an explicit runtime name or key')
    if len(found) != 1: raise Refused('Runtime selection is missing or ambiguous; specify an exact key/state')
    return found[0]


def busy(status):
    checks = [('wardrobe_gameplay', 'pending'), ('feature_gameplay', 'pending'),
              ('mandy_with_clothes', 'active'), ('appearance_persistence', 'resources_held'),
              ('body_detail', 'resources_held'), ('catalogue_features', 'active'),
              ('jason_npc_wardrobe', 'session'), ('waypoint_travel', 'active')]
    checks += [('owned_armor', 'active'), ('armor_profile', 'active'), ('armor_profile', 'restoration_receipt_held')]
    checks += [('mandy_with_clothes','resources_held'),('wardrobe_gameplay','held'),('wardrobe_flow','active'),
               ('wardrobe_flow','recovery_pending'),('jason_player_wardrobe','held')]
    return any(bool(status.get(group, {}).get(field)) for group, field in checks)


class DemoSession:
    def __init__(self, binding: PinnedSession, transport: Transport, clock=time.monotonic, sleep=time.sleep):
        self.binding, self.transport, self.clock, self.sleep = binding, transport, clock, sleep
        self.events = []

    def command(self, action, value='', number=None):
        reply = self.transport.command(action, value, number)
        self.events.append(dict(action=action, value=value, number=number, id=reply.get('id'),
                                job_id=reply.get('job_id'), ok=reply.get('ok'), message=reply.get('message', '')))
        return reply

    def status(self):
        reply = self.command('status')
        result = reply.get('result')
        if not isinstance(result, dict) or not all(isinstance(result.get(k), dict) for k in ('appearance_persistence','wardrobe_gameplay','feature_gameplay')): raise Refused('Fresh supported status schema is unavailable')
        return result

    def idle(self):
        value = self.status()
        if busy(value): raise Refused('Another operation/retained ownership is active; no demo mutation submitted')
        return value

    def wait_mandy(self, previous_revision, timeout=90):
        deadline = self.clock() + timeout
        while self.clock() < deadline:
            s = self.status(); m = s.get('mandy_with_clothes', {}); p = s.get('appearance_persistence', {})
            if (not m.get('active') and m.get('states_verified') and p.get('enabled') and
                p.get('current_selection_verified') and int(p.get('revision', '0')) > previous_revision and not busy(s)):
                return s
            if not m.get('active') and not m.get('states_verified'):
                raise Refused(m.get('message', 'Mandy application did not verify'))
            self.sleep(1)
        raise Pending('Mandy intent did not reach a new verified revision; no apply was repeated')

    def enable_mandy(self):
        initial = self.idle(); revision = int(initial.get('appearance_persistence', {}).get('revision', '0'))
        self.command('activate', 'mandy.keepclothes')
        self.wait_mandy(revision)

    def feature(self, kind, name=None, key=None):
        path = self.binding.home / 'feature_catalogue.json'; raw_hash = digest(path)
        data = read_object(path)
        if data.get('version') != 1 or data.get('build') != 1794606036: raise Refused('Unsupported catalogue version/build')
        index, entry = resolve_catalogue(data.get('entries', []), kind, name, key)
        page, field = ('vehicle', 'vehicle.item') if kind == 'vehicle' else ('weapons', 'weapons.item')
        self.idle(); self.command('page', page); selected = self.command('set', field, index)
        if digest(path) != raw_hash: raise Refused('Catalogue changed during selection; no action submitted')
        row = next((r for r in selected.get('result', {}).get('rows', []) if r.get('id') == field), None)
        expected = f"{index+1}/{sum(r.get('kind')==kind for r in data['entries'])} " + display_name(entry.get('label',''),kind,index+1)
        if row is None or row.get('value') != expected: raise Refused('Menu did not select the resolved catalogue entry')
        self.feature_choice=(path,raw_hash,field,expected)
        return entry

    def feature_action(self, action):
        path, expected_hash, field, expected = self.feature_choice
        current=self.idle()
        row=next((r for r in current.get('rows',[]) if r.get('id')==field),None)
        if digest(path)!=expected_hash or row is None or row.get('value')!=expected:
            raise Refused('Explicit feature selection changed before action; no mutation submitted')
        return self.command('activate',action)

    def garment_selection(self, name=None, key=None, state=None):
        # The current API does not export all C++ wardrobe items in status.
        # Require an already-loaded exact full-catalogue page; no guessed index,
        # uncorrelated metadata refresh or experimental Owned mapping is used.
        current = self.idle(); w = current.get('wardrobe', {})
        if w.get('pending') or not w.get('catalog_ready') or w.get('source') != 'full_compatible_catalog':
            raise Refused('Load the desired full clothing catalogue page first')
        path = self.binding.home / 'wardrobe_reply.json'; page_hash = digest(path); report = read_object(path)
        data = report.get('result', {}); entries = data.get('items', [])
        rows = [dict(row, kind='garment', key=row.get('key', row.get('kit', '0'))) for row in entries]
        _, entry = resolve_catalogue(rows, 'garment', name, key, state)
        category = entry.get('category'); categories = data.get('categories', [])
        category_index = next((i for i, c in enumerate(categories) if c.get('id') == category), None)
        visible = [row for row in rows if row.get('category') == category]
        item_index = next((i for i, row in enumerate(visible) if row.get('id') == entry.get('id')), None)
        if category_index is None or item_index is None: raise Refused('Wardrobe row/category cannot be resolved')
        return dict(entry=entry, category_index=category_index, item_index=item_index, page_hash=page_hash,
                    category_label=categories[category_index].get('label',''), offset=data.get('offset',0), row_index=rows.index(entry))

    def garment(self, frozen):
        self.idle(); path = self.binding.home / 'wardrobe_reply.json'
        if digest(path) != frozen['page_hash']: raise Refused('Frozen wardrobe page changed before wear')
        entry = frozen['entry']; category_index=frozen['category_index']; item_index=frozen['item_index']
        self.command('page', 'wardrobe'); self.command('set', 'wardrobe.category', category_index)
        reply = self.command('set', 'wardrobe.item', item_index); status = reply.get('result', {})
        if digest(path) != frozen['page_hash']: raise Refused('Wardrobe metadata changed; no wear submitted')
        expected = display_name(entry.get('label',''), frozen['category_label'], frozen['offset']+frozen['row_index']+1)
        if status.get('wardrobe', {}).get('item') != expected: raise Refused('Menu item does not match the frozen name/key/state row')
        blocked = next((r.get('blocked') for r in status.get('rows', []) if r.get('id') == 'wardrobe.preview'), 'missing preview')
        if blocked or not status.get('wardrobe', {}).get('preview_available'): raise Refused('Selected garment is not qualified by the actual backend')
        self.command('activate', 'wardrobe.preview')
        self.idle()
        return entry


def display_name(text, category, ordinal):
    def identifier(value): return bool(re.search(r'0[xX][0-9a-fA-F]{6,}', value) or re.fullmatch(r'(?:[0-9a-fA-F]{8}|[0-9a-fA-F]{16})', value))
    candidate=text
    if ' / ' in text and identifier(text.rsplit(' / ',1)[1]): candidate=text.rsplit(' / ',1)[0]
    return candidate if candidate and not identifier(candidate) else 'Unidentified '+category+' '+str(ordinal)


def plan(recipe):
    return {
        'mandywardrobe': ['Require an already loaded full clothing page and exact name/key/state', 'Apply Mandy keeping clothes; wait for a NEW verified intent revision', 'Resolve and wear the frozen runtime garment; await exact job completion', 'Close trainer; operator captures the clothed result'],
        'ride': ['Resolve an explicitly chosen runtime vehicle name/key', 'Spawn once; await correlated model/entity completion', 'Enter verified spawned vehicle; close trainer; operator captures'],
        'loadout': ['Resolve an explicitly chosen runtime weapon name/key', 'Equip an already owned weapon; no grant/removal', 'Set requested selected-weapon ammo once and check readback; close trainer'],
        'photo': ['Require idle verified Mandy selection', 'Close trainer and verify closed/current selection', 'Operator handles camera and native screenshot capture separately'],
    }[recipe]


def execute(recipe, demo, args):
    if recipe == 'mandywardrobe':
        frozen=demo.garment_selection(args.garment, args.garment_key, args.garment_state)
        demo.enable_mandy(); demo.garment(frozen)
    elif recipe == 'ride':
        demo.feature('vehicle', args.vehicle, args.vehicle_key); demo.feature_action('vehicle.spawn'); demo.idle(); demo.command('activate', 'vehicle.enter')
    elif recipe == 'loadout':
        demo.feature('weapon', args.weapon, args.weapon_key); demo.feature_action('weapons.equip'); demo.idle(); demo.command('set', 'weapons.ammo', args.ammo); demo.feature_action('weapons.setselectedammo')
    elif recipe == 'photo':
        p = demo.idle().get('appearance_persistence', {})
        if not p.get('enabled') or not p.get('current_selection_verified'): raise Refused('Photo requires a currently verified chosen Mandy selection')
    demo.command('close'); final = demo.idle()
    if final.get('open'): raise Refused('Trainer did not close')
    if recipe=='photo' and not final['appearance_persistence'].get('current_selection_verified'):
        raise Refused('Chosen selection changed before photo handoff')
    return final


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recipe', choices=('mandywardrobe', 'ride', 'loadout', 'photo'))
    parser.add_argument('--state', type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(); mode.add_argument('--execute', action='store_true'); mode.add_argument('--dry-run', action='store_true')
    for name in ('garment','garment-key','garment-state','vehicle','vehicle-key','weapon','weapon-key'): parser.add_argument('--' + name)
    parser.add_argument('--ammo', type=int, default=100)
    args = parser.parse_args(argv)
    if not 0 <= args.ammo <= 9999: parser.error('Ammo must be within the supported 0..9999 menu range')
    if args.execute:
        selector = {'mandywardrobe':(args.garment,args.garment_key),'ride':(args.vehicle,args.vehicle_key),'loadout':(args.weapon,args.weapon_key)}.get(args.recipe,(True,True))
        if not any(selector): parser.error('Execution requires an explicit runtime item name or key')
    try:
        binding = PinnedSession(args.state)
        output = dict(recipe=args.recipe, dry_run=not args.execute, state=str(binding.path), state_sha256=binding.state_hash,
                      pid=binding.pid, created=binding.identity['created'], binary_sha256=binding.expected_hash,
                      steps=plan(args.recipe), captures_requested=False)
        if not args.execute:
            print(json.dumps(output, indent=2)); return 0
        binding.verify()
        lock = binding.home / 'demo_session.lock'; token = uuid.uuid4().hex
        with lock.open('x', encoding='ascii') as stream: stream.write(token)
        code=0; demo=DemoSession(binding, MenuTransport(binding))
        try:
            execute(args.recipe, demo, args)
            output.update(ok=True, screenshot='Operator capture required; no frame requested by helper')
        except (Refused,OSError,ValueError,KeyError) as error:
            output.update(ok=False,pending=isinstance(error,Pending),message=str(error),resubmitted=False);code=2 if isinstance(error,Pending) else 1
        finally:
            output['events']=demo.events
            try:
                if lock.read_text(encoding='ascii') == token: lock.unlink()
            except FileNotFoundError: pass
        receipt = binding.run / 'demo-sessions' / (token + '.json')
        pm_runtime.write_json(receipt, output); print(json.dumps(dict(ok=output['ok'],pending=output.get('pending',False),receipt=str(receipt),message=output.get('message',''))));return code
    except (Refused, OSError, ValueError, KeyError) as error:
        print(json.dumps(dict(ok=False, pending=isinstance(error, Pending), message=str(error), resubmitted=False)))
        return 2 if isinstance(error, Pending) else 1


if __name__ == '__main__': raise SystemExit(main())
