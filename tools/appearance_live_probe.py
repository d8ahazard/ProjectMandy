"""Read-only, identity-bound appearance graph inspection; private outputs only.

No target code executes. The sole process access is QUERY_INFORMATION | VM_READ.
Runtime offsets are supported only by the measured title fingerprint below.
"""
from __future__ import annotations

import argparse
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import sys

TIMESTAMP = 1794606036
TITLE_SHA256 = 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'
PRESET_ROOT = 0xab56730
LEAF_ROOT = 0xab566c0
ROOT = Path(__file__).resolve().parents[1]


class Refusal(RuntimeError):
    pass


def u32(data, at=0):
    return struct.unpack_from('<I', data, at)[0]


def u64(data, at=0):
    return struct.unpack_from('<Q', data, at)[0]


class BudgetReader:
    def __init__(self, source, budget=4 << 20, calls=4096):
        self.source, self.budget, self.calls = source, budget, calls
        self.bytes_read = self.read_calls = 0

    def read(self, address, size):
        if not 0x10000 <= address < 0x7fffffffffff or size < 0 or address + size >= 0x800000000000:
            raise Refusal('Noncanonical/null pointer or invalid size')
        if self.bytes_read + size > self.budget or self.read_calls >= self.calls:
            raise Refusal('Read budget exhausted')
        self.read_calls += 1
        self.bytes_read += size
        data = self.source(address, size)
        if len(data) != size:
            raise Refusal('Short memory read')
        return data


class Bucket:
    """Measured 48-byte runtime bucket, with a bounded Swiss group index."""
    def __init__(self, reader, address, stride):
        self.r, self.address, self.stride = reader, address, stride
        self.header = reader.read(address, 48)
        self.groups = None
        self.observed_records = {}
        self.count = u32(self.header, 0x18)
        # +8 capacity/+c count are measured in 19fe980 and the registration
        # functions, independently of their on-disk equivalents.
        self.capacity, self.records = u32(self.header, 8), u32(self.header, 12)
        if self.header[0x28] != 1:
            return
        if self.records > self.capacity or self.capacity > 131072:
            raise Refusal('Invalid or unbounded flat-array count/capacity')
        if self.count > 8192 or (self.count and self.count & (self.count - 1)):
            raise Refusal('Unbounded or unsupported bucket group count')
        if self.count:
            self.groups = reader.read(u64(self.header, 0x20), self.count * 208)

    def find(self, key):
        if self.groups is None:
            return None
        # Search bounded groups without assuming unmeasured flat-array capacity fields.
        hits = []
        for group in range(self.count):
            at = group * 208
            for slot in range(16):
                if self.groups[at + slot] != (key & 0x7f):
                    continue
                item = at + 16 + slot * 12
                if u32(self.groups, item) == key:
                    hits.append(u32(self.groups, item + 4))
        if not hits:
            return None
        if len(hits) != 1 or hits[0] >= self.records:
            raise Refusal('Duplicate key or unbounded flat index')
        address = u64(self.header, 0x10) + hits[0] * self.stride
        record = self.r.read(address, self.stride)
        if u32(record) != key:
            raise Refusal('Flat record ID does not match hash-index key')
        self.observed_records[address] = record
        return record

    def stable(self):
        if self.r.read(self.address, 48) != self.header:
            raise Refusal('Bucket changed during snapshot; discard graph')
        if self.groups is not None and self.r.read(u64(self.header, 0x20), len(self.groups)) != self.groups:
            raise Refusal('Hash index changed during snapshot; discard graph')
        for address, record in self.observed_records.items():
            if self.r.read(address, self.stride) != record:
                raise Refusal('Appearance record changed during snapshot; discard graph')


