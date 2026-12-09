"""Opt-in, resumable exact-item clothing audit through the existing menu transport.

No input injection, game calls, archive scans, native process spawning or bundled
catalog data. Dry-run is the default. Execute only with a disposable checkpoint.
An uncertain submission stays pending; restarting never authorizes resubmission.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
import time
from pathlib import Path

import appearance_active_probe as active
import appearance_live_probe as live
import menu
import weapon_audit
from pm_runtime import PRIVATE, identity, private_output, read_json, sha256, write_json

Pending = weapon_audit.Pending
Refused = weapon_audit.Refused
SCHEMA = 'ProjectMandy.ClothingAudit1'


def u32(value, allow_zero=False):
    number = int(value, 0) if isinstance(value, str) else value
    if isinstance(number, bool) or not isinstance(number, int) or not int(not allow_zero) <= number <= 0xffffffff:
        raise Refused('Expected an exact bounded u32 item/state/category')
    return f'0x{number:08x}'


def new_report(state, catalogue, fingerprint):
    if (catalogue.get('schema') != 'ProjectMandy.PreparedWardrobe'
            or catalogue.get('version') != 1 or catalogue.get('status') != 'available'
            or catalogue.get('title_sha256') != live.TITLE_SHA256
            or catalogue.get('has_more') or catalogue.get('offset') != 0
            or not isinstance(catalogue.get('catalog_id'), str) or not catalogue['catalog_id']):
        raise Refused('One complete prepared wardrobe generation is required')
    entries = catalogue.get('items', [])
    if not isinstance(entries, list) or len(entries) > 131072 or catalogue.get('total_items') != len(entries):
        raise Refused('Prepared wardrobe count exceeds its declared bound')
    categories = {u32(row['id']): row for row in catalogue.get('categories', [])
                  if row.get('kind') == 'clothing' and row.get('label')}
    rows, identifiers = [], set()
    for item in entries:
        ident = item.get('id')
        if (not isinstance(ident, str) or not 0 < len(ident) <= 240
                or any(ord(ch) < 33 or ord(ch) > 126 for ch in ident) or ident in identifiers):
            raise Refused('Duplicate, missing or unsafe stable wardrobe item ID')
        identifiers.add(ident)
        row = {'id': ident, 'action': 'wardrobe.wear.' + ident, 'label': item.get('label'),
               'label_source': item.get('label_source'), 'key': u32(item['key']),
               'state': u32(item['state']), 'category': u32(item['category']),
               'body': item.get('body'), 'phase': 'ready', 'outcome': None,
               'physical_fit_verified': False, 'name_verified': item.get('item_name_verified') is True}
        if (not row['label'] or row['category'] not in categories
                or item.get('application_mapped') is not True
                or row['body'] not in ('female', 'male', 'any')):
            row.update(phase='done', outcome='blocked-unresolved-prepared-mapping')
        rows.append(row)
    return {'schema': SCHEMA, 'process': {'pid': state['pid'], 'identity': state['identity']},
            'catalogue_sha256': fingerprint, 'catalogue_generation': catalogue['catalog_id'],
            'pending': None, 'baseline': None, 'rows': rows, 'categories': categories,
            'input_scope': catalogue.get('input_scope', 'prepared-generation'),
            'out_of_scope': catalogue.get('out_of_scope', []),
            'disposable_checkpoint_required': True, 'no_native_calls': True,
            'limitations': ['Selected-state readback is not proof of physical garment fit.',
                            'Empty, layered or unmapped original categories are recorded as blocked.',
                            'Names are prepared metadata; this audit does not invent names from appearance.']}


def registered_reply_report(state, reply, fingerprint):
    """Adapt the actual wardrobe service v2 response, not an invented native ABI.

    Only CURRENT registered metadata is accepted. Compatibility remains false;
    each exact menu selection still requires its own native process/actor check.
    """
    value = reply.get('result') if 'result' in reply else reply
    if not isinstance(value, dict):
        raise Refused('Registered WardrobeReply result is missing')
    page = value.get('pagination') or {}
    entries = value.get('items', [])
    if (value.get('source') != 'full_compatible_catalog' or value.get('body') != 'current'
            or value.get('status') not in ('available', 'partial', 'verified_empty')
            or page.get('offset') != 0 or page.get('has_more') is not False
            or page.get('total_items') != len(entries)):
        raise Refused('Registered audit needs one complete supplied WardrobeReply generation')
    categories = [row for row in value.get('categories', []) if row.get('kind') == 'clothing']
    category_ids = {row['id'] for row in categories}
    items, excluded = [], []
    for row in entries:
        if row.get('category') not in category_ids or row.get('identity_protected') is not False:
            excluded.append({'id': row.get('id'), 'key': row.get('key'), 'state': row.get('state'),
                             'reason': 'Protected or unclassified category; not an ordinary clothing audit target'})
            continue
        if (row.get('runtime_mapping_pid') != state['pid']
                or str(row.get('runtime_mapping_creation')) != str(state['identity']['created'])
                or row.get('ancestry_complete') is not True):
            raise Refused('Registered wardrobe item is historical, incomplete or belongs to another process')
        item = dict(row, application_mapped=True)
        # A truthful fallback records the exact identity, not a guessed name.
        if row.get('item_name_verified') is not True:
            item['label'] = 'Unidentified ' + u32(row['key']) + '/' + u32(row['state'])
        items.append(item)
    prepared = {'schema': 'ProjectMandy.PreparedWardrobe', 'version': 1,
                'title_sha256': live.TITLE_SHA256, 'status': 'available',
                'catalog_id': value.get('catalog_id'), 'offset': 0, 'has_more': False,
                'total_items': len(items), 'categories': categories, 'items': items,
                'input_scope': 'dedicated-current-registered-audit/service-v2; not trainer-ready completeness',
                'out_of_scope': excluded}
    report = new_report(state, prepared, fingerprint)
    report['registered_reply_format'] = 'projectmandy_wardrobe.service/v2'
    report['game_catalog_complete'] = False
    return report


def registered_source(state, context_path, manifest_path):
    """Use existing private export and verified labels, never service builders.

    No call to service.query/recovered_item_names: those have unrelated optional
    dependency processes. This adapter only reads frozen metadata and labels.
    """
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
    from projectmandy_wardrobe import service
    context = read_json(context_path)
    manifest = read_json(manifest_path)
    if (manifest.get('schema') != 1 or manifest.get('status') != 'runtime_wardrobe_catalogue'
            or manifest.get('read_only') is not True or manifest.get('registry_owner') != 0
            or manifest.get('registered_registry_complete') is not True
            or manifest.get('title_sha256') != live.TITLE_SHA256
            or manifest.get('pid') != state['pid'] or manifest.get('identity') != state['identity']):
        raise Refused('Current process-bound read-only wardrobe export manifest required')
    meta = service.metadata(manifest['catalog_inputs'])
    for row in meta['runtime'].values():
        if (row['runtime_mapping_pid'] != state['pid']
                or str(row['runtime_mapping_creation']) != str(state['identity']['created'])):
            raise Refused('Current export manifest contains historical registry shards')
    items = [service.kit_item(key, value, meta) for key in sorted(meta['runtime'])
             for value in sorted(meta['states'].get(key, ()))]
    if (len(items) > 131072 or len(meta['runtime']) != manifest.get('leaves')
            or len(items) != manifest.get('variants')):
        raise Refused('Registered wardrobe export count differs or exceeds its bound')
    receipts = meta['provenance'][:]
    if context.get('label_input'):
        receipt, _ = service.apply_display_names(items, meta, context['label_input'])
        if context.get('label_input_sha256') and receipt['sha256'] != context['label_input_sha256']:
            raise Refused('Verified name overlay changed')
        receipts.append(receipt)
    # Exact IDs/category/name formatting are the existing service's decisions;
    # this tool never grants compatibility based on their presentation.
    items, _ = service.readable_labels(items, meta)
    response = {'source': 'full_compatible_catalog', 'body': 'current', 'status': 'partial',
                'categories': service.categories(items), 'items': items,
                'catalog_complete': False,
                'pagination': {'offset': 0, 'has_more': False, 'total_items': len(items)}}
    fingerprint = hashlib.sha256(json.dumps({'manifest': manifest, 'context': context,
                                             'receipts': receipts}, sort_keys=True).encode()).hexdigest()
    response['catalog_id'] = fingerprint
    report = registered_reply_report(state, response, fingerprint)
    report['out_of_scope'].extend({'key': f'0x{key:08x}', 'state': None,
                                   'reason': 'Registered definition has no inherited selectable state'}
                                  for key in sorted(meta['runtime']) if not meta['states'].get(key))
    report['registered_definition_count'] = len(meta['runtime'])
    return report


class AuditTransport(weapon_audit.AuditTransport):
    """Reuse shared ownership and write-ahead submission; correlate wardrobe jobs."""
    def resolve(self, seconds=60):
        pending = self.report.get('pending')
        if not pending:
            return None
        request, deadline = pending['request'], self.clock() + seconds
        while self.clock() < deadline:
            self.verify()
            if pending.get('initial') is None:
                try:
                    reply = read_json(self.home / 'ui_reply.json')
                except (OSError, ValueError):
                    reply = {}
                if reply.get('id') == request['id']:
                    pending['initial'] = reply
                    self.save()
            initial = pending.get('initial')
            if initial is not None:
                mutation = request['action'] == 'activate'
                if not mutation:
                    if initial.get('pending') is not True:
                        return initial
                elif not initial.get('ok') and initial.get('pending') is not True:
                    return initial
                elif menu.gameplay_job(initial, request['action'], request.get('value', '')):
                    try:
                        final = read_json(self.home / 'wardrobe_gameplay_reply.json')
                    except (OSError, ValueError):
                        final = {}
                    completed = menu.completed_reply(initial, final)
                    if completed:
                        return {**completed, 'audit_wardrobe_result': final}
                # Accepted without its original job is ambiguous, never success.
            self.sleep(.1)
        raise Pending('Original clothing request is pending or uncorrelated; do not resubmit')


def snapshot_key(snapshot):
    actor = snapshot['actor']
    parts = tuple(sorted((u32(row['key']), u32(row.get('state', row.get('selected_state'))),
                          u32(row['category'], allow_zero=True)) for row in snapshot['parts']))
    if len({part[0] for part in parts}) != len(parts):
        raise Refused('Duplicate selected keys cannot be reconciled')
    return actor, parts


def assert_actor(baseline, actual):
    if snapshot_key(baseline)[0] != snapshot_key(actual)[0]:
        raise Refused('Actor/model changed; restore is not authorized on the new actor')


def apply_observation(baseline, actual, row):
    assert_actor(baseline, actual)
    old, now = snapshot_key(baseline)[1], snapshot_key(actual)[1]
    category = row['category']
    protected = tuple(part for part in old if part[2] != category)
    if protected != tuple(part for part in now if part[2] != category):
        raise Refused('Unrelated clothing, hair, core or unknown parts changed; stop before another mutation')
    return (row['key'], row['state'], category) in now


def restoration_item(report, row):
    parts = [part for part in snapshot_key(report['baseline'])[1] if part[2] == row['category']]
    if len(parts) != 1:
        return None
    matches = [entry for entry in report['rows']
               if (entry['key'], entry['state'], entry['category']) == parts[0]
               and entry.get('label') and entry.get('body') in ('female', 'male', 'any')
               and entry.get('outcome') != 'blocked-unresolved-prepared-mapping']
    return min(matches, key=lambda entry: entry['id']) if matches else None


def require_idle(status):
    if not isinstance(status, dict) or 'wardrobe_gameplay' not in status or 'wardrobe_flow' not in status:
        raise Refused('Fresh status lacks wardrobe cleanup fields')
    for group, fields in {'wardrobe_gameplay': ('pending', 'resources_held', 'provider_pending'),
                          'wardrobe_flow': ('active', 'recovery_pending')}.items():
        if any(type(status[group].get(field)) is not bool for field in fields):
            raise Refused('Fresh status omits exact ownership flags: ' + group)
    watched = {
        'wardrobe_gameplay': ('pending', 'held', 'resources_held', 'provider_pending'),
        'feature_gameplay': ('pending',),
        'wardrobe_flow': ('active', 'recovery_pending'),
        'mandy_with_clothes': ('active', 'resources_held'),
        'body_detail': ('active', 'resources_held', 'provider_lease_held', 'child_lease_held'),
        'appearance_persistence': ('resources_held', 'provider_pending', 'provider_resources_held'),
        'catalogue_features': ('active',), 'waypoint_travel': ('active', 'freeze_owned', 'focus_owned'),
        'owned_armor': ('active',), 'armor_profile': ('active', 'restoration_receipt_held'),
        'jason_player_wardrobe': ('active', 'held', 'blocks_gameplay_actions'),
        'jason_npc_wardrobe': ('active', 'held', 'resources_held', 'session'),
    }
    for group, flags in watched.items():
        value = status.get(group) or {}
        if any(value.get(flag) for flag in flags):
            raise Pending('Cleanup not yet complete: ' + group)


class Auditor:
    """Persisted phase machine; observation/transport are injectable for tests."""
    def __init__(self, transport, observer, timeout=60):
        self.transport, self.observer, self.timeout = transport, observer, timeout
        self.report = transport.report

    def settle(self, reply):
        pending = self.report['pending']
        context = pending['context']
        if context.get('kind') in ('apply', 'restore'):
            row = next(item for item in self.report['rows'] if item['id'] == context['item'])
            final = reply.get('audit_wardrobe_result')
            if ((reply.get('ok') and not final)
                    or (final and final.get('source_resources_held') is not False)):
                raise Pending('Original gameplay completion did not prove source-resource release')
            row[context['kind'] + '_receipt'] = reply
            row['phase'] = 'verify_' + context['kind']
        elif context.get('kind') != 'status':
            raise Refused('Unknown journal phase')
        self.report['pending'] = None
        self.transport.save()
        return reply

    def command(self, action, value='', context=None):
        self.transport.begin(action, value, context=context)
        return self.settle(self.transport.resolve(self.timeout))

    def idle(self):
        reply = self.command('status', context={'kind': 'status'})
        if reply.get('ok') is not True:
            raise Refused('Fresh correlated status was refused')
        require_idle(reply.get('result'))

    def run(self, limit=1, selected=()):
        if set(selected) - {row['id'] for row in self.report['rows']}:
            raise Refused('Requested stable item ID is absent from this exact catalog')
        if self.report.get('pending'):
            # Resolve ONLY the original UUID; begin is never called here.
            self.settle(self.transport.resolve(self.timeout))
        self.idle()
        if self.report['baseline'] is None:
            self.report['baseline'] = self.observer()
            snapshot_key(self.report['baseline'])
            self.transport.save()
        attempted = 0
        for row in self.report['rows']:
            if row['phase'] == 'done' or (selected and row['id'] not in selected):
                continue
            if attempted >= limit:
                break
            if row['phase'] in ('apply_wait', 'restore_wait'):
                raise Pending('Journal contains a submission boundary without a receipt; reconcile, never resend')
            if row['phase'] == 'ready':
                current = self.observer()
                assert_actor(self.report['baseline'], current)
                if snapshot_key(current) != snapshot_key(self.report['baseline']):
                    raise Refused('Starting outfit differs from captured audit baseline')
                original = restoration_item(self.report, row)
                if original is None:
                    row.update(phase='done', outcome='blocked-no-exact-single-item-restoration')
                    self.transport.save()
                    continue
                row.update(restore_action=original['action'], phase='apply_wait')
                self.transport.save()
                self.command('activate', row['action'], {'kind': 'apply', 'item': row['id']})
            if row['phase'] == 'verify_apply':
                self.idle()
                actual = self.observer()
                verified = apply_observation(self.report['baseline'], actual, row)
                row['applied_observation'] = actual
                row['selected_state_verified'] = verified
                row['outcome'] = ('selected-state-confirmed' if verified and row['apply_receipt'].get('ok')
                                  else 'rejected' if not row['apply_receipt'].get('ok') else 'selected-state-mismatch')
                row['phase'] = 'restore_ready'
                self.transport.save()
            if row['phase'] == 'restore_ready':
                self.idle()
                actual = self.observer()
                apply_observation(self.report['baseline'], actual, row)
                if snapshot_key(actual) == snapshot_key(self.report['baseline']):
                    row.update(phase='done', restored=True, restoration='already-exact-baseline')
                    self.transport.save()
                else:
                    row['phase'] = 'restore_wait'
                    self.transport.save()
                    self.command('activate', row['restore_action'], {'kind': 'restore', 'item': row['id']})
            if row['phase'] == 'verify_restore':
                self.idle()
                actual = self.observer()
                assert_actor(self.report['baseline'], actual)
                row['restored_observation'] = actual
                if not row['restore_receipt'].get('ok') or snapshot_key(actual) != snapshot_key(self.report['baseline']):
                    row['restoration_failure'] = 'Captured outfit was not restored exactly; stop'
                    self.transport.save()
                    raise Refused(row['restoration_failure'])
                row.update(phase='done', restored=True, restoration='exact-selected-parts-readback')
                self.transport.save()
            attempted += 1
        return {'rows': len(self.report['rows']), 'done': sum(row['phase'] == 'done' for row in self.report['rows']),
                'attempted_this_run': attempted, 'physical_fit_verified': False}


class LiveObserver:
    def __init__(self, state, home, qualification, exe, state_path):
        if (qualification.get('qualified') is not True or qualification.get('pid') != state['pid']
                or str(qualification.get('creation_filetime')) != str(state['identity']['created'])
                or qualification.get('title_sha256') != live.TITLE_SHA256):
            raise Refused('Current process-bound appearance qualification required')
        self.state, self.process = state, live.Process(state)
        try:
            size, self.tails = live.profile(Path(exe))
            # Existing qualification receipts do not carry a base. Reuse the
            # bounded known-module/current-run-log locator, never scan memory.
            self.title = live.find_title(live.BudgetReader(self.process.read, 4 << 20),
                                         self.process, Path(state_path), size, self.tails)
            if not all(self.process.read(self.title + rva, len(data)) == data for rva, data in self.tails):
                raise Refused('Mapped title fingerprints differ')
            log_path = Path(home) / 'shvi.log'
            if log_path.stat().st_size > 8 << 20:
                raise Refused('Run log exceeds bounded player-global receipt size')
            log = log_path.read_text(encoding='utf-8', errors='replace')
            globals_found = {int(value, 16) for value in re.findall(r'player ped global ([0-9A-Fa-f]+)', log)}
            if len(globals_found) != 1:
                raise Refused('Expected one current-run player global')
            self.player_global = globals_found.pop()
            if not self.title <= self.player_global < self.title + size - 8:
                raise Refused('Player global is outside qualified title')
        except Exception:
            self.process.close()
            raise

    def __call__(self):
        snapshots = []
        for _ in range(3):
            self.process.verify()
            reader = live.BudgetReader(self.process.read, 1 << 20, calls=2048)
            if not all(reader.read(self.title + rva, len(data)) == data for rva, data in self.tails):
                raise Refused('Mapped title changed')
            selected = active.selected_kits(reader, self.title, self.player_global, include_definitions=True)
            snapshots.append({'actor': {'pid': self.state['pid'], 'identity': self.state['identity'],
                                       'ped': selected['ped'], 'ecs_handle': selected['ecs_handle'],
                                       'model': selected['model']}, 'parts': selected['selected_kits']})
            time.sleep(.05)
        if any(snapshot_key(value) != snapshot_key(snapshots[0]) for value in snapshots[1:]):
            raise Pending('Three independent actual appearance reads did not agree')
        self.process.verify()
        return snapshots[-1]

    def close(self):
        self.process.close()


def run(args):
    state = read_json(args.state)
    home = Path(state['native_environment']['SHVI_HOME'])
    if args.registered_context:
        candidate = registered_source(state, args.registered_context, args.registered_manifest)
        fingerprint = candidate['catalogue_sha256']
    else:
        catalogue_path = args.catalogue or home / 'wardrobe-prepared.json'
        with catalogue_path.open('rb') as source:
            raw = source.read((64 << 20) + 1)
        if len(raw) > 64 << 20:
            raise Refused('Prepared wardrobe exceeds64MiB')
        fingerprint = hashlib.sha256(raw).hexdigest()
        candidate = new_report(state, json.loads(raw.decode('utf-8-sig')), fingerprint)
    out = private_output(args.out, root=PRIVATE)
    if args.resume:
        report = read_json(out)
        if (report.get('schema') != SCHEMA or report.get('process') != {'pid': state['pid'], 'identity': state['identity']}
                or report.get('catalogue_sha256') != fingerprint):
            raise Refused('Resume requires exact process generation and prepared catalog')
    else:
        if out.exists():
            raise Refused('Choose a new journal or --resume')
        report = candidate
        write_json(out, report)
    if not args.execute:
        return {'journal': str(out), 'rows': len(report['rows']), 'executed': False,
                'next': 'Use --resume --execute --disposable-checkpoint after qualification'}
    if not args.disposable_checkpoint:
        raise Refused('Execution requires --disposable-checkpoint acknowledgement')
    if identity(state['pid']) != state['identity'] or sha256(state['binary']) != state['binary_sha256']:
        raise Refused('Owned process/executable fingerprint changed')
    exe = args.exe or state.get('game_executable')
    if not exe:
        raise Refused('Supply the original configured game executable for fingerprinting')
    observer = LiveObserver(state, home, read_json(home / 'appearance_qualification.json'), exe, args.state)
    try:
        return Auditor(AuditTransport(state, home, report, out), observer, args.timeout).run(args.limit, args.item)
    finally:
        observer.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--catalogue', type=Path)
    parser.add_argument('--registered-context', type=Path,
                        help='Private existing wardrobe context; label overlay only, not historical registration authority')
    parser.add_argument('--registered-manifest', type=Path,
                        help='Current process read-only wardrobe_catalog_export manifest')
    parser.add_argument('--exe', type=Path)
    parser.add_argument('--resume', action='store_true')
    parser.add_argument('--execute', action='store_true')
    parser.add_argument('--disposable-checkpoint', action='store_true')
    parser.add_argument('--limit', type=int, default=1)
    parser.add_argument('--item', action='append', default=[])
    parser.add_argument('--timeout', type=float, default=60)
    args = parser.parse_args()
    if not 1 <= args.limit <= 4096 or not .1 <= args.timeout <= 300:
        parser.error('Limit must be1..4096 and timeout0.1..300 seconds')
    if bool(args.registered_context) != bool(args.registered_manifest) or (args.catalogue and args.registered_context):
        parser.error('Use --catalogue OR both --registered-context and --registered-manifest')
    try:
        print(json.dumps(run(args), indent=2))
        return 0
    except Pending as error:
        print(json.dumps({'pending': True, 'journal': str(args.out), 'message': str(error)}))
        return 2
    except (Refused, live.Refusal, OSError, ValueError, KeyError) as error:
        print(json.dumps({'refused': True, 'journal': str(args.out), 'message': str(error)}))
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
