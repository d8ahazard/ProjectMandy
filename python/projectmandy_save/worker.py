"""Local-only JSON worker for inspection, semantic comparisons and staged edits."""
from __future__ import annotations

import collections
import importlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid

from . import codec, outfits
from projectmandy_paths import save_engine

ENGINE_COMMIT = '90f54dbe63e001d80c5243e0eadd094b9c9e881d'
DEFAULT_ENGINE = save_engine()
REPO = Path(__file__).resolve().parents[2]
ALLOWED_EDITS = {'world', 'money', 'ammo', 'stats', 'guns', 'completion', 'raw'}


def engine():
    """Load an explicit external, pinned GPL implementation without copying it."""
    root = Path(os.environ.get('PROJECT_MANDY_SAVE_ENGINE', str(DEFAULT_ENGINE))).resolve()
    if root == REPO or REPO in root.parents:
        raise codec.SaveError('The external save engine must stay outside the Project Mandy repository')
    if not (root / 'story-workbench/engine/money.py').is_file():
        raise codec.SaveError('Save engine unavailable; run tools/setup_save_engine.py')
    ref = subprocess.check_output(['git', '-C', str(root), 'rev-parse', 'HEAD'], text=True).strip()
    if ref != ENGINE_COMMIT:
        raise codec.SaveError('Save engine revision does not match the pinned version')
    status = subprocess.run(['git', '-C', str(root), 'diff', '--quiet', ENGINE_COMMIT, '--',
                             'story-workbench/engine', 'story-workbench/NOTICE', 'story-workbench/LICENSE'],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if status.returncode:
        raise codec.SaveError('Pinned save engine has changed')
    path = str(root / 'story-workbench/engine')
    if path not in sys.path:
        sys.path.insert(0, path)
    return importlib.import_module('money'), importlib.import_module('savedit'), root


def _plain(value):
    """Semantic diagnostics only; never used to write JSON back to a save."""
    if isinstance(value, codec.ObjectPairs):
        keys = collections.Counter(k for k, _ in value)
        if any(n > 1 for n in keys.values()):
            return {'$ordered_object_pairs': [[k, _plain(v)] for k, v in value]}
        return {k: _plain(v) for k, v in value}
    if isinstance(value, (list, tuple)):
        return [_plain(v) for v in value]
    if isinstance(value, dict):
        return {k: _plain(v) for k, v in value.items()}
    if type(value) is int and abs(value) > 2**53 - 1:
        return {'$integer_decimal': str(value)}
    return value


def _inventory_graph(document, list_key='$0xfc8f2620'):
    """Join inventory rows by InventoryId/GUID, retaining exact integer IDs."""
    block = next((b for b in document.blocks if b.key == 'code:d3f59a5e'), None)
    if block is None:
        return {}
    payload = codec.member(codec.member(block.value, '$0x7a47cb05'), '$0xd3f59a5e')
    inventories = codec.member(payload, '$0x789bdd41')
    result = {}
    seen = set()
    columns = {'guid': '$0xb4bfeab1', 'parent_index': '$0xc5730137', 'item': '$0xbe8e255c',
               'slot': '$0x12ae4287', 'quantity': '$0xe3fead7a', 'equipped': '$0x63b44f39'}
    def array(parent, key):
        value = codec.member(parent, key)
        if isinstance(value, codec.ObjectPairs):
            values = [v for k, v in value if k == '$data']
            if len(values) > 1:
                raise codec.SaveError('Ambiguous typed array')
            return values[0] if values else []
        return value
    for inventory in inventories:
        ident = codec.member(inventory, '$0x3e226822') & 0xffffffff
        name = f'{ident:08x}'
        if name in seen:
            raise codec.SaveError('Duplicate inventory identity')
        seen.add(name)
        if list_key != '$0xfc8f2620' and not any(k == list_key for k, _ in inventory):
            # A missing secondary inventory is unknown, not a verified empty
            # wardrobe. Keep the main-list diagnostic contract unchanged.
            continue
        main = codec.member(inventory, list_key)
        parents = array(inventory, '$0xd558e4da')
        arrays = {k: array(main, v) for k, v in columns.items()}
        sizes = {len(v) for v in arrays.values()}
        if len(sizes) != 1:
            raise codec.SaveError('Inventory parallel-array mismatch')
        rows = {}
        for values in zip(*(arrays[k] for k in columns)):
            row = dict(zip(columns, values))
            key = str(row.pop('guid'))
            parent_index = row.pop('parent_index')
            if type(parent_index) is not int or not 0 <= parent_index < len(parents):
                raise codec.SaveError('Inventory parent index outside parent GUID table')
            row['parent_guid'] = str(parents[parent_index])
            if key in rows:
                raise codec.SaveError('Duplicate GUID in inventory')
            rows[key] = row
        result[name] = rows
    return result


def _inventory_owners(document):
    block = next((b for b in document.blocks if b.key == 'code:d3f59a5e'), None)
    if block is None:
        return {}
    payload = codec.member(codec.member(block.value, '$0x7a47cb05'), '$0xd3f59a5e')
    inventories = codec.member(payload, '$0x789bdd41')
    result = {}
    seen = set()
    for index, inventory in enumerate(inventories):
        identity = codec.member(inventory, '$0x3e226822') & 0xffffffff
        if identity in seen:
            raise codec.SaveError('Ambiguous inventory owner identity')
        seen.add(identity)
        result[index] = {'owner_inventory_id': f'0x{identity:08x}',
                         'character': {0xc0000002: 'lucia', 0xc0000003: 'jason'}.get(identity, 'unmapped')}
    return result


def _stats_graph(document):
    block = next((b for b in document.blocks if b.key == 'code:0635cbd9'), None)
    if block is None:
        return {}
    _, savedit, _ = engine()
    groups, tables = savedit.stat_rows(block.raw)
    result = {}
    for group, data in groups.items():
        for index, value in enumerate(data['value']):
            key = ':'.join(str(tables[kind][data[kind][index]]) for kind in ('base', 'qual', 'owner'))
            key = str(group) + ':' + key
            if key in result:
                raise codec.SaveError('Duplicate statistic semantic identity')
            result[key] = value
    return result


def _player_state(document):
    """Read named fields without assuming which of the positions wins on load."""
    blocks = {b.key: b.value for b in document.blocks}
    result = {}
    def at(block, path):
        value = blocks[block]
        for key in path:
            value = codec.member(value, key)
        return value
    try:
        ped = at('code:e528fe31', ['$0x7a47cb05', '$0xe528fe31'])
        result['health'] = codec.member(ped, '$0x0834e1d0')
        result['maximum_health'] = codec.member(ped, '$0x4802abf7')
        result['saved_ped_position'] = _plain(codec.member(ped, '$0x0c928991'))
    except (KeyError, codec.SaveError):
        pass
    try:
        spawn = at('script:ec2a7ce9', ['$0x24d043f2', '$0xec2a7ce9', '$0x45a134ec', '$0xdee94c27'])
        result['last_save_position'] = _plain(codec.member(spawn, '$0x2118c848'))
        result['last_player_character_hash'] = codec.member(spawn, '$0x72f469e2')
    except (KeyError, codec.SaveError):
        pass
    return result


def _leaves(value, path=''):
    if isinstance(value, codec.ObjectPairs):
        occurrence = collections.Counter()
        for key, child in value:
            occurrence[key] += 1
            escaped = key.replace('~', '~0').replace('/', '~1')
            # These are diagnostic paths, not writable JSON pointers.
            yield from _leaves(child, path + '/' + escaped + f'[#member={occurrence[key]}]')
    elif isinstance(value, list):
        for index, child in enumerate(value):
            yield from _leaves(child, path + '/' + str(index))
    else:
        yield path, (type(value).__name__, value)


def inspect(save, include_catalog=False):
    document = save.document
    stats = [codec.json_stats(b.value) for b in document.blocks]
    result = {'input': str(save.path), 'input_sha256': codec.digest(save.raw), 'format': 'ASAV' if save.metadata else 'JSAV',
              'header': save.header, 'body_sha256': codec.digest(document.raw), 'code_blocks': document.code_count,
              'script_blocks': document.script_count, 'duplicate_key_count': sum(len(s['duplicate_keys']) for s in stats),
              'wide_integer_tokens': sum(s['types'].get('wide_integer_tokens', 0) for s in stats),
              'runtime_qualified': False, 'summary_lines': [], 'reader_errors': [], 'player_state': _player_state(document)}
    if save.header:
        result['summary_lines'].append(save.header['display'])
    try:
        money, savedit, _ = engine()
        accounts = money.scan(document.raw)
        owners = _inventory_owners(document)
        items = [{key: row[key] for key in ('inv', 'idx', 'kind', 'value', 'max', 'spendable', 'stuck', 'stacks') if key in row}
                 for row in accounts['items']]
        for row in items:
            row.update(owners.get(row['inv'], {'character': 'unmapped', 'owner_inventory_id': None}))
            row['ownership_scope'] = 'shared_account' if row['kind'] in ('bank', 'savings') else 'character_inventory'
        result['money'] = items
        for row in items:
            if row['kind'] in ('cash', 'bank', 'savings'):
                who = 'Shared' if row['ownership_scope'] == 'shared_account' else row['character'].capitalize()
                result['summary_lines'].append(f"{who} {row['kind']}: ${row['value']:,}")
        result['frozen_funds'] = accounts.get('frozenFunds', [])
        world = importlib.import_module('world').read(document.raw)
        result['world'] = world
        result['summary_lines'].append('Health: ' + str(world['health']))
        if include_catalog:
            result['ammo'] = savedit.ammo(savedit.section(document.raw, money.SEC_INV))
            ammo_indices = collections.Counter()
            for row in result['ammo']:
                row.update(owners.get(row['inv'], {'character': 'unmapped', 'owner_inventory_id': None}))
                row['ammo_index'] = ammo_indices[row['character']]
                ammo_indices[row['character']] += 1
            result['featured_stats'] = savedit.featured(savedit.section(document.raw, money.SEC_STAT))
    except Exception as error:
        result['reader_errors'].append(type(error).__name__ + ': ' + str(error))
    result['summary_lines'].append('Save/reload validation required for edited copies')
    return result


def compare(before, after, limit=100):
    left = {b.key: b for b in before.document.blocks}
    right = {b.key: b for b in after.document.blocks}
    changed = [{'block': key, 'before_sha256': codec.digest(left[key].raw), 'after_sha256': codec.digest(right[key].raw)}
               for key in sorted(left.keys() & right.keys()) if left[key].raw != right[key].raw]
    result = {'before_sha256': codec.digest(before.raw), 'after_sha256': codec.digest(after.raw),
              'added_blocks': sorted(right.keys() - left.keys()), 'removed_blocks': sorted(left.keys() - right.keys()),
              'changed_blocks': changed, 'semantic_differences': [], 'reader_errors': []}
    fields = []
    field_count = 0
    for row in changed:
        # Inventory and statistic arrays are joined by their identities below.
        if row['block'] in ('code:d3f59a5e', 'code:0635cbd9'):
            continue
        a = dict(_leaves(left[row['block']].value))
        b = dict(_leaves(right[row['block']].value))
        for path in sorted(a.keys() | b.keys()):
            if path not in a or path not in b or a[path] != b[path]:
                field_count += 1
                if len(fields) < limit:
                    fields.append({'block': row['block'], 'path': path,
                                   'before': _plain(a.get(path)), 'after': _plain(b.get(path))})
    result['field_differences'] = {'count': field_count, 'details': fields, 'truncated': field_count > len(fields),
                                  'note': 'Positional diagnostics; array reordering is not a semantic value change.'}
    a_state, b_state = _player_state(before.document), _player_state(after.document)
    result['player_changes'] = [{'field': key, 'before': a_state.get(key), 'after': b_state.get(key)}
                                for key in sorted(a_state.keys() | b_state.keys()) if a_state.get(key) != b_state.get(key)]
    for kind, reader in [('inventory', _inventory_graph), ('statistic', _stats_graph)]:
        try:
            a, b = reader(before.document), reader(after.document)
            count = 0
            details = []
            if kind == 'inventory':
                a = {(owner, guid): value for owner, rows in a.items() for guid, value in rows.items()}
                b = {(owner, guid): value for owner, rows in b.items() for guid, value in rows.items()}
            for key in sorted(a.keys() | b.keys()):
                if key not in a or key not in b or a[key] != b[key]:
                    count += 1
                    if len(details) < limit:
                        details.append({'identity': key, 'before': _plain(a.get(key)), 'after': _plain(b.get(key))})
            result['semantic_differences'].append({'kind': kind, 'count': count, 'details': details,
                                                  'truncated': count > len(details)})
        except Exception as error:
            result['reader_errors'].append(kind + ': ' + type(error).__name__ + ': ' + str(error))
    result['summary_lines'] = [f'{len(changed)} changed save blocks'] + [f"{d['count']} changed {d['kind']} records" for d in result['semantic_differences']]
    result['summary_lines'] += [f"{row['field']}: {row['before']} -> {row['after']}" for row in result['player_changes']]
    return result


def edit(save, output_dir, edits):
    if not isinstance(edits, dict) or edits.keys() - ALLOWED_EDITS:
        raise codec.SaveError('Unsupported edit categories')
    if edits.get('money') or edits.get('ammo') or edits.get('guns') or any(
            key in (edits.get('world') or {}) for key in ('lucia', 'jason', 'relationship')):
        owners = _inventory_owners(save.document)
        # The pinned upstream writer uses inv+1 for statistics mirrors. Reading
        # an owner is general; writing a reordered layout is not yet supported.
        if owners.get(0, {}).get('character') != 'lucia' or owners.get(1, {}).get('character') != 'jason':
            raise codec.SaveError('Owner layout differs from the verified external writer; no changes made')
    _check_output(save, output_dir)
    _, savedit, root = engine()
    body, changes = savedit.apply(save.document.raw, edits)
    notices = [root / 'story-workbench' / name for name in ('LICENSE', 'NOTICE', 'CREDITS.md')]
    return _stage(save, output_dir, body, changes, {'adapter': 'Twiggy4K Story Workbench', 'commit': ENGINE_COMMIT}, notices)


def add_outfit(save, preset, output_dir):
    _check_output(save, output_dir)
    body, change = outfits.add_preset(save.document, preset)
    result = _stage(save, output_dir, body, [change], {'adapter': 'Project Mandy saved-outfit writer',
                    'research': 'Save Garage by NotHGM (GPL-3.0) layout notes and outfit identifiers'}, [])
    who = change['character'].title()
    result['summary_lines'] = ([f"{change['name']} is already one of {who}'s saved outfits"] if change['already_present'] else
                               [f"{change['name']} added to {who}'s saved outfits (slot {change['slot']})"]) + result['summary_lines'][1:]
    return result


def _check_output(save, output_dir):
    target = Path(output_dir).resolve()
    if target.exists() or target == REPO or REPO in target.parents:
        raise codec.SaveError('Output must be a NEW directory outside the repository')
    if target == save.path.parent or save.path.parent in target.parents:
        raise codec.SaveError('Output may not be inside the original save folder')


def _stage(save, output_dir, body, changes, engine_info, notices):
    target = Path(output_dir).resolve()
    before_hash = codec.digest(codec.stable_read(save.path))
    if before_hash != codec.digest(save.raw):
        raise codec.SaveError('Input changed since inspection')
    data, metadata, manifest = codec.rebuild_plain(save, body)
    target.parent.mkdir(parents=True, exist_ok=True)
    stage = target.parent / ('.' + target.name + '.part-' + uuid.uuid4().hex)
    stage.mkdir()
    try:
        container = stage / 'container'
        container.mkdir()
        if metadata is not None:
            for name, value in [('0', data), ('1', metadata), ('manifest', manifest)]:
                (container / name).write_bytes(value)
            checked = codec.read_save(container / '0')
        else:
            (container / 'edited.jsav').write_bytes(data)
            checked = codec.read_save(container / 'edited.jsav')
        if checked.document.raw != body:
            raise codec.SaveError('Staged container decode differs from intended edit')
        if codec.digest(codec.stable_read(save.path)) != before_hash:
            raise codec.SaveError('Original changed while editing; no output promoted')
        receipt = {'schema': 1, 'input': str(save.path), 'input_sha256': before_hash, 'output_sha256': codec.digest(data),
                   'body_sha256': codec.digest(body), 'changes': changes, 'original_unchanged': True,
                   'engine': engine_info,
                   'runtime_qualified': False, 'requires_reload_validation': True,
                   'notes': 'Plain ASAV output requires the matching runtime plain-save profile; never overwrite a live save.'}
        (stage / 'edit-manifest.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
        for notice in notices:
            shutil.copy2(notice, stage / ('ENGINE-' + notice.name))
        # Defender/indexers can briefly retain freshly closed output handles.
        # Promotion never replaces a destination and retries only our own stage.
        for attempt in range(5):
            try:
                stage.rename(target)
                break
            except PermissionError:
                if attempt == 4 or target.exists():
                    raise
                time.sleep(0.05 * (attempt + 1))
        return dict(receipt, output_dir=str(target), input_for_reload=str(target / 'container' / ('0' if metadata else 'edited.jsav')),
                    summary_lines=[f'{len(changes)} edits staged', 'Original preserved', 'Reload validation required'])
    except Exception:
        # stage is a fresh, UUID-owned direct child of the verified output parent.
        if stage.parent == target.parent and stage.name.startswith('.' + target.name + '.part-'):
            shutil.rmtree(stage)
        raise


def money_request(save, account, character, value, output_dir):
    if type(value) is not int or value < 0:
        raise codec.SaveError('Money value must be a nonnegative whole number')
    account = {'checking': 'bank', 'family_savings': 'savings'}.get(account, account)
    if account not in ('cash', 'bank', 'savings'):
        raise codec.SaveError('Account must be cash, checking/bank or savings')
    view = inspect(save)
    if view['reader_errors']:
        raise codec.SaveError('Money reader unavailable: ' + '; '.join(view['reader_errors']))
    rows = [row for row in view['money'] if row['kind'] == account]
    if account == 'cash':
        if character not in ('lucia', 'jason'):
            raise codec.SaveError('Cash changes require character lucia or jason')
        rows = [row for row in rows if row['character'] == character]
    if len(rows) != 1:
        raise codec.SaveError('Requested account is missing or ambiguous; editing refused')
    row = rows[0]
    maximum = row.get('max')
    if value == row['value']:
        result = edit(save, output_dir, {})
        result['selected_account'] = row
        return result
    if type(maximum) is int and value > maximum:
        raise codec.SaveError(f'Requested balance exceeds this account\'s supported limit ({maximum})')
    change = {key: row[key] for key in ('inv', 'idx', 'value')}
    change['newValue'] = value
    result = edit(save, output_dir, {'money': [change]})
    result['selected_account'] = row
    return result


def refill_ammo(save, character, output_dir):
    if character not in ('lucia', 'jason', 'all'):
        raise codec.SaveError('Ammo refill requires character lucia, jason or all')
    view = inspect(save, include_catalog=True)
    if view['reader_errors'] or 'ammo' not in view:
        raise codec.SaveError('Ammo reader unavailable')
    changes = []
    skipped = []
    for row in view['ammo']:
        if character != 'all' and row['character'] != character:
            continue
        full = row.get('full')
        if type(full) is not int:
            skipped.append(row['type'])
            continue
        if full > row['value']:
            changes.append({key: row[key] for key in ('inv', 'idx', 'type', 'value')} | {'newValue': full})
    result = edit(save, output_dir, {'ammo': changes})
    result['skipped_unknown_full_loads'] = skipped
    return result


def ammo_request(save, owner, ammo_index, value, output_dir):
    if owner not in ('lucia', 'jason') or type(ammo_index) is not int or ammo_index < 0 or type(value) is not int:
        raise codec.SaveError('Ammo edit requires owner, zero-based owner ammo_index, and whole-number value')
    view = inspect(save, include_catalog=True)
    if view['reader_errors'] or 'ammo' not in view:
        raise codec.SaveError('Ammo reader unavailable')
    matches = [row for row in view['ammo'] if row['character'] == owner and row['ammo_index'] == ammo_index]
    if len(matches) != 1:
        raise codec.SaveError('Ammo row is missing or ambiguous')
    row = matches[0]
    change = {key: row[key] for key in ('inv', 'idx', 'type', 'value')}
    change['newValue'] = value
    result = edit(save, output_dir, {'ammo': [change]})
    result['selected_ammo'] = row
    return result


def dispatch(request):
    ident, op = request.get('id'), request.get('op')
    try:
        if op == 'capabilities':
            result = {'operations': ['capabilities', 'inspect', 'catalog', 'compare', 'edit', 'money_request', 'edit_money', 'edit_ammo', 'edit_refill_ammo', 'edit_add_outfit'],
                      'edit_categories': sorted(ALLOWED_EDITS), 'outfit_presets': sorted(outfits.PRESETS), 'engine_commit': ENGINE_COMMIT,
                      'runtime_qualified': False, 'encrypted_asav_supported': False,
                      'summary_lines': ['Inspect / compare / staged editing', 'Private plain ASAV-v2 or JSAV-v3 inputs']}
        elif op in ('inspect', 'catalog'):
            result = inspect(codec.read_save(request['input']), include_catalog=op == 'catalog')
        elif op == 'compare':
            result = compare(codec.read_save(request['before']), codec.read_save(request['after']),
                             limit=max(0, min(int(request.get('limit', 100)), 1000)))
        elif op == 'edit':
            result = edit(codec.read_save(request['input']), request['output_dir'], request.get('edits', {}))
        elif op in ('money_request', 'edit_money'):
            result = money_request(codec.read_save(request['input']), request.get('account'), request.get('character', request.get('owner')),
                                   request.get('value'), request['output_dir'])
        elif op == 'edit_ammo':
            result = ammo_request(codec.read_save(request['input']), request.get('owner', request.get('character')),
                                  request.get('ammo_index'), request.get('value'), request['output_dir'])
        elif op == 'edit_refill_ammo':
            result = refill_ammo(codec.read_save(request['input']), request.get('character', request.get('owner', 'lucia')), request['output_dir'])
        elif op == 'edit_add_outfit':
            result = add_outfit(codec.read_save(request['input']), request.get('preset'), request['output_dir'])
        else:
            raise codec.SaveError('Unknown operation')
        return {'id': ident, 'ok': True, 'op': op, 'result': result, 'error': None}
    except Exception as error:
        return {'id': ident, 'ok': False, 'op': op, 'result': None,
                'error': {'type': type(error).__name__, 'message': str(error)}}