def graph(reader, base, keys, owners=(0, 1), max_nodes=256, max_depth=16):
    pointers = {kind: reader.read(base + rva, 8)
                for kind, rva in [('preset', PRESET_ROOT), ('leaf', LEAF_ROOT)]}
    roots = {kind: u64(value) for kind, value in pointers.items()}
    result = []
    buckets = []
    seen = set()

    def visit(owner, key, preset, leaf, depth):
        identity = (owner, key)
        if identity in seen:
            return
        if len(seen) >= max_nodes or depth > max_depth:
            raise Refusal('Graph node/depth bound exceeded')
        seen.add(identity)
        record = preset.find(key)
        node = {'owner': owner, 'key': f'0x{key:08x}', 'depth': depth}
        result.append(node)
        if record is not None:
            count, pointer = u32(record, 0x3c), u64(record, 0x40)
            if count > 128:
                raise Refusal('Included-preset array exceeds bound')
            children = reader.read(pointer, count * 8) if count else b''
            node.update(kind='compiled-preset', children=[f'0x{u32(children, i * 8):08x}' for i in range(count)],
                        included_kits=[{'key': f'0x{u32(children, i * 8):08x}',
                                        'state': f'0x{u32(children, i * 8 + 4):08x}'} for i in range(count)])
            for i in range(count):
                visit(owner, u32(children, i * 8), preset, leaf, depth + 1)
            if count and reader.read(pointer, count * 8) != children:
                raise Refusal('Included-preset array changed during snapshot')
            return
        record = leaf.find(key)
        if record is None:
            node.update(kind='unresolved')
            return
        # Runtime parent+4 and tag-map+30/+38 are confirmed by 3e46150.
        parent = u32(record, 4)
        tags = struct.unpack_from('<H', record, 0x38)[0]
        if tags > 256:
            raise Refusal('Leaf tag map exceeds bound')
        tag_data = reader.read(u64(record, 0x30), tags * 24) if tags else b''
        node.update(kind='leaf-kit', parent=f'0x{parent:08x}',
                    category=f'0x{u32(record, 0x18):08x}',
                    tag_keys=[f'0x{u32(tag_data, i * 24):08x}' for i in range(tags)])
        # Category+18 is independently consumed by 1aab839/11d6060; names and
        # association with Mandy still require separate verification.
        if parent:
            visit(owner, parent, preset, leaf, depth + 1)

    for owner in owners:
        if owner not in (0, 1):
            raise Refusal('Only measured owner buckets 0/1 are allowed')
        preset = Bucket(reader, roots['preset'] + owner * 48, 80)
        leaf = Bucket(reader, roots['leaf'] + owner * 48, 88)
        buckets.extend([preset, leaf])
        for key in keys:
            visit(owner, key, preset, leaf, 0)
    for bucket in buckets:
        bucket.stable()
    for kind, rva in [('preset', PRESET_ROOT), ('leaf', LEAF_ROOT)]:
        if reader.read(base + rva, 8) != pointers[kind]:
            raise Refusal('Root pointer changed during snapshot; discard graph')
    return {'nodes': result, 'buckets': [{'address': hex(b.address), 'stride': b.stride,
             'groups': b.count, 'records': b.records, 'capacity': b.capacity,
             'ready': b.header[0x28] == 1} for b in buckets],
            'limitation': 'Stable bounded snapshot, not an atomic game pause. Category names and visual identity are not established.'}


