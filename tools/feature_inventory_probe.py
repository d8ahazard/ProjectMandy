"""Read-only mirror of current-ped inventory and the native GUID item map.

The exported public GUID is derived from the real 128-bit runtime record using
the measured native conversion. Saved 64-bit identifiers are never accepted.
Metadata field names remain literal offsets until their meaning is proven.
"""
import argparse
import hashlib
import json
import re
import struct
from pathlib import Path

import appearance_live_probe as live
from qualify_trainer import verify_owned_identity


def public_guid(first, second):
    """Exact inverse of 10FF7B0, as implemented by native helper1079700."""
    return [first >> 32, first & 0xffffffff, second >> 32, second & 0xffffffff]


def guid_rows(reader, address):
    header = reader.read(address + 0x60, 16)
    count, data = live.u32(header), live.u64(header, 8)
    if not count or count > 65536 or count & (count - 1) or not data:
        raise live.Refusal('Inventory GUID registry unavailable/unbounded')
    raw = reader.read(data, count * 400)
    rows, seen, checks = [], set(), []
    for group in range(count):
        start = group * 400
        for slot in range(16):
            if raw[start + slot] >= 128:
                continue
            at = start + 16 + slot * 24
            first, second, record = struct.unpack_from('<QQQ', raw, at)
            if not first or not second or not record or (first, second) in seen:
                raise live.Refusal('Ambiguous occupied runtime GUID entry')
            seen.add((first, second))
            value = reader.read(record, 0x48); checks.append((record, value))
            if struct.unpack_from('<QQ', value, 0x20) != (first, second):
                raise live.Refusal('Inventory map/record GUID mismatch')
            metadata = live.u64(value, 0x38)
            definition = reader.read(metadata, 12) if metadata else None
            if definition is not None: checks.append((metadata, definition))
            rows.append(dict(public_guid_dwords=[f'0x{v:08X}' for v in public_guid(first, second)],
                             runtime_guid_qwords=[f'0x{first:016X}', f'0x{second:016X}'],
                             field_40=live.u32(value, 0x40), equipped=bool(value[0x44] & 1),
                             definition_field_8=f'0x{live.u32(definition, 8):08X}' if definition else None))
    checks.extend(((address + 0x60, header), (data, raw)))
    if any(reader.read(at, len(before)) != before for at, before in checks):
        raise live.Refusal('Inventory records changed during capture')
    return rows


def inspect(reader, title, player_global):
    expected = 'dacf2da8ad73f1a938dd044540f9033d642b3c1ee0616883199d111136eecf4d'
    if hashlib.sha256(reader.read(title + 0x50ab0f0, 256)).hexdigest() != expected:
        raise live.Refusal('Ped inventory accessor fingerprint differs')
    checks = []
    def observed(address, size):
        raw = reader.read(address, size); checks.append((address, raw)); return raw
    ped = live.u64(observed(player_global, 8))
    handle = live.u32(observed(ped + 0x9c, 4))
    if handle & 0x3e0000 != 0x60000:
        raise live.Refusal('Current entity is not a ped ECS handle')
    stride = live.u32(observed(title + 0xabbeecc, 4))
    indices = live.u64(observed(title + 0xabbeed8, 8))
    pools = live.u64(observed(title + 0xabbeee8, 8))
    if not 0x27 <= stride <= 256 or not indices or not pools:
        raise live.Refusal('Inventory component storage unavailable/unbounded')
    index = struct.unpack('<H', observed(indices + ((handle & 0x1ffff) * stride + 0x26) * 2, 2))[0]
    if index == 65535: raise live.Refusal('Current ped has no inventory component')
    storage, record_stride = struct.unpack('<QQ', observed(pools + 0x260, 16))
    if not storage or not 0x20 <= record_stride <= 65536:
        raise live.Refusal('Inventory component pool unavailable/unbounded')
    inventory = live.u64(observed(storage + index * record_stride + 0x18, 8))
    if not inventory: raise live.Refusal('Current ped inventory is not initialized')
    object_map = live.u64(observed(inventory + 0x10, 8))
    rows = guid_rows(reader, object_map)
    if any(reader.read(at, len(before)) != before for at, before in checks):
        raise live.Refusal('Current player/inventory changed during capture')
    return dict(ped=hex(ped), inventory=hex(inventory), count=len(rows), items=rows,
                armor_protection_verified=False, no_saved_guid_conversion=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('state', 'qualification', 'out'): parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents:
        raise live.Refusal('Private output required')
    state = json.loads(args.state.read_text(encoding='utf-8-sig'))
    qualified = json.loads(args.qualification.read_text(encoding='utf-8-sig'))
    if (not qualified.get('qualified') or qualified.get('pid') != state['pid'] or
        int(qualified.get('creation_filetime', 0)) != int(state['identity']['created']) or
        qualified.get('title_sha256') != live.TITLE_SHA256):
        raise live.Refusal('Fresh process-bound feature qualification required')
    log = (args.state.parent / 'shvi/shvi.log').read_text(errors='replace')
    if len(log) > 8 << 20: raise live.Refusal('Owned log exceeds bound')
    globals_found = set(int(s, 16) for s in re.findall(r'player ped global ([0-9A-Fa-f]+)', log))
    if len(globals_found) != 1: raise live.Refusal('Unique owned-run player global required')
    verify_owned_identity(state)
    process = live.Process(state)
    try:
        result = inspect(live.BudgetReader(process.read, 64 << 20, 100000), int(qualified['title_base']), globals_found.pop())
        verify_owned_identity(state)
        result.update(pid=state['pid'], creation_filetime=str(state['identity']['created']), read_only=True, no_native_calls=True)
        args.out.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(json.dumps(dict(count=result['count'], report=str(args.out))))
    finally: process.close()


if __name__ == '__main__': main()
