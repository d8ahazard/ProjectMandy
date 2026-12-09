"""Read-only clothing ItemDB/native appearance-pair name collection.

Explicit category/key cursor only. No native calls, asset requests or game
writes. Source ItemIds, appearance keys, states and ownership remain distinct.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import time

import appearance_live_probe as live
from feature_catalogue import private, read_json, key, atomic_write
from feature_inventory_definitions import collect as native_definitions
from qualify_trainer import verify_owned_identity
from weapon_names_probe import check_profiles, collect_text
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe import service
from projectmandy_wardrobe.registry import collect as registered_leaves


def label_metadata(reader, title, wanted):
    """Exact ItemDB type→first value mapping, stable across this metadata pass."""
    if not 0 < len(wanted) <= 384: raise live.Refusal('At most384 selected ItemDB keys')
    observed = {}
    def read(at, size):
        value = reader.read(at, size)
        if (at, size) in observed and observed[at, size] != value:
            raise live.Refusal('ItemDB metadata changed')
        observed[at, size] = value
        return value
    root = live.u64(read(title + 0xabb75a0, 8))
    if not root: raise live.Refusal('ItemDB unavailable')
    header = read(root + 0x110, 16)
    pointer, count = live.u64(header), struct.unpack_from('<H', header, 8)[0]
    if not pointer or not count: raise live.Refusal('ItemDB rows unavailable')
    raw = read(pointer, count * 48)
    ids = [live.u32(raw, index * 48) for index in range(count)]
    if any(a >= b for a, b in zip(ids, ids[1:])): raise live.Refusal('ItemDB IDs not strictly sorted')
    result = {}
    for index, ident in enumerate(ids):
        if ident not in wanted: continue
        at = index * 48; pointer = live.u64(raw, at + 0x10)
        size = struct.unpack_from('<H', raw, at + 0x18)[0]
        if size > 256 or (size and not pointer): raise live.Refusal('ItemDB label types exceed bounds')
        groups = read(pointer, size * 24) if size else b''
        fields = {}
        for group in range(size):
            offset = group * 24; kind = live.u32(groups, offset)
            if kind not in (0x1e32a1bb, 0x73186832): continue
            if kind in fields: raise live.Refusal('Duplicate ItemDB label type')
            values = struct.unpack_from('<H', groups, offset + 16)[0]
            address = live.u64(groups, offset + 8)
            if values > 256 or (values and not address): raise live.Refusal('ItemDB label values exceed bounds')
            fields[kind] = live.u32(read(address, 4)) if values else None
        result[ident] = fields
    for (at, size), original in observed.items():
        if reader.read(at, size) != original: raise live.Refusal('ItemDB metadata changed during snapshot')
    return result


def resolved_rows(bindings, labels, capture):
    """Do not collapse conflicting aliases or promote an item label to all states."""
    if capture.get('text_qualified') is not True: raise live.Refusal('Qualified TextStore capture required')
    text = {}
    for node in capture.get('nodes', []):
        if node.get('text_qualified') is not True: raise live.Refusal('Unqualified text node')
        text.setdefault(key(node['key'], 32), set()).add(node['text'])
    chosen = {}; unresolved = []; ambiguous = []
    for binding in bindings:
        ident = key(binding['native_item_id'], 32)
        fields = labels.get(ident, {})
        names = text.get(fields.get(0x1e32a1bb), set())
        qualifiers = text.get(fields.get(0x73186832), set())
        if len(names) > 1 or len(qualifiers) > 1:
            ambiguous.append(dict(binding, reason='Conflicting cached-bank item text')); continue
        if not names:
            unresolved.append(dict(binding, reason='No qualified ItemDB name in cached banks')); continue
        name = next(iter(names)); qualifier = next(iter(qualifiers)) if qualifiers else None
        if any(not value.strip() or value != value.strip() or not value.isprintable() or
               len(value.encode('utf-8')) > 240 for value in (name, qualifier) if value is not None):
            unresolved.append(dict(binding, reason='Text is not bounded display text')); continue
        row = dict(binding, item_name_text=name, runtime_text_verified=True,
                   item_name_label_type='0x1e32a1bb', visual_color_verified=False,
                   state_specific_label_verified=False)
        if qualifier:
            row.update(qualifier_text=qualifier, qualifier_label_type='0x73186832', item_qualifier_verified=True)
        token = row['key'], row['category'], row.get('state')
        chosen.setdefault(token, []).append(row)
    rows = []
    for token, aliases in sorted(chosen.items(), key=lambda pair: str(pair[0])):
        if len({(row['item_name_text'], row.get('qualifier_text')) for row in aliases}) != 1:
            ambiguous.extend(dict(row, reason='Distinct ItemIds disagree for the exact appearance pair') for row in aliases)
        else:
            row = aliases[0]
            row['name_item_ids'] = sorted({alias['native_item_id'] for alias in aliases})
            rows.append(row)
    return rows, unresolved, ambiguous


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('state', 'context', 'anchors', 'out'): parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--category', required=True, type=lambda value: int(value, 0))
    parser.add_argument('--after', default=0, type=lambda value: int(value, 0))
    parser.add_argument('--limit', default=64, type=int)
    parser.add_argument('--locale', required=True)
    args = parser.parse_args()
    if not 1 <= args.limit <= 128: parser.error('Limit1..128 explicit clothing keys')
    if service.category_info(args.category)['kind'] != 'clothing': parser.error('A positively classified clothing category is required')
    out = private(args.out)
    if out.exists(): raise live.Refusal('A new private output is required')
    state = read_json(args.state); context = read_json(private(args.context))
    home = Path(state['native_environment']['SHVI_HOME']); qualified = read_json(home / 'feature_qualification.json')
    if (qualified.get('qualified') is not True or qualified.get('pid') != state['pid'] or
            str(qualified.get('creation_filetime')) != str(state['identity']['created']) or
            qualified.get('title_sha256') != live.TITLE_SHA256): raise live.Refusal('Fresh session qualification required')
    if hashlib.sha256(Path(state['binary']).read_bytes()).hexdigest() != state.get('binary_sha256'):
        raise live.Refusal('Application no longer matches this session')
    if not args.locale or len(args.locale) > 32 or not args.locale.replace('-', '').replace('_', '').isalnum():
        raise live.Refusal('Explicit game locale required')
    meta = service.metadata(context.get('catalog_inputs', []))
    candidates = sorted(ident for ident, categories in meta['leaves'].items()
                        if categories == {service.key(args.category)} and ident > args.after)
    wanted = set(candidates[:args.limit])
    if not wanted: raise live.Refusal('No explicit category keys after this cursor')
    anchors = {key(k, 32): value for k, value in read_json(private(args.anchors)).items()}
    verify_owned_identity(state); process = live.Process(state); begun = time.monotonic()
    try:
        def read(at, count):
            if time.monotonic() - begun > 30: raise live.Refusal('Read-only collection30-second deadline exhausted')
            return process.read(at, count)
        reader = live.BudgetReader(read, 64 << 20, 32768); title = int(qualified['title_base'], 0)
        check_profiles(reader, title)
        consumer = reader.read(title + 0x3e97600, 794)
        if hashlib.sha256(consumer).hexdigest() != '4545dadfdde3a2b62a6c4cd772888fb0d8af4eec3bf4b0684d4a5310e1a5a843':
            raise live.Refusal('Native item/appearance consumer profile differs')
        root = reader.read(title + live.LEAF_ROOT, 8)
        bucket = live.Bucket(reader, live.u64(root), 88)
        leaves = {key(row['key'], 32): row for row in registered_leaves(reader, bucket, keys=wanted)}
        if set(leaves) != wanted or any(key(row['category'], 32) != args.category for row in leaves.values()):
            raise live.Refusal('Fresh clothing key/category differs from supplied catalog')
        definitions = native_definitions(reader, title)
        bindings = [dict(key=f'0x{ident:08X}', category=f'0x{args.category:08X}',
                         native_item_id=f'0x{ident:08X}', label_scope='exact_item_key') for ident in sorted(wanted)]
        for row in definitions['entries']:
            ident = key(row['runtime_key'], 32)
            if ident not in wanted or row['native_owner'] != 0: continue
            if row['runtime_state'].lower() not in {value.lower() for value in leaves[ident]['state_keys']}: continue
            bindings.append(dict(key=f'0x{ident:08X}', category=f'0x{args.category:08X}',
                                 state=row['runtime_state'].lower(), native_item_id=row['item_id'],
                                 label_scope='exact_native_appearance_pair', native_binding_verified=True, native_owner=0))
        requested = {key(row['native_item_id'], 32) for row in bindings}
        labels = label_metadata(reader, title, requested)
        text_keys = anchors.keys() | {value for fields in labels.values() for value in fields.values() if value}
        capture = collect_text(reader, title, sorted(text_keys), anchors)
        if label_metadata(reader, title, requested) != labels or native_definitions(reader, title) != definitions:
            raise live.Refusal('Item binding/labels changed across text capture')
        if reader.read(title + live.LEAF_ROOT, 8) != root:
            raise live.Refusal('Appearance root changed across capture')
        if registered_leaves(reader, bucket, keys=wanted) != list(leaves.values()):
            raise live.Refusal('Registered states changed across text capture')
        check_profiles(reader, title)
        if reader.read(title + 0x3e97600, 794) != consumer: raise live.Refusal('Native appearance consumer changed')
        process.verify(); verify_owned_identity(state)
        rows, unresolved, ambiguous = resolved_rows(bindings, labels, capture)
        report = dict(schema=1, status='runtime_item_display_names', read_only=True, no_native_calls=True,
                      title_sha256=live.TITLE_SHA256, pid=state['pid'], creation_filetime=str(state['identity']['created']),
                      locale=args.locale, rows=rows, unresolved=unresolved, ambiguous=ambiguous,
                      selected_category=f'0x{args.category:08X}', selected_keys=len(wanted),
                      next_after=f'0x{max(wanted):08X}', remaining_keys=max(0, len(candidates)-len(wanted)),
                      read_bytes=reader.bytes_read, read_calls=reader.read_calls,
                      bank_tokens=capture['bank_tokens'], context_sha256=hashlib.sha256(args.context.read_bytes()).hexdigest(),
                      limitation='Exact selected category only. ItemId aliases apply only to their verified native appearance key/state. No ownership, visual color or fit assertion; missing text remains unresolved.')
        out.parent.mkdir(parents=True, exist_ok=True)
        atomic_write(out, json.dumps(report, ensure_ascii=False, indent=2) + '\n')
        print(json.dumps({'report': str(out), 'selected_keys': len(wanted), 'named_rows': len(rows),
                          'unresolved': len(unresolved), 'ambiguous': len(ambiguous), 'remaining_keys': report['remaining_keys']}))
    finally: process.close()


if __name__ == '__main__': main()