def catalogue_index(reader, base, keys):
    """Mirror only the bounded read lookup measured in 2795a70.

    This resolves catalogue resource availability, not actor existence or a
    model name. No resource handles are acquired and no requests are issued.
    """
    address = base + 0x98d4a60
    header = reader.read(address, 32)
    entries, buckets, count = u64(header), u64(header, 16), u32(header, 24)
    if not count:
        return {'ready': False, 'keys': [], 'meaning': 'Catalogue registry not initialized'}
    if count > 1048576:
        raise Refusal('Catalogue bucket count exceeds bound')
    result, observed = [], {}
    for key in keys:
        head_address = buckets + (key % count) * 4
        head = reader.read(head_address, 4)
        observed[head_address] = head
        index, visited = u32(head), set()
        item = {'key': f'0x{key:08x}', 'found': False}
        result.append(item)
        while index != 0xffffffff:
            if index in visited or index >= 131072 or len(visited) >= 256:
                raise Refusal('Catalogue index chain is cyclic or unbounded')
            visited.add(index)
            entry_address = entries + index * 12
            entry = reader.read(entry_address, 12)
            observed[entry_address] = entry
            if u32(entry) == key:
                token = u32(entry, 4)
                item.update(found=True, resource_token=f'0x{token:08x}',
                            resource_index=token & 0x3fffff,
                            valid_resource_index=token != 0xffffffff and (token & 0x3fffff) != 0x3fffff)
                break
            index = u32(entry, 8)
    for at, value in observed.items():
        if reader.read(at, len(value)) != value:
            raise Refusal('Catalogue registry changed during snapshot')
    if reader.read(address, 32) != header:
        raise Refusal('Catalogue registry header changed during snapshot')
    return {'ready': True, 'bucket_count': count, 'keys': result,
            'meaning': 'Available catalogue resource keys; not a model-name or visual-appearance assertion'}


def model_registry(reader, base, keys):
    """Raw registry lookup independent of our detour; inspect mode0 filtering.

    The normal resident branch of 4e929d0 is mirrored. Unresident/invalid slots
    are reported, never passed through its assertion/fallback branches.
    """
    count_address = base + 0x76d5cd4
    count_data = reader.read(count_address, 4)
    count = u32(count_data)
    if not count:
        return {'ready': False, 'keys': []}
    if count > 65536:
        raise Refusal('Model registry bucket count exceeds bound')
    pool_address = base + 0x76d5c98
    pool = reader.read(pool_address, 48)
    slots, stride, bitmap = u64(pool), u32(pool, 8), u64(pool, 40)
    if not 8 <= stride <= 4096:
        raise Refusal('Model slot stride unsupported')
    observed, results = {}, []
    def read(address, size):
        value = reader.read(address, size)
        observed[address] = value
        return value
    for key in keys:
        row = {'key': f'0x{key:016x}', 'found': False}
        results.append(row)
        bucket = base + 0x76d5cd0 + (key % count) * 88
        header = read(bucket, 88)
        length = u32(header, 12)
        if length > 65536:
            raise Refusal('Model key bucket exceeds bound')
        values = read(u64(header, 16), length * 8) if length else b''
        matches = [i for i in range(length) if u64(values, i * 8) == key]
        if not matches:
            continue
        if len(matches) != 1:
            raise Refusal('Duplicate raw model key')
        token = u32(read(u64(header, 32) + matches[0] * 4, 4))
        index = token & 0x3fffff
        excludes = u32(header, 44)
        if excludes > 65536:
            raise Refusal('Model exclusion array exceeds bound')
        excluded = read(u64(header, 48), excludes * 4) if excludes else b''
        mode0_filtered = any((u32(excluded, i * 4) & 0x3fffff) == index for i in range(excludes))
        row.update(found=True, token=f'0x{token:08x}', index=index,
                   mode0_filtered=mode0_filtered, exclusion_count=excludes)
        if index == 0x3fffff:
            row.update(resident=False, reason='invalid index sentinel')
            continue
        occupancy = read(bitmap + (index >> 3), 1)[0]
        if not (occupancy & (1 << (index & 7))) or not slots:
            row.update(resident=False, reason='model slot not occupied')
            continue
        pointer = u64(read(slots + index * stride, 8))
        if not pointer:
            row.update(resident=False, reason='resident slot pointer is null')
            continue
        model = read(pointer, 0xa0)
        kind = model[0x99] & 7
        row.update(resident=True, modelinfo=hex(pointer), stored_key=f'0x{u64(model, 0x60):016x}',
                   type_byte=f'0x{model[0x99]:02x}', model_type=kind,
                   raw_mode0_nonnull=not mode0_filtered)
        if kind == 6:
            row['ped_model_name'] = f'0x{u32(read(pointer + 0x21c, 4)):08x}'
        elif kind == 5:
            row['type5_child_selector'] = struct.unpack('<H', read(pointer + 0x3c8, 2))[0]
    for address, value in observed.items():
        if reader.read(address, len(value)) != value:
            raise Refusal('Raw model registry changed during snapshot')
    if reader.read(count_address, 4) != count_data or reader.read(pool_address, 48) != pool:
        raise Refusal('Raw model registry roots changed during snapshot')
    return {'ready': True, 'bucket_count': count, 'keys': results,
            'meaning': 'Independent raw registry/model slot read; bypasses alias and does not call native predicates'}


