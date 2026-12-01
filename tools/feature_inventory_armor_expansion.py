"""Expand actual ItemDef keys through measured preset/leaf appearance metadata.

Read-only private research, never a grant/equip permission or armor-value proof.
"""
import argparse
import json
from pathlib import Path

import appearance_live_probe as live
from qualify_trainer import verify_owned_identity


class FlatBucket:
    def __init__(self, reader, address, stride):
        self.reader, self.address, self.stride = reader, address, stride
        self.header = reader.read(address, 48)
        self.rows = {}
        count, capacity = live.u32(self.header, 12), live.u32(self.header, 8)
        groups = live.u32(self.header, 0x18)
        if self.header[0x28] != 1 or count > capacity or capacity > 131072 or groups > 8192 or (groups and groups & (groups - 1)):
            raise live.Refusal('Appearance registry unavailable or unbounded')
        self.flat_address, self.group_address = live.u64(self.header, 16), live.u64(self.header, 32)
        self.flat = reader.read(self.flat_address, count * stride) if count else b''
        self.groups = reader.read(self.group_address, groups * 208) if groups else b''
        for group in range(groups):
            at = group * 208
            for slot in range(16):
                if self.groups[at + slot] >= 128: continue
                entry = at + 16 + slot * 12
                key, index = live.u32(self.groups, entry), live.u32(self.groups, entry + 4)
                if index >= count or key in self.rows or self.groups[at + slot] != key & 127:
                    raise live.Refusal('Appearance index identity is ambiguous')
                row = self.flat[index * stride:(index + 1) * stride]
                if live.u32(row) != key: raise live.Refusal('Appearance record/index mismatch')
                self.rows[key] = row

    def stable(self):
        for address, raw in ((self.address, self.header), (self.flat_address, self.flat), (self.group_address, self.groups)):
            if raw and self.reader.read(address, len(raw)) != raw:
                raise live.Refusal('Appearance registry changed during expansion')


def expand(definitions, presets, leaves, children, states):
    """Measured leaf/preset classification, inherited state lookup, preset edges."""
    if len(definitions) > 65536: raise live.Refusal('ItemDef census exceeds bound')
    output, total_visits = [], 0
    for definition in definitions:
        start = int(definition['runtime_key'], 16)
        state = int(definition['runtime_state'], 16)
        armor, unresolved, invalid, visited = [], set(), set(), set()

        def visit(key, selected, trail):
            nonlocal total_visits
            if key in trail or len(trail) >= 32:
                raise live.Refusal('Cyclic or excessive ItemDef appearance graph')
            if (key, selected) in visited: return
            visited.add((key, selected)); total_visits += 1
            if len(visited) > 8192 or total_visits > 500000:
                raise live.Refusal('ItemDef expansion work budget exceeded')
            path = (*trail, key)
            if key in leaves and key in presets:
                raise live.Refusal('Key exists in both leaf and preset registries')
            if key in leaves:
                selected = selected or 0x44e21c90
                current, ancestors, found = key, set(), False
                category = 0
                while current:
                    if current in ancestors or len(ancestors) >= 32:
                        raise live.Refusal('Cyclic leaf state ancestry')
                    ancestors.add(current)
                    record = leaves.get(current)
                    if record is None:
                        unresolved.add(current); break
                    category = category or live.u32(record, 0x18)
                    if selected in states(current): found = True
                    current = live.u32(record, 4)
                if not found: invalid.add((key, selected))
                if category == 0xf8bb65be:
                    armor.append(dict(key=f'0x{key:08X}', state=f'0x{selected:08X}',
                                      state_available=found, path=[f'0x{v:08X}' for v in path]))
                return
            if key in presets:
                for child, selected_state in children(key): visit(child, selected_state, path)
                return
            unresolved.add(key)

        visit(start, state, ())
        output.append(dict(**definition, root_kind='leaf' if start in leaves else 'preset' if start in presets else 'unresolved',
                           armor_leaves=armor, unresolved=[f'0x{k:08X}' for k in sorted(unresolved)],
                           invalid_states=[dict(key=f'0x{k:08X}', state=f'0x{s:08X}') for k, s in sorted(invalid)]))
    return output


