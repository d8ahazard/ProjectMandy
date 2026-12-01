"""Read-only wardrobe catalog service. Game metadata and outputs remain private."""
from __future__ import annotations

import ast
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import uuid

from projectmandy_save import codec
from projectmandy_save.worker import _inventory_graph

REPO = Path(__file__).resolve().parents[2]
PRIVATE = Path('D:/XValkyrie-cache/ProjectMandy/wardrobe')
ENGINE = Path('D:/XValkyrie-cache/ProjectMandy/deps/gta-vi-save-tools')
PIN = '90f54dbe63e001d80c5243e0eadd094b9c9e881d'
SOURCES = {'scene', 'owned', 'full_compatible_catalog'}
BODIES = {'current', 'female', 'male'}
MANDY_IDENTITY = (
    0xda41b1ae, 0x9342c964, 0xadb206b7, 0x9a20772d, 0x806b7d17, 0x2d338191,
    0x7733f39e, 0x8ee41e40, 0xbdee046e, 0xa28df068, 0x14e0819e, 0xe50b1137,
    0xe2cf81e3, 0x78dbdd55, 0x1959e557, 0xa58d2940, 0xe98904df, 0x75d96b01,
    0xca9a0cef, 0xba26c63b, 0xe180d739, 0x03ff7512, 0x53f9a174, 0x0a2d00a2,
    0x72c83830, 0x4f8b73eb, 0x5d788b10,
)
# Original query vocabulary, not extracted item/catalog tables. Hash matches
# provide readable category candidates; unrecognized categories stay protected.
CLOTHING_NAMES = ('shoes', 'shorts', 'shirts', 'pants', 'skirts', 'dresses', 'coats',
                  'jackets', 'hats', 'socks', 'gloves', 'bracelets', 'necklaces',
                  'watches', 'earrings', 'rings', 'belts', 'bags', 'tops', 'bottoms',
                  'hoodies', 'basebottoms', 'tanktops', 'undies', 'boots', 'dress',
                  'piercings', 'armortorso', 'bras', 'tshirts', 'braceletleft',
                  'shades', 'sweatshirts')
IDENTITY_NAMES = ('head', 'heads', 'hair', 'eyes', 'teeth', 'skin', 'face', 'body',
                  'fingernails', 'toenails', 'nails', 'bodyhair', 'haircolor', 'browscolor',
                  'eyebrows', 'eyelashes', 'beard', 'bodynipples', 'bodygenitals',
                  'chesthair', 'chesthaircolor', 'eyecaps', 'makeupblush',
                  'makeupeyeshadow', 'makeuplipstick')
CATEGORY_NAMES = {codec.signed_joaat(name.encode()): name
                  for name in CLOTHING_NAMES + IDENTITY_NAMES}
CATEGORY_LABELS = {
    'braceletleft': 'Left bracelet', 'armortorso': 'Body armor',
    'basebottoms': 'Base bottoms', 'undies': 'Underwear',
    'tanktops': 'Tank tops', 'tshirts': 'T-shirts',
}
KEY_PATTERN = re.compile(r'(?:0x)?[0-9a-fA-F]{1,8}')


def key(value):
    if type(value) is int:
        return value & 0xffffffff
    if isinstance(value, str) and KEY_PATTERN.fullmatch(value):
        return int(value.removeprefix('0x'), 16)
    raise ValueError('Expected a 32-bit hexadecimal metadata key')


def hx(value):
    return f'0x{key(value):08x}'


def _pairs(pairs):
    out = {}
    for name, value in pairs:
        if name in out:
            raise ValueError('Duplicate report object member')
        out[name] = value
    return out


def read_report(path):
    path = Path(path)
    if path.stat().st_size > 16 << 20:
        raise ValueError('Metadata report exceeds the bounded read size')
    raw = codec.stable_read(path)
    return json.loads(raw, object_pairs_hook=_pairs), {
        'path': str(path.resolve()), 'sha256': hashlib.sha256(raw).hexdigest(),
    }