def find_ped_model_names(reader, base, names, slot_limit=65536):
    """Bounded resident pool census, independent of queried full64 keys."""
    pool_address = base + 0x76d5c98
    pool = reader.read(pool_address, 48)
    slots, stride, capacity_field, bitmap = u64(pool), u32(pool, 8), u32(pool, 12), u64(pool, 40)
    if not 8 <= stride <= 256 or not 0 < capacity_field <= 1048576:
        raise Refusal('Unsupported pool bounds for name census')
    count = min(capacity_field, slot_limit)
    occupancy = reader.read(bitmap, (count + 7) // 8)
    pointers = reader.read(slots, count * stride)
    hits, ped_count, resident_count = [], 0, 0
    for index in range(count):
        if not occupancy[index >> 3] & (1 << (index & 7)):
            continue
        pointer = u64(pointers, index * stride)
        if not pointer:
            continue
        resident_count += 1
        byte = reader.read(pointer + 0x99, 1)[0]
        if byte & 7 != 6:
            continue
        ped_count += 1
        name = u32(reader.read(pointer + 0x21c, 4))
        if name in names:
            key = u64(reader.read(pointer + 0x60, 8))
            hits.append({'name': f'0x{name:08x}', 'key': f'0x{key:016x}', 'index': index,
                         'modelinfo': hex(pointer), 'model_type': 6, 'type_byte': hex(byte)})
    if (reader.read(pool_address, 48) != pool or reader.read(bitmap, len(occupancy)) != occupancy
            or reader.read(slots, len(pointers)) != pointers):
        raise Refusal('Resident model pool changed during name census')
    for hit in hits:
        pointer = int(hit['modelinfo'], 16)
        if (u64(reader.read(pointer + 0x60, 8)) != int(hit['key'], 16)
                or u32(reader.read(pointer + 0x21c, 4)) != int(hit['name'], 16)):
            raise Refusal('Matched model changed during name census')
    return {'slot_limit': count, 'observed_capacity_field': capacity_field,
            'resident_slots': resident_count, 'ped_slots': ped_count, 'hits': hits,
            'meaning': 'Bounded resident type6 pool census; does not enumerate unloaded/composite models'}


class Process:
    def __init__(self, state):
        if os.name != 'nt' or C.sizeof(C.c_void_p) != 8:
            raise Refusal('Requires 64-bit Windows Python')
        self.k = C.WinDLL('kernel32', use_last_error=True)
        prototypes = {
            'OpenProcess': ([W.DWORD, W.BOOL, W.DWORD], W.HANDLE),
            'CloseHandle': ([W.HANDLE], W.BOOL),
            'ReadProcessMemory': ([W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)], W.BOOL),
            'QueryFullProcessImageNameW': ([W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)], W.BOOL),
            'GetProcessTimes': ([W.HANDLE] + [C.POINTER(W.FILETIME)] * 4, W.BOOL),
            'CreateToolhelp32Snapshot': ([W.DWORD, W.DWORD], W.HANDLE),
        }
        for name, (args, result) in prototypes.items():
            getattr(self.k, name).argtypes, getattr(self.k, name).restype = args, result
        self.pid, self.expected = int(state['pid']), state['identity']
        self.handle = self.k.OpenProcess(0x410, False, self.pid)
        if not self.handle:
            raise Refusal(f'OpenProcess read-only failed: {C.get_last_error()}')
        try:
            self.verify()
        except Exception:
            self.k.CloseHandle(self.handle)
            raise

    def verify(self):
        name, count = C.create_unicode_buffer(32768), W.DWORD(32768)
        if not self.k.QueryFullProcessImageNameW(self.handle, 0, name, C.byref(count)):
            raise Refusal('Cannot verify process image')
        times = [W.FILETIME() for _ in range(4)]
        if not self.k.GetProcessTimes(self.handle, *[C.byref(t) for t in times]):
            raise Refusal('Cannot verify creation time')
        created = (times[0].dwHighDateTime << 32) | times[0].dwLowDateTime
        if os.path.normcase(name.value) != os.path.normcase(self.expected['image']) or created != int(self.expected['created']):
            raise Refusal('PID identity mismatch')

    def read(self, address, size):
        data, actual = C.create_string_buffer(size), C.c_size_t()
        if not self.k.ReadProcessMemory(self.handle, address, data, size, C.byref(actual)) or actual.value != size:
            raise Refusal(f'ReadProcessMemory failed: {C.get_last_error()}')
        return data.raw

    def modules(self):
        class Module(C.Structure):
            _fields_ = [('dwSize', W.DWORD), ('th32ModuleID', W.DWORD), ('th32ProcessID', W.DWORD),
                        ('GlblcntUsage', W.DWORD), ('ProccntUsage', W.DWORD),
                        ('modBaseAddr', C.c_void_p), ('modBaseSize', W.DWORD), ('hModule', W.HANDLE),
                        ('szModule', W.WCHAR * 256), ('szExePath', W.WCHAR * 260)]
        for name in ('Module32FirstW', 'Module32NextW'):
            getattr(self.k, name).argtypes = [W.HANDLE, C.POINTER(Module)]
            getattr(self.k, name).restype = W.BOOL
        snap = self.k.CreateToolhelp32Snapshot(0x18, self.pid)
        if snap == C.c_void_p(-1).value:
            raise Refusal('Cannot enumerate process modules')
        try:
            entry = Module(); entry.dwSize = C.sizeof(entry)
            ok, result = self.k.Module32FirstW(snap, C.byref(entry)), []
            while ok:
                if len(result) >= 512:
                    raise Refusal('Module bound exceeded')
                result.append((entry.modBaseAddr, entry.modBaseSize, entry.szExePath))
                ok = self.k.Module32NextW(snap, C.byref(entry))
            return result
        finally:
            self.k.CloseHandle(snap)

    def close(self):
        self.k.CloseHandle(self.handle)


