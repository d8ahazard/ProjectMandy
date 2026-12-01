"""Read-only experimental saved-item/catalog candidates; no verified alias claim."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe.registry import collect, item_definitions
from projectmandy_wardrobe.service import owned_items, recovered_item_names, key, category_info
import appearance_live_probe as live


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--qualification', type=Path, required=True)
    parser.add_argument('--save', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--exe', type=Path, default=Path('D:/GTA6/game_scarlett_master.exe'))
    parser.add_argument('--native-item-map-research', action='store_true')
    args = parser.parse_args()
    out = args.out.resolve()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in out.parents or out.exists():
        raise SystemExit('Output must be a new private directory')
    state = json.loads(args.state.read_text(encoding='utf-8-sig'))
    qualified = json.loads(args.qualification.read_text(encoding='utf-8-sig'))
    if (qualified.get('qualified') is not True or qualified.get('pid') != state['pid'] or
            qualified.get('creation_filetime') != str(state['identity']['created']) or
            qualified.get('title_sha256') != live.TITLE_SHA256 or qualified.get('program') != '48391B87'):
        raise SystemExit('Linked-program qualification must match this exact process')
    try:
        names, name_receipt = recovered_item_names()
    except Exception:
        names, name_receipt = {}, None
    inventories = {owner: owned_items(args.save, owner, names) for owner in ('lucia', 'jason')}
    keys = {key(row['item_hash']) for rows, _ in inventories.values() for row in rows}
    size, tails = live.profile(args.exe)
    process = live.Process(state)
    try:
        reader = live.BudgetReader(process.read, 32 << 20, calls=30000)
        base = live.find_title(reader, process, args.state, size, tails)
        # This separate identifier class is retained only for explicit research.
        # A populated live registry had zero matches for the saved item hashes;
        # it must never be presented as a verified inventory projection.
        for rva, length, expected in ((
                (0x14739b0, 210, 'b3b1a4ab690c8f4065eca6e2448fe722e4c952dc733f7c718654e8551000f299'),
                (0x3e97600, 794, '4545dadfdde3a2b62a6c4cd772888fb0d8af4eec3bf4b0684d4a5310e1a5a843')) if args.native_item_map_research else ()):
            if hashlib.sha256(reader.read(base + rva, length)).hexdigest() != expected:
                raise live.Refusal('Native item mapping profile mismatch')
        registry = {}
        mappings = item_definitions(reader, base, keys, registry) if args.native_item_map_research else {}
        requested = ({key(row['runtime_key']) for row in mappings.values()
                     if row and row['native_owner'] == 0 and key(row['runtime_key'])}
                     if args.native_item_map_research else keys)
        root = reader.read(base + live.LEAF_ROOT, 8)
        bucket = live.Bucket(reader, live.u64(root), 88)
        leaves = {key(row['key']): row for row in collect(reader, bucket, keys=requested)}
        if reader.read(base + live.LEAF_ROOT, 8) != root:
            raise live.Refusal('Leaf registry changed during owned-item lookup')
        # Re-query the mapping after leaf/state inspection; individual phases
        # being stable is not enough if item definitions changed between them.
        if args.native_item_map_research and item_definitions(reader, base, keys) != mappings:
            raise live.Refusal('Item mappings changed across the leaf snapshot')
        process.verify()
        reports = []
        for owner, (items, receipt) in inventories.items():
            rows = []
            for item in items:
                if not args.native_item_map_research:
                    leaf = leaves.get(key(item['item_hash']))
                    info = category_info(leaf['category']) if leaf else None
                    states = [state for state in leaf['state_keys'] if key(state)] if leaf else []
                    available = bool(info and info['kind'] == 'clothing' and states)
                    row = {'guid': item['guid'], 'item_hash': item['item_hash'], 'quantity': item['quantity'],
                           'candidate_available': available, 'runtime_kind': 'leaf-kit' if leaf else 'unresolved',
                           'compatible': False, 'variant_ownership_known': False}
                    if available:
                        row.update(candidate_key=item['item_hash'], candidate_category=leaf['category'],
                                   candidate_states=states, candidate_body=leaf['body'])
                    rows.append(row)
                    continue
                mapping = mappings[key(item['item_hash'])]
                row = {'guid': item['guid'], 'item_hash': item['item_hash'], 'quantity': item['quantity'],
                       'native_definition_found': mapping is not None, 'compatible': False}
                if mapping:
                    row.update(mapping)
                    leaf = leaves.get(key(mapping['runtime_key'])) if mapping['native_owner'] == 0 else None
                    row.update(runtime_kind='leaf-kit' if leaf else 'unresolved',
                               state_registered=bool(leaf and mapping['runtime_state'] in leaf['state_keys']))
                    if leaf:
                        row.update(runtime_category=leaf['category'], runtime_body=leaf['body'],
                                   pedtype_values=leaf['pedtype_values'], category_kind=category_info(leaf['category'])['kind'])
                rows.append(row)
            common = dict(schema=1, read_only=True,
                pid=process.pid, identity=state['identity'], title_sha256=live.TITLE_SHA256,
                source_save_sha256=receipt['sha256'], inventory_id=receipt['inventory_id'],
                source_save=receipt, recovered_names=name_receipt)
            if not args.native_item_map_research:
                reports.append((owner, dict(common, status='ownership_catalog_candidates', runtime_catalog_candidates=rows,
                    projection='experimental_same_key_catalog',
                    limitation='Saved item ownership is verified; same-key wearable projection, variant ownership, selected state and target fit are unverified.')))
                continue
            reports.append((owner, dict(common, status='ownership_item_mapping', runtime_item_links=rows,
                native_item_registry=registry,
                mapping_evidence='14739B0 lookup; 3E97600 consumes owner/key/state; actual registered leaf/inherited states',
                limitation='Availability and ownership only; selected state, cross-model fit and visual acceptance remain unverified.')))
        metrics = dict(bytes_read=reader.bytes_read, read_calls=reader.read_calls)
    finally:
        process.close()
    out.mkdir(parents=True)
    paths = []
    counts = {}
    for owner, report in reports:
        path = out / f'ownership-{owner}.private.json'
        path.write_text(json.dumps(report, separators=(',', ':')))
        paths.append(str(path))
        rows = report.get('runtime_catalog_candidates', report.get('runtime_item_links', []))
        counts[owner] = {'owned': len(rows),
            'mapped_registered_states': sum(row.get('state_registered') is True for row in rows),
            'catalog_candidate_items': sum(row.get('candidate_available') is True for row in rows),
            'catalog_candidate_variants': sum(len(row.get('candidate_states', [])) for row in rows)}
    manifest = dict(catalog_inputs=paths, counts=counts, native_item_registry=registry, **metrics)
    (out / 'manifest.private.json').write_text(json.dumps(manifest, indent=2))
    print(json.dumps(manifest))


if __name__ == '__main__':
    main()