def apply_display_names(items, meta, path):
    """Overlay verified item text without creating wearability or ownership proof."""
    report, receipt = read_report(path)
    if (report.get('schema') != 1 or report.get('status') != 'runtime_item_display_names' or
            report.get('read_only') is not True or
            report.get('title_sha256') != 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'):
        raise ValueError('Item-name overlay lacks its qualified title/text provenance')
    rows = report.get('rows')
    if not isinstance(rows, list) or len(rows) > 32768:
        raise ValueError('Item-name overlay exceeds its bounded row count')
    names = {}
    by_key = collections.defaultdict(set)
    for row in rows:
        ident, category = key(row['key']), key(row['category'])
        name = row.get('item_name_text')
        if (row.get('runtime_text_verified') is not True or not isinstance(name, str) or
                not name or len(name.encode('utf-8')) > 512 or not name.isprintable()):
            raise ValueError('Item-name overlay contains unverified or invalid text')
        # A broader export may contain parts outside this frozen catalogue.
        # Do not use its labels to expand or reclassify that catalogue.
        if category not in meta['leaves'].get(ident, set()):
            continue
        token = ident, category
        if token in names and names[token] != name:
            raise ValueError('Item-name overlay contains conflicting names')
        names[token] = name
        by_key[ident].add(category)
    matched = 0
    for item in items:
        raw = (item.get('runtime_key') or item.get('runtime_candidate_key') or
               item.get('key') or item.get('item_hash'))
        if raw is None:
            continue
        ident = key(raw)
        category = (item.get('runtime_category') or item.get('runtime_candidate_category') or
                    item.get('category'))
        if isinstance(category, str) and KEY_PATTERN.fullmatch(category):
            category = key(category)
        elif len(by_key.get(ident, ())) == 1:
            category = next(iter(by_key[ident]))
        else:
            continue
        name = names.get((ident, category))
        if name is None:
            continue
        encoded = name.encode('utf-8')
        item['label'] = name if len(encoded) <= 240 else encoded[:237].decode('utf-8', 'ignore') + '...'
        item['label_status'] = 'live game item name; variant color remains unverified'
        item['label_source_sha256'] = receipt['sha256']
        # Qualifiers can be colours, but the ItemDB link alone does not prove
        # that a colour describes every inherited state of this leaf.
        matched += 1
    return receipt, matched


def walk(value):
    if isinstance(value, dict):
        yield value
        for child in value.values():
            yield from walk(child)
    elif isinstance(value, list):
        for child in value:
            yield from walk(child)


def category_info(category, protected_categories=()):
    if category is None:
        return {'id': 'unknown', 'label': 'Unmapped category', 'kind': 'unknown'}
    number = key(category)
    name = CATEGORY_NAMES.get(number)
    protected = number in protected_categories or name in IDENTITY_NAMES
    return {'id': hx(number), 'label': CATEGORY_LABELS.get(name, name.capitalize()) if name else hx(number),
            'kind': 'identity' if protected else ('clothing' if name in CLOTHING_NAMES else 'unknown')}


def metadata(inputs):
    """Index frozen actual graph rows; owner slots are never converted to gender."""
    if not isinstance(inputs, list) or len(inputs) > 8:
        raise ValueError('catalog_inputs must contain at most eight private reports')
    reports, provenance, leaves, states, outfits = [], [], {}, collections.defaultdict(set), []
    runtime = {}
    for path in inputs:
        report, receipt = read_report(path)
        reports.append(report); provenance.append(receipt)
        if isinstance(report, dict) and report.get('status') == 'runtime_wardrobe_catalogue':
            if (report.get('schema') != 1 or report.get('read_only') is not True or
                    report.get('title_sha256') != 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993' or
                    report.get('registry_owner') != 0 or type(report.get('pid')) is not int or
                    not str(report.get('identity', {}).get('created')).isdecimal()):
                raise ValueError('Registered catalog lacks its qualified process/layout provenance')
            for row in report.get('rows', []):
                ident = key(row['key'])
                values = {key(value) for value in row['pedtype_values']}
                body = ('female' if values == {0x6d155a1b} else
                        'male' if values == {0x1c2b2213} else
                        'any' if values == {0x6d155a1b, 0x1c2b2213} else 'unknown')
                value = {'body': body, 'pedtype_values': [hx(v) for v in sorted(values)],
                         'runtime_mapping_pid': report['pid'],
                         'runtime_mapping_creation': str(report['identity']['created']),
                         'ancestry_complete': row.get('ancestry_complete') is True}
                if ident in runtime and runtime[ident] != value:
                    raise ValueError('Conflicting registered leaf metadata')
                runtime[ident] = value
                states[ident].update(key(s) for s in row['state_keys'])
                leaves.setdefault(ident, set()).add(key(row['category']))
            # This schema already indexed all its exact rows; walking nested
            # state-source dictionaries again adds no catalog information.
            continue
        for row in walk(report):
            for member in row.get('included_kits', []):
                if 'key' in member and 'state' in member:
                    states[key(member['key'])].add(key(member['state']))
            if 'key' in row and (row.get('category') is not None or row.get('definition_category') is not None):
                if 'definition_key' in row and key(row['definition_key']) != key(row['key']):
                    raise ValueError('Active kit definition key did not match its selection')
                ident, category = key(row['key']), key(row.get('category', row.get('definition_category')))
                leaves.setdefault(ident, set()).add(category)
            if isinstance(row.get('rows'), list) and 'who' in row and 'slots' in row:
                for entry in row['rows']:
                    if 'key0' in entry:
                        outfits.append({'id': f"outfit:{hx(row['key'])}:{hx(entry['key0'])}",
                            'category': 'full_outfit', 'label': f"{row['who']} outfit {entry.get('index', '?')} {hx(entry['key0'])}",
                            'body': 'female' if row['who'] in ('Lucia', 'Mandy') else 'unknown',
                            'compatible': False, 'ownership_known': False, 'owned': False, 'scene': False,
                            'availability': 'model_outfit_table', 'compatibility_status': 'unverified',
                            'identity_protected': True})
    protected = {category for ident in MANDY_IDENTITY for category in leaves.get(ident, ())}
    return {'leaves': leaves, 'states': states, 'protected': protected, 'outfits': outfits,
            'provenance': provenance, 'reports': reports, 'runtime': runtime}


def kit_item(ident, state, meta, scene=False):
    categories = meta['leaves'].get(ident, set())
    category = next(iter(categories)) if len(categories) == 1 else None
    info = category_info(category, meta['protected'])
    if ident in MANDY_IDENTITY:
        info = dict(info, kind='identity')
    item = {'id': f"kit:{hx(ident)}:{hx(state) if state is not None else 'unknown'}",
            'category': info['id'], 'category_kind': info['kind'], 'category_label': info['label'],
            'label': f"Kit {hx(ident)}" + (f" / {hx(state)}" if state is not None else ' / state unresolved'),
            'body': 'unknown', 'compatible': False, 'ownership_known': False, 'owned': False,
            'scene': scene, 'identity_protected': info['kind'] != 'clothing',
            'kit': hx(ident), 'key': hx(ident), 'state': hx(state) if state is not None else None,
            'availability': 'captured_selection' if scene else 'frozen_runtime_catalogue',
            'compatibility_status': 'body compatibility not established by catalogue owner index'}
    if ident in meta.get('runtime', {}):
        item.update(meta['runtime'][ident])
        item['compatibility_status'] = 'inherited native pedtype metadata; cross-model fit and application unverified'
    return item


def scene_items(path, meta, request):
    report, receipt = read_report(path)
    if report.get('read_only') is not True or report.get('status') not in ('snapshot', 'scene_snapshot'):
        raise ValueError('Scene input must be an actual read-only selected-kit snapshot')
    if request.get('expected_pid') is not None and report.get('pid') != request['expected_pid']:
        raise ValueError('Scene snapshot belongs to another process')
    if request.get('expected_creation') is not None:
        actual = report.get('identity', {}).get('created')
        if str(actual) != str(request['expected_creation']):
            raise ValueError('Scene snapshot process creation identity differs')
    selected = report.get('selected_kits')
    if not isinstance(selected, list) or not selected or len(selected) > 2048 or report.get('count') != len(selected):
        raise ValueError('Scene snapshot is empty, incomplete or outside the bounded kit count')
    rows, seen = [], set()
    for entry in selected:
        ident = key(entry['key']); state = key(entry['selected_state'])
        if ident in seen:
            raise ValueError('Duplicate selected kit makes scene snapshot ambiguous')
        seen.add(ident); rows.append(kit_item(ident, state, meta, True))
    return rows, report, receipt


def recovered_item_names():
    """Read optional pinned GPL names as data; never copy that table into source."""
    root = Path(os.environ.get('PROJECT_MANDY_SAVE_ENGINE', str(ENGINE))).resolve()
    if root == REPO or REPO in root.parents:
        raise ValueError('External recovered names must remain outside the repository')
    head = subprocess.check_output(['git', '-C', str(root), 'rev-parse', 'HEAD'], text=True).strip()
    if head != PIN:
        raise ValueError('Recovered-name dependency revision differs from its pin')
    clean = subprocess.run(['git', '-C', str(root), 'diff', '--quiet', PIN, '--', 'story-workbench/engine/itemnames.py'],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if clean.returncode:
        raise ValueError('Pinned recovered-name data was modified')
    path = root / 'story-workbench/engine/itemnames.py'
    raw = codec.stable_read(path)
    if len(raw) > 4 << 20:
        raise ValueError('Recovered names exceed the bounded data size')
    values = []
    for node in ast.parse(raw).body:
        if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'ITEM_NAMES' for t in node.targets):
            values = ast.literal_eval(node.value)
            break
    names = collections.defaultdict(set)
    for name in values:
        if isinstance(name, str) and name.isascii() and len(name) < 256:
            names[codec.signed_joaat(name.lower().encode())].add(name)
    return {ident: next(iter(values)) for ident, values in names.items() if len(values) == 1}, {
        'source': 'https://github.com/Twiggy4K/gta-vi-save-tools', 'commit': PIN,
        'file': 'story-workbench/engine/itemnames.py', 'sha256': hashlib.sha256(raw).hexdigest(),
        'license': 'GPL-3.0 with external NOTICE; recovered names are confirmed or likely, not all authoritative',
    }


def inventory_item(owner, guid, row, names):
    ident = key(row['item']); name = names.get(ident)
    body = 'unknown'; category = 'inventory:unmapped'; label = f'Inventory item {hx(ident)}'
    kind = 'unknown'
    if name:
        label = name
        # These are asset-name hints, never proof that a garment fits a target.
        if '_fr1_' in name: body = 'female'
        elif '_mr1_' in name: body = 'male'
        if name.startswith('garment_'):
            fields = name.split('_')
            family = fields[2] if len(fields) > 2 else 'unmapped'
            category = 'inventory:' + family
            kind = 'clothing'
        elif name.startswith('character_player_outfit_'):
            category = 'inventory:saved_outfits'; kind = 'unknown'
    return {'id': f'inventory:0x{owner}:{guid}', 'category': category,
            'category_kind': kind, 'category_label': category.split(':', 1)[-1].replace('_', ' ').capitalize(),
            'label': label, 'body': body, 'compatible': False, 'ownership_known': True, 'owned': True,
            'scene': False, 'identity_protected': kind != 'clothing', 'item_hash': hx(ident),
            'inventory_id': '0x' + owner, 'guid': str(guid), 'quantity': row['quantity'],
            'parent_guid': str(row['parent_guid']), 'equipped': bool(row['equipped']),
            'ownership_evidence': 'positive quantity in the selected character inventory of the supplied checkpoint',
            'label_status': 'external confirmed/likely recovered name' if name else 'unmapped',
            'compatibility_status': 'unverified; asset-name body hint is not target compatibility'}


def owned_items(path, owner, names):
    if owner not in ('lucia', 'jason'):
        raise ValueError('Owned inventory owner must be lucia or jason')
    save = codec.read_save(path)
    graph = _inventory_graph(save.document, list_key='$0x9098d12e')
    ident = {'lucia': 'c0000002', 'jason': 'c0000003'}[owner]
    if ident not in graph:
        raise ValueError('Selected character wardrobe inventory is absent; ownership cannot be inferred')
    rows = []
    for guid, row in graph[ident].items():
        if type(row['quantity']) is not int:
            raise ValueError('Ambiguous inventory quantity')
        if row['quantity'] > 0:
            rows.append(inventory_item(ident, guid, row, names))
    return rows, {'path': str(save.path), 'sha256': hashlib.sha256(save.raw).hexdigest(),
                  'owner': owner, 'inventory_id': '0x' + ident, 'inventory_list': '$0x9098d12e',
                  'all_inventory_rows': len(graph[ident])}


def annotate_owned_runtime(items, receipt, meta):
    """Join explicit frozen ownership/leaf/selection proof, never hashes alone."""
    links = {}
    for report in meta['reports']:
        if not isinstance(report, dict) or report.get('status') != 'ownership_mapping' or report.get('read_only') is not True:
            continue
        if (report.get('source_save_sha256') != receipt['sha256'] or
                report.get('inventory_id') != receipt['inventory_id']):
            continue
        pid, created = report.get('pid'), report.get('identity', {}).get('created')
        if type(pid) is not int or pid <= 0 or not str(created).isdecimal():
            raise ValueError('Ownership mapping lacks its measured process identity')
        rows = report.get('runtime_ownership_links')
        if not isinstance(rows, list) or len(rows) > 2048:
            raise ValueError('Ownership mapping exceeds its bounded row count')
        for row in rows:
            ident = key(row['item_hash'])
            if (key(row['key']) != ident or row.get('runtime_kind') != 'leaf-kit' or
                    row.get('selected_state_verified') is not True or
                    codec.signed_joaat(row['name'].encode()) != ident):
                raise ValueError('Ownership mapping does not prove the exact named selected runtime leaf')
            info = category_info(row['category'], meta['protected'])
            if info['kind'] != 'clothing' or ident in MANDY_IDENTITY:
                raise ValueError('Ownership mapping must identify positively named clothing only')
            token = (str(row['guid']), ident)
            value = {'runtime_key': hx(ident), 'runtime_state': hx(row['state']),
                     'runtime_category': info['id'], 'runtime_mapping_pid': pid,
                     'runtime_mapping_creation': str(created),
                     'runtime_mapping_status': 'frozen owned GUID, named runtime leaf and selected state; target compatibility unverified'}
            if token in links and links[token] != value:
                raise ValueError('Conflicting owned runtime mappings')
            links[token] = value
    for report in meta['reports']:
        if not isinstance(report, dict) or report.get('status') != 'ownership_item_mapping':
            continue
        if report.get('source_save_sha256') != receipt['sha256'] or report.get('inventory_id') != receipt['inventory_id']:
            continue
        if (report.get('schema') != 1 or report.get('read_only') is not True or
                report.get('title_sha256') != 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993' or
                type(report.get('pid')) is not int or report['pid'] <= 0 or
                not str(report.get('identity', {}).get('created')).isdecimal()):
            raise ValueError('Native item mapping lacks qualified process/layout provenance')
        rows = report.get('runtime_item_links')
        if not isinstance(rows, list) or len(rows) > 2048:
            raise ValueError('Native item mapping exceeds its bounded row count')
        for row in rows:
            if (row.get('native_owner') != 0 or row.get('runtime_kind') != 'leaf-kit' or
                    row.get('state_registered') is not True):
                continue
            info = category_info(row['runtime_category'], meta['protected'])
            if info['kind'] != 'clothing' or key(row['runtime_key']) in MANDY_IDENTITY:
                continue
            token = (str(row['guid']), key(row['item_hash']))
            value = {'runtime_key': hx(row['runtime_key']), 'runtime_state': hx(row['runtime_state']),
                     'runtime_category': info['id'], 'runtime_mapping_pid': report['pid'],
                     'runtime_mapping_creation': str(report['identity']['created']),
                     'runtime_mapping_status': 'native item definition key/state plus registered leaf; selected state and target fit unverified'}
            # A captured selection in the same process is more specific than
            # an available default. A new qualified session replaces stale PID
            # evidence so the plugin can bind the mapping to its current host.
            existing = links.get(token)
            if (existing is None or int(value['runtime_mapping_creation']) >
                    int(existing['runtime_mapping_creation'])):
                links[token] = value
    for item in items:
        link = links.get((item['guid'], key(item['item_hash'])))
        if link:
            item.update(link)


def categories(items):
    result = {}
    for row in items:
        ident = row['category']
        kind = row.get('category_kind', 'identity' if row.get('identity_protected') else 'unknown')
        candidate = {'id': ident, 'label': row.get('category_label', ident.replace('_', ' ').capitalize()), 'kind': kind}
        if ident in result and result[ident]['kind'] != kind:
            candidate['kind'] = 'unknown'
        result[ident] = candidate
    return sorted(result.values(), key=lambda row: (row['kind'] != 'clothing', row['label'], row['id']))


def expand_owned_candidates(items, receipt, meta):
    """Experimental same-key catalog variants, separate from verified mappings."""
    links = {}
    for report in meta['reports']:
        if not isinstance(report, dict) or report.get('status') != 'ownership_catalog_candidates': continue
        if report.get('source_save_sha256') != receipt['sha256'] or report.get('inventory_id') != receipt['inventory_id']: continue
        if (report.get('schema') != 1 or report.get('read_only') is not True or
                report.get('projection') != 'experimental_same_key_catalog' or
                report.get('title_sha256') != 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993' or
                type(report.get('pid')) is not int or report['pid'] <= 0 or
                not str(report.get('identity', {}).get('created')).isdecimal()):
            raise ValueError('Catalog candidate report lacks qualified process provenance')
        rows = report.get('runtime_catalog_candidates')
        if not isinstance(rows, list) or len(rows) > 2048: raise ValueError('Candidate inventory exceeds bounds')
        for row in rows:
            if row.get('candidate_available') is not True: continue
            ident = key(row['item_hash']); category = category_info(row['candidate_category'], meta['protected'])
            states = row.get('candidate_states')
            if (key(row['candidate_key']) != ident or row.get('runtime_kind') != 'leaf-kit' or
                    category['kind'] != 'clothing' or ident in MANDY_IDENTITY or
                    not isinstance(states, list) or not 1 <= len(states) <= 128):
                raise ValueError('Candidate is not bounded positively classified same-key clothing')
            parsed = [key(state) for state in states]
            if 0 in parsed or len(parsed) != len(set(parsed)): raise ValueError('Candidate states are zero or ambiguous')
            token = (str(row['guid']), ident)
            value = (row, report, category, parsed)
            if token not in links or int(report['identity']['created']) > int(links[token][1]['identity']['created']): links[token] = value
    result = []
    for item in items:
        proof = links.get((item['guid'], key(item['item_hash'])))
        if not proof: result.append(item); continue
        row, report, category, states = proof
        for state in sorted(states):
            variant = dict(item, id=item['id'] + ':catalog:' + hx(state),
                label=item['label'] + ' / catalog ' + hx(state),
                runtime_candidate_available=True, runtime_candidate_key=hx(row['candidate_key']),
                runtime_candidate_state=hx(state), runtime_candidate_category=category['id'],
                runtime_candidate_pid=report['pid'], runtime_candidate_creation=str(report['identity']['created']),
                runtime_candidate_basis='experimental_same_key_catalog', variant_ownership_known=False,
                category=category['id'], category_kind='clothing', category_label=category['label'],
                identity_protected=False, compatible=False)
            if row.get('candidate_body') in {'female', 'male', 'any', 'unknown'}: variant['body'] = row['candidate_body']
            result.append(variant)
    return result


def caps(browse=False):
    return {'browse': browse, 'preview': False, 'apply': False, 'restore_scene': False,
            'remove': False, 'preserve_identity': False}


def snapshot_output(request, rows, report, receipt):
    folder = Path(request.get('output_dir', PRIVATE / 'snapshots' / uuid.uuid4().hex)).resolve()
    for forbidden in (REPO, Path('E:/XValkyrie').resolve(), Path('D:/GTA6').resolve()):
        if folder == forbidden or forbidden in folder.parents:
            raise ValueError('Scene snapshots must stay outside source and game directories')
    folder.mkdir(parents=True, exist_ok=False)
    value = {'schema': 1, 'status': 'scene_snapshot', 'read_only': True,
             'pid': report.get('pid'), 'identity': report.get('identity'), 'count': len(rows),
             'scene_origin': request.get('scene_origin', 'supplied snapshot; scene origin unverified'),
             'source_receipt': receipt, 'selected_kits': report['selected_kits'],
             'protected_mandy_identity': [hx(ident) for ident in MANDY_IDENTITY],
             'restore_supported': False, 'mutation_performed': False}
    output = folder / 'scene.json'
    raw = (json.dumps(value, indent=2) + '\n').encode()
    with output.open('xb') as stream: stream.write(raw)
    return {'path': str(output), 'sha256': hashlib.sha256(raw).hexdigest(),
            'origin': value['scene_origin'], 'restore_supported': False}


def query(request):
    op = request.get('op', 'catalog')
    if op not in ('catalog', 'scene_snapshot', 'capabilities'):
        raise ValueError('Wardrobe service is read-only; preview/apply/remove/restore are not available')
    source = request.get('source', 'scene'); body = request.get('body', 'current')
    if source not in SOURCES or body not in BODIES:
        raise ValueError('Unsupported wardrobe source or body filter')
    if op == 'capabilities':
        result = query(dict(request, op='catalog', limit=1))
        result['summary'].append('Live preview/apply/remove/restore require a separately qualified merging backend.')
        return result
    meta = metadata(request.get('catalog_inputs', [])); notes = []; provenance = list(meta['provenance'])
    verified_empty = False; snapshot = None; catalog_categories = None
    if op == 'scene_snapshot' or source == 'scene':
        if not request.get('scene_input'):
            raise ValueError('No qualified scene snapshot supplied; current Mandy selections are not a scene-clothing baseline')
        items, report, receipt = scene_items(request['scene_input'], meta, request)
        provenance.append(receipt)
        notes.append('Selected kit values come from the supplied scene snapshot, not a current live capture.')
        notes.append('Mandy identity leaves and unknown categories stay protected; restoring the scene is unavailable.')
        if op == 'scene_snapshot': snapshot = snapshot_output(request, items, report, receipt)
    elif source == 'owned':
        if not request.get('save_input'):
            raise ValueError('No frozen save checkpoint supplied for verified inventory ownership')
        try:
            names, name_receipt = recovered_item_names(); provenance.append(name_receipt)
        except Exception as error:
            names = {}; notes.append('Recovered names unavailable: ' + str(error))
        items, receipt = owned_items(request['save_input'], request.get('owner', 'lucia'), names)
        annotate_owned_runtime(items, receipt, meta)
        items = expand_owned_candidates(items, receipt, meta)
        provenance.append(receipt); verified_empty = not items and receipt['all_inventory_rows'] == 0
        notes.append('Owned means positive quantity in this checkpoint wardrobe sublist; labels and wearable compatibility are separate evidence.')
        notes.append('Unknown inventory rows are browse-only; inventory hashes are not assumed to be runtime kit hashes.')
        if any(row.get('runtime_candidate_available') for row in items):
            notes.append('Saved item / catalog variants are EXPERIMENTAL same-key candidates; variant ownership, selected state and fit remain unverified. Actual host validation and experimental consent are required.')
    else:
        items = list(meta['outfits']); catalog_categories = categories(items); seen_categories = {r['id'] for r in catalog_categories}
        omitted_unknown = 0
        for ident in sorted(meta['leaves']):
            values = meta['leaves'][ident]
            info = category_info(next(iter(values)) if len(values) == 1 else None, meta['protected'])
            if info['id'] not in seen_categories:
                seen_categories.add(info['id']); catalog_categories.append(info)
            runtime_body = meta['runtime'].get(ident, {}).get('body', 'unknown')
            available_states = sorted(meta['states'].get(ident, ())) or [None]
            if body != 'current' and runtime_body not in (body, 'any'):
                if runtime_body == 'unknown': omitted_unknown += len(available_states)
                continue
            if request.get('category') and request['category'] != info['id']:
                continue
            for state in available_states:
                items.append(kit_item(ident, state, meta))
        if omitted_unknown:
            notes.append(f'{omitted_unknown} records with unknown body classification were excluded; Current includes these browse-only records.')
        if meta['runtime']:
            try:
                names, name_receipt = recovered_item_names(); provenance.append(name_receipt)
                for row in items:
                    if row.get('key') and key(row['key']) in names:
                        row['label'] = names[key(row['key'])] + ' / ' + (row['state'] or 'state unresolved')
                        row['label_status'] = 'external confirmed/likely recovered name; exact key match'
            except Exception as error:
                notes.append('Recovered labels unavailable: ' + str(error))
            notes.append('Registered leaf states and inherited native pedtype are available; unloaded content and cross-model fit remain unverified.')
        notes.append('This is a partial frozen catalog; it does not enumerate the entire game or prove item ownership.')
    if request.get('label_input'):
        name_receipt, named = apply_display_names(items, meta, request['label_input'])
        provenance.append(name_receipt)
        notes.append(f'{named} records have verified game item names; variant colors remain unverified.')
    notes.append('Body/name hints do not establish target compatibility; unverified compatibility remains false.')
    notes.append('No gameplay call or mutation was performed.')
    all_categories = categories(items) if catalog_categories is None else sorted(catalog_categories, key=lambda row: (row['kind'] != 'clothing', row['label'], row['id']))
    if len(all_categories) > 256:
        notes.append('Category list is bounded to the first 256 entries; source remains partial.')
        all_categories = all_categories[:256]
    if body != 'current':
        unknown = sum(row['body'] == 'unknown' for row in items)
        items = [row for row in items if row['body'] in (body, 'any')]
        if unknown:
            notes.append(f'{unknown} records with unknown body classification were excluded; Current includes these browse-only records.')
    if request.get('category'):
        items = [row for row in items if row['category'] == request['category']]
    items.sort(key=lambda row: (row.get('category_kind', 'unknown') != 'clothing', row['category'], row['label'], row['id']))
    total = len(items); offset = request.get('offset', 0); limit = request.get('limit', 50)
    if type(offset) is not int or type(limit) is not int or offset < 0 or not 1 <= limit <= 50:
        raise ValueError('Pagination requires offset >= 0 and limit 1..50')
    page = items[offset:offset + limit]
    status = 'verified_empty' if verified_empty else ('partial' if items or provenance else 'unavailable')
    notes.insert(0, f'{total} matching records; {len(page)} shown. Availability, ownership and compatibility are reported independently.')
    result = {'status': status, 'summary': notes, 'source': source, 'body': body,
              'categories': all_categories, 'items': page, 'total': total, 'offset': offset, 'limit': limit,
              'pagination': {'offset': offset, 'limit': limit, 'total_items': total, 'has_more': offset + len(page) < total},
              'caps': caps(bool(items)), 'provenance': provenance, 'catalog_complete': False}
    scope = {'schema': 2, 'source': source, 'body': body, 'owner': request.get('owner', 'lucia'),
             'inputs': [row.get('sha256') for row in provenance]}
    result['catalog_id'] = hashlib.sha256(json.dumps(scope, sort_keys=True).encode()).hexdigest()
    if snapshot: result['snapshot'] = snapshot
    if snapshot: result['scene_snapshot_id'] = snapshot['sha256']
    # Keep normal replies below the game-thread transport budget. If a richer
    # record set needs fewer rows, return the effective step in pagination so
    # Next cannot silently skip records.
    while len(json.dumps(result, ensure_ascii=True).encode()) > 60 * 1024 and len(result['items']) > 1:
        result['items'].pop()
        result['limit'] = len(result['items'])
        result['pagination']['limit'] = len(result['items'])
        result['pagination']['has_more'] = offset + len(result['items']) < total
        notes[0] = f"{total} matching records; {len(result['items'])} shown. Availability, ownership and compatibility are reported independently."
    return result


def dispatch(request):
    ident = request.get('id')
    try:
        result = query(request)
        okay = request.get('op') == 'capabilities' or bool(result['items']) or result['status'] == 'verified_empty'
        return {'id': ident, 'ok': okay, 'result': result,
                'error': None if okay else {'type': 'CatalogUnavailable', 'message': 'No matching catalog entries are available'}}
    except Exception as error:
        return {'id': ident, 'ok': False, 'result': {'status': 'unavailable', 'summary': [str(error)],
                'categories': [], 'items': [], 'caps': caps()},
                'error': {'type': type(error).__name__, 'message': str(error)}}