def capture(reader, title, definitions):
    roots = {name: reader.read(title + rva, 8) for name, rva in [('preset', live.PRESET_ROOT), ('leaf', live.LEAF_ROOT)]}
    preset = FlatBucket(reader, live.u64(roots['preset']), 80)
    leaf = FlatBucket(reader, live.u64(roots['leaf']), 88)
    observed, child_cache, state_cache = {}, {}, {}
    def read(address, size):
        raw = reader.read(address, size)
        if address in observed and observed[address] != raw: raise live.Refusal('Appearance auxiliary data changed')
        observed[address] = raw
        return raw
    def children(key):
        if key not in child_cache:
            row = preset.rows[key]; count = live.u32(row, 0x3c)
            if count > 128: raise live.Refusal('Preset children exceed bound')
            raw = read(live.u64(row, 0x40), count * 8) if count else b''
            child_cache[key] = [(live.u32(raw, at), live.u32(raw, at + 4)) for at in range(0, len(raw), 8)]
        return child_cache[key]
    def states(key):
        if key not in state_cache:
            row = leaf.rows[key]; count = live.u32(row, 12)
            if count > 128: raise live.Refusal('Leaf states exceed bound')
            raw = read(live.u64(row, 16), count * 184) if count else b''
            state_cache[key] = {live.u32(raw, at) for at in range(0, len(raw), 184)}
        return state_cache[key]
    rows = expand(definitions, preset.rows, leaf.rows, children, states)
    preset.stable(); leaf.stable()
    if any(reader.read(at, len(raw)) != raw for at, raw in observed.items()): raise live.Refusal('Appearance child/state arrays changed')
    if any(reader.read(title + rva, 8) != roots[name] for name, rva in [('preset', live.PRESET_ROOT), ('leaf', live.LEAF_ROOT)]):
        raise live.Refusal('Appearance registry roots changed')
    return dict(entries=rows, presets=len(preset.rows), leaves=len(leaf.rows),
                definitions_with_armor=sum(bool(row['armor_leaves']) for row in rows),
                definition_count=len(rows), armor_protection_verified=False, game_catalog_complete=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('state', 'qualification', 'definitions', 'out'): parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents: raise live.Refusal('Private output required')
    state = json.loads(args.state.read_text(encoding='utf-8-sig')); q = json.loads(args.qualification.read_text(encoding='utf-8-sig'))
    definitions = json.loads(args.definitions.read_text(encoding='utf-8-sig'))
    identity = (state['pid'], str(state['identity']['created']))
    if not q.get('qualified') or (q.get('pid'), str(q.get('creation_filetime'))) != identity or q.get('title_sha256') != live.TITLE_SHA256:
        raise live.Refusal('Fresh process-bound feature qualification required')
    if (definitions.get('pid'), str(definitions.get('creation_filetime'))) != identity or not definitions.get('read_only'):
        raise live.Refusal('ItemDef census must belong to this exact live process')
    if any(row['native_owner'] != 0 for row in definitions['entries']): raise live.Refusal('Only measured owner0 expansion supported')
    verify_owned_identity(state); process = live.Process(state)
    try:
        reader = live.BudgetReader(process.read, 64 << 20, 100000)
        result = capture(reader, int(q['title_base']), definitions['entries']); verify_owned_identity(state)
        result.update(pid=identity[0], creation_filetime=identity[1], read_only=True, no_native_calls=True)
        args.out.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(json.dumps({k: result[k] for k in ('definition_count', 'definitions_with_armor', 'presets', 'leaves')}))
    finally: process.close()


if __name__ == '__main__': main()