def profile(exe):
    data = exe.read_bytes()
    if hashlib.sha256(data).hexdigest() != TITLE_SHA256:
        raise Refusal('Original title file fingerprint mismatch')
    pe = u32(data, 0x3c); opt = pe + 24
    sections = []
    for i in range(struct.unpack_from('<H', data, pe + 6)[0]):
        at = opt + struct.unpack_from('<H', data, pe + 20)[0] + i * 40
        _, rva, size, offset = struct.unpack_from('<IIII', data, at + 8)
        sections.append((rva, size, offset))
    tails = []
    for rva, size in [(0xbf810, 227), (0x1947800, 424), (0x3e22fc0, 295), (0x2795a70, 348)]:
        for section, length, offset in sections:
            if section <= rva and rva + size <= section + length:
                tails.append((rva + 32, data[offset + rva - section + 32:offset + rva - section + size]))
                break
        else:
            raise Refusal('Fingerprint RVA is not file-backed')
    return u32(data, opt + 56), tails


def find_title(reader, process, state_path, size, tails):
    candidates = {base for base, length, _ in process.modules() if length == size}
    # Prepared title can be manually mapped, absent from Toolhelp. Only accept
    # bases explicitly logged in this run, then validate their mapped bytes.
    console = state_path.parent / 'console.log'
    if console.exists():
        with console.open('rb') as file:
            text = file.read(1 << 20).decode('utf-8', errors='replace')
        candidates.update(int(x, 16) for x in re.findall(r'image mapped base=(0x[0-9a-fA-F]+) preferred=0x140000000\b', text))
    matches = []
    for base in candidates:
        try:
            header = reader.read(base, 4096)
            pe = u32(header, 0x3c)
            if pe > 3500 or header[:2] != b'MZ' or header[pe:pe + 4] != b'PE\0\0':
                continue
            if (struct.unpack_from('<H', header, pe + 4)[0] != 0x8664 or u32(header, pe + 8) != TIMESTAMP
                    or struct.unpack_from('<H', header, pe + 24)[0] != 0x20b or u32(header, pe + 80) != size):
                continue
            if all(reader.read(base + rva, len(data)) == data for rva, data in tails):
                matches.append(base)
        except Refusal:
            continue
    if len(matches) != 1:
        raise Refusal(f'Expected one validated mapped title, found {len(matches)}')
    return matches[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--exe', type=Path, default=Path('D:/GTA6/game_scarlett_master.exe'))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--preset', action='append', type=lambda text: int(text, 0))
    parser.add_argument('--catalogue-key', action='append', type=lambda text: int(text, 0))
    parser.add_argument('--model-key', action='append', type=lambda text: int(text, 0))
    parser.add_argument('--find-model-name', action='append', type=lambda text: int(text, 0))
    parser.add_argument('--budget', type=int, default=4 << 20)
    args = parser.parse_args()
    out = args.out.resolve()
    private = Path('D:/XValkyrie-cache/ProjectMandy').resolve()
    if private not in out.parents or ROOT in out.parents:
        raise SystemExit('Live reports must remain under D:/XValkyrie-cache/ProjectMandy')
    if not 65536 <= args.budget <= 8 << 20:
        raise SystemExit('Budget must be 64 KiB..8 MiB')
    keys = args.preset or [0x8241e9c0]
    if len(keys) > 16 or any(not 0 < key <= 0xffffffff for key in keys):
        raise SystemExit('At most sixteen nonzero u32 keys')
    catalogues = args.catalogue_key or []
    if len(catalogues) > 16 or any(not 0 < key <= 0xffffffff for key in catalogues):
        raise SystemExit('At most sixteen nonzero u32 catalogue keys')
    models = args.model_key or []
    if len(models) > 8 or any(not 0 < key <= 0xffffffffffffffff for key in models):
        raise SystemExit('At most eight nonzero u64 model keys')
    names = args.find_model_name or []
    if len(names) > 8 or any(not 0 < key <= 0xffffffff for key in names):
        raise SystemExit('At most eight nonzero u32 model names')
    report, process = {'read_only': True, 'visual_identity_verified': False}, None
    try:
        state = json.loads(args.state.read_text(encoding='utf-8-sig'))
        size, tails = profile(args.exe)
        process = Process(state)
        reader = BudgetReader(process.read, args.budget, calls=100000 if names else 4096)
        base = find_title(reader, process, args.state, size, tails)
        report.update(pid=process.pid, identity=state['identity'], title_base=hex(base), title_sha256=TITLE_SHA256)
        report.update(graph(reader, base, keys))
        if catalogues:
            report['catalogue_index'] = catalogue_index(reader, base, catalogues)
        if models:
            report['model_registry'] = model_registry(reader, base, models)
        if names:
            report['resident_model_names'] = find_ped_model_names(reader, base, set(names))
        process.verify()
        report.update(status='snapshot', bytes_read=reader.bytes_read, read_calls=reader.read_calls)
    except (Refusal, OSError, ValueError, KeyError, struct.error) as exc:
        # Partial graphs are deliberately not published as valid snapshots.
        report = {'status': 'refused', 'read_only': True, 'reason': str(exc), 'visual_identity_verified': False}
    finally:
        if process is not None:
            process.close()
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open('x', encoding='utf-8') as file:
        json.dump(report, file, indent=2); file.write('\n')
    print(json.dumps({'report': str(out), 'status': report['status'],
                      'nodes': len(report.get('nodes', [])), 'reason': report.get('reason')}))
    return 0 if report['status'] == 'snapshot' else 2


if __name__ == '__main__':
    sys.exit(main())
