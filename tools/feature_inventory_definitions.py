"""Read-only census of the measured native ItemId -> appearance registry.

Output is private evidence. An ItemId is not a saved wardrobe ItemHash, GUID,
ownership assertion, grant permission, or proof that armor protects the player.
"""
import argparse
import hashlib
import json
from pathlib import Path

import appearance_live_probe as live
from qualify_trainer import verify_owned_identity
from pm_runtime import private_output


def collect(reader, title, armor_pairs=()):
    expected = 'b3b1a4ab690c8f4065eca6e2448fe722e4c952dc733f7c718654e8551000f299'
    if hashlib.sha256(reader.read(title + 0x14739b0, 210)).hexdigest() != expected:
        raise live.Refusal('Item definition lookup profile differs')
    return collect_table(reader, title + 0xab567b8, armor_pairs)


def collect_table(reader, address, armor_pairs=()):
    header = reader.read(address, 16)
    count, data = live.u32(header), live.u64(header, 8)
    if not count or count > 65536 or count & (count - 1) or not data:
        raise live.Refusal('Item definition registry is unavailable or unbounded')
    if count * 528 > 32 << 20:
        raise live.Refusal('Item definition byte budget exceeded')
    raw = reader.read(data, count * 528)
    armor_pairs = set(armor_pairs)
    rows, seen = [], set()
    for group in range(count):
        start = group * 528
        for slot in range(16):
            control = raw[start + slot]
            if control >= 128:
                continue
            at = start + 16 + slot * 32
            key = live.u32(raw, at)
            if not key or control != key & 127 or key in seen:
                raise live.Refusal('Ambiguous native ItemId registry entry')
            seen.add(key)
            # A displaced entry must remain reachable by the actual linear probe.
            probe = (key >> 7) & (count - 1)
            for _ in range(count):
                if probe == group:
                    break
                if 128 in raw[probe * 528:probe * 528 + 16]:
                    raise live.Refusal('Native ItemId entry is not lookup-reachable')
                probe = (probe + 1) & (count - 1)
            else:
                raise live.Refusal('Native ItemId probe cycle')
            kit, state = live.u32(raw, at + 16), live.u32(raw, at + 20)
            rows.append(dict(item_id=f'0x{key:08X}', native_owner=raw[at + 12] ^ 1,
                             runtime_key=f'0x{kit:08X}', runtime_state=f'0x{state:08X}',
                             armortorso_pair=(kit, state) in armor_pairs))
    if reader.read(address, 16) != header or reader.read(data, len(raw)) != raw:
        raise live.Refusal('Native ItemId registry changed during capture')
    rows.sort(key=lambda row: row['item_id'])
    return dict(groups=count, count=len(rows), entries=rows,
                armortorso_matches=sum(row['armortorso_pair'] for row in rows),
                armor_protection_verified=False, ownership_verified=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--qualification', type=Path, required=True)
    parser.add_argument('--catalogue', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    try:args.out=private_output(args.out)
    except ValueError as error:raise live.Refusal(str(error))from None
    state = json.loads(args.state.read_text(encoding='utf-8-sig'))
    qualified = json.loads(args.qualification.read_text(encoding='utf-8-sig'))
    if (not qualified.get('qualified') or qualified.get('pid') != state['pid'] or
        int(qualified.get('creation_filetime', 0)) != int(state['identity']['created']) or
        qualified.get('title_sha256') != live.TITLE_SHA256):
        raise live.Refusal('Fresh process-bound feature qualification required')
    catalogue = json.loads(args.catalogue.read_text(encoding='utf-8-sig'))
    armor_pairs = {(int(row['key'], 16), int(row['state'], 16))
                   for row in catalogue.get('entries', []) if row.get('kind') == 'armor'}
    verify_owned_identity(state)
    process = live.Process(state)
    try:
        reader = live.BudgetReader(process.read, 64 << 20, 16)
        result = collect(reader, int(qualified['title_base']), armor_pairs)
        verify_owned_identity(state)
        result.update(pid=state['pid'], creation_filetime=str(state['identity']['created']),
                      read_only=True, no_native_calls=True)
        args.out.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(json.dumps({key: result[key] for key in ('count', 'groups', 'armortorso_matches')}))
    finally:
        process.close()


if __name__ == '__main__':
    main()
