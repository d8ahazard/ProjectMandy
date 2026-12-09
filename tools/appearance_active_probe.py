"""Read the current player's selected appearance kits without calling the game.

This mirrors the measured selection query, not catalogue registration. Reports
contain private runtime metadata and must remain outside the repository.
"""
import argparse
import json
from pathlib import Path
import re
import struct
import sys

import appearance_live_probe as live
from pm_runtime import private_output


def selected_kits(reader, title, player_global, include_definitions=False):
    ped_bytes = reader.read(player_global, 8)
    ped = live.u64(ped_bytes)
    handle_bytes = reader.read(ped + 0x9c, 4)
    handle = live.u32(handle_bytes)
    if handle & 0x3e0000 != 0x60000:
        raise live.Refusal('Unexpected player ECS class')
    stride = live.u32(reader.read(title + 0xabbeecc, 4))
    indices = live.u64(reader.read(title + 0xabbeed8, 8))
    pool = live.u64(reader.read(title + 0xabbeee8, 8))
    if not 8 <= stride <= 128:
        raise live.Refusal('ECS index stride exceeds bound')
    index_address = indices + ((handle & 0x1ffff) * stride + 7) * 2
    index_bytes = reader.read(index_address, 2)
    index = struct.unpack('<H', index_bytes)[0]
    if index == 65535:
        raise live.Refusal('Player has no appearance component')
    pool_header = reader.read(pool + 0x70, 16)
    storage, component_stride = struct.unpack('<QQ', pool_header)
    if not 0x300 <= component_stride <= 0x10000:
        raise live.Refusal('Appearance component stride exceeds bound')
    component = storage + index * component_stride
    count_bytes = reader.read(component + 0x160, 4)
    count = live.u32(count_bytes)
    if count > 128:
        raise live.Refusal('Selected kit count exceeds bound')
    table = reader.read(component + 0x168, ((count + 2) // 3) * 8) if count else b''
    rows, chunks, objects, definitions = [], {}, {}, {}
    model_bytes = reader.read(ped + 0x20, 8) if include_definitions else None
    model_address = live.u64(model_bytes) if model_bytes else 0
    model_hash = reader.read(model_address + 0x60, 4) if include_definitions else None
    for slot in range(count):
        chunk = live.u64(table, (slot // 3) * 8)
        if chunk not in chunks:
            chunks[chunk] = reader.read(chunk, 120)
        obj = live.u64(chunks[chunk], (slot % 3) * 40 + 8)
        if not obj:
            if include_definitions:
                raise live.Refusal('Selected appearance entry has no object')
            continue
        data = reader.read(obj, 16)
        objects[obj] = data
        row = {'index': slot, 'key': f'0x{live.u32(data):08x}',
               'selected_state': f'0x{live.u32(data, 8):08x}'}
        if include_definitions:
            definition = live.u64(chunks[chunk], (slot % 3) * 40)
            resolved = reader.read(definition, 128)
            definitions[definition] = resolved
            if (live.u32(resolved, 0x50) != live.u32(data)
                    or live.u32(resolved, 0x3c) != live.u32(data, 8)):
                raise live.Refusal('Selected object and resolved definition disagree')
            row['category'] = f'0x{live.u32(resolved, 0x54):08x}'
            if (not live.u32(data) or not live.u32(data, 8)
                    or any(old['key'] == row['key'] for old in rows)):
                raise live.Refusal('Selected definition has an empty or duplicate key/state')
        rows.append(row)
    # Re-read identities, ownership and storage after the walk. This refuses a
    # changing view; it deliberately does not claim to pause the game atomically.
    checks = [(player_global, ped_bytes), (ped + 0x9c, handle_bytes),
              (index_address, index_bytes), (pool + 0x70, pool_header),
              (component + 0x160, count_bytes)]
    if count:
        checks.append((component + 0x168, table))
    checks.extend(chunks.items())
    checks.extend(objects.items())
    checks.extend(definitions.items())
    if include_definitions:
        checks.extend([(ped + 0x20, model_bytes), (model_address + 0x60, model_hash)])
    if any(reader.read(address, len(data)) != data for address, data in checks):
        raise live.Refusal('Player or selected kit storage changed during snapshot')
    if (live.u32(reader.read(title + 0xabbeecc, 4)) != stride
            or live.u64(reader.read(title + 0xabbeed8, 8)) != indices
            or live.u64(reader.read(title + 0xabbeee8, 8)) != pool):
        raise live.Refusal('Appearance component pool changed during snapshot')
    result = {'ped': hex(ped), 'ecs_handle': hex(handle), 'component': hex(component),
              'component_stride': component_stride, 'count': count, 'selected_kits': rows}
    if include_definitions:
        result['model'] = f'0x{live.u32(model_hash):08x}'
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--exe', type=Path, help='Configured game executable; otherwise read from the owned state')
    parser.add_argument('--expect-key', action='append', default=[],
                        help='Bounded key:state pair; report whether selected')
    args = parser.parse_args()
    try:args.out=private_output(args.out)
    except ValueError as error:raise SystemExit(str(error)) from None
    expected = []
    if len(args.expect_key) > 64:
        raise SystemExit('At most 64 expected keys')
    for pair in args.expect_key:
        key, state = (int(value, 0) for value in pair.split(':'))
        if not 0 < key <= 0xffffffff or not 0 <= state <= 0xffffffff:
            raise SystemExit('Expected keys/states must be u32')
        expected.append((key, state))
    process = None
    try:
        state = json.loads(args.state.read_text(encoding='utf-8-sig'))
        process = live.Process(state)
        reader = live.BudgetReader(process.read, 1 << 20, calls=2048)
        configured=args.exe or state.get('game_executable')
        if not configured:
            game=state.get('native_environment',{}).get('VICTORY_GAME_DIR')
            configured=Path(game)/'game_scarlett_master.exe' if game else None
        if not configured:raise live.Refusal('Owned state has no configured game executable')
        size, tails = live.profile(Path(configured))
        title = live.find_title(reader, process, args.state, size, tails)
        log = (args.state.parent / 'shvi/shvi.log').read_text(encoding='utf-8', errors='replace')
        if len(log) > 8 << 20:
            raise live.Refusal('Run log exceeds bound')
        globals_found = {int(value, 16) for value in re.findall(r'player ped global ([0-9A-Fa-f]+)', log)}
        if len(globals_found) != 1:
            raise live.Refusal('Expected unique current-run player global')
        player_global = globals_found.pop()
        if not title <= player_global < title + size - 8:
            raise live.Refusal('Player global outside validated title')
        result = selected_kits(reader, title, player_global)
        process.verify()
        selected = {}
        for row in result['selected_kits']:
            # The measured engine query returns the first matching object.
            selected.setdefault(int(row['key'], 0), int(row['selected_state'], 0))
        result.update(status='snapshot', read_only=True, pid=state['pid'], identity=state['identity'],
                      title_sha256=live.TITLE_SHA256, bytes_read=reader.bytes_read,
                      expected=[{'key': hex(key), 'state': hex(value),
                                 'actual': hex(selected[key]) if key in selected else None,
                                 'matches': selected.get(key) == value} for key, value in expected],
                      limitation='Selected runtime kit state only; not atomic or visual/wardrobe acceptance.')
    except (live.Refusal, OSError, ValueError, KeyError, struct.error) as error:
        result = {'status': 'refused', 'read_only': True, 'reason': str(error)}
    finally:
        if process is not None:
            process.close()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open('x', encoding='utf-8') as file:
        json.dump(result, file, indent=2)
        file.write('\n')
    print(json.dumps({'report': str(args.out), 'status': result['status'],
                      'selected_count': result.get('count'), 'reason': result.get('reason')}))
    return 0 if result['status'] == 'snapshot' else 2


if __name__ == '__main__':
    sys.exit(main())
