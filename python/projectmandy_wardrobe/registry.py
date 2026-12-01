"""Original bounded registry queries; callers supply a read-only memory reader.

No game code or catalog payload is included. These offsets describe only the
separately fingerprinted runtime layout, not a portable title ABI.
"""
import struct


def u32(data, at=0):
    return struct.unpack_from('<I', data, at)[0]


def u64(data, at=0):
    return struct.unpack_from('<Q', data, at)[0]


def hx(value):
    return f'0x{value:08x}'


def collect(reader, bucket, max_records=50000, max_states=262144, keys=None):
    """Enumerate occupied leaf records, exact states and inherited pedtype tags.

    Rechecks every observed byte before returning. This is a stable snapshot,
    not a game pause. Missing parents and unknown pedtypes stay explicit.
    """
    if bucket.stride != 88 or bucket.groups is None or bucket.records > max_records:
        raise ValueError('Unsupported or unavailable bounded leaf registry')
    pointer = u64(bucket.header, 16)
    flat = reader.read(pointer, bucket.records * 88)
    entries = {}
    for group in range(bucket.count):
        start = group * 208
        for slot in range(16):
            control = bucket.groups[start + slot]
            if control >= 128:
                continue
            at = start + 16 + slot * 12
            key, index = u32(bucket.groups, at), u32(bucket.groups, at + 4)
            if control != key & 127 or index >= bucket.records or key in entries:
                raise ValueError('Ambiguous or invalid occupied registry index')
            record = flat[index * 88:(index + 1) * 88]
            if u32(record) != key:
                raise ValueError('Registry index/record identity mismatch')
            entries[key] = record
    requested = None if keys is None else set(keys)
    if requested is not None and (len(requested) > 2048 or any(type(k) is not int for k in requested)):
        raise ValueError('Requested leaf subset exceeds bounds')
    needed = set(entries) if requested is None else set()
    for key in requested or ():
        current, visited = key, set()
        while current and current in entries:
            if current in visited or len(visited) >= 32:
                raise ValueError('Cyclic or excessive leaf ancestry')
            visited.add(current); needed.add(current)
            current = u32(entries[current], 4)
    observed, values, total_states = {}, {}, 0

    def read(address, count):
        raw = reader.read(address, count)
        if address in observed and observed[address] != raw:
            raise ValueError('Catalog metadata changed during enumeration')
        observed[address] = raw
        return raw

    for key, record in entries.items():
        if key not in needed:
            continue
        count = u32(record, 12)
        tags = struct.unpack_from('<H', record, 0x38)[0]
        total_states += count
        if count > 128 or tags > 128 or total_states > max_states:
            raise ValueError('State/tag enumeration exceeds its bounds')
        states = read(u64(record, 16), count * 184) if count else b''
        state_keys = [u32(states, i * 184) for i in range(count)]
        if len(set(state_keys)) != count:
            raise ValueError('Duplicate leaf state keys')
        data = read(u64(record, 0x30), tags * 24) if tags else b''
        pedtypes = None
        duplicate_pedtype = False
        for i in range(tags):
            at = i * 24
            if u32(data, at) != 0x3a57a0fc:
                continue
            if pedtypes is not None:
                duplicate_pedtype = True
            length = u32(data, at + 12)
            if length > 64:
                raise ValueError('Pedtype values exceed the bounded list')
            raw = read(u64(data, at + 16), length * 4) if length else b''
            pedtypes = [u32(raw, j * 4) for j in range(length)]
        # Multiple property entries may carry modes we have not established.
        # Do not merge them or inherit through them as a body-type assertion.
        if duplicate_pedtype:
            pedtypes = []
        values[key] = {'key': hx(key), 'category': hx(u32(record, 0x18)),
                       'parent': u32(record, 4), 'own_states': state_keys,
                       'own_pedtypes': pedtypes}
    output = []
    for key, row in values.items():
        if requested is not None and key not in requested:
            continue
        current, visited, states, pedtypes, chain_complete = key, set(), {}, None, True
        while current:
            if current in visited or len(visited) >= 32:
                raise ValueError('Cyclic or excessive leaf ancestry')
            visited.add(current)
            ancestor = values.get(current)
            if ancestor is None:
                chain_complete = False
                break
            for state in ancestor['own_states']:
                states.setdefault(state, current)
            if pedtypes is None and ancestor['own_pedtypes'] is not None:
                pedtypes = ancestor['own_pedtypes']
            current = ancestor['parent']
        known = set(pedtypes or [])
        body = ('female' if known == {0x6d155a1b} else
                'male' if known == {0x1c2b2213} else
                'any' if known == {0x6d155a1b, 0x1c2b2213} else 'unknown')
        output.append({'key': row['key'], 'category': row['category'],
                       'parent': hx(row['parent']), 'state_keys': [hx(s) for s in sorted(states)],
                       'state_sources': {hx(s): hx(source) for s, source in states.items()},
                       'pedtype_values': [hx(v) for v in pedtypes or []],
                       'body': body, 'ancestry_complete': chain_complete,
                       'compatible': False, 'ownership_known': False})
    bucket.stable()
    if reader.read(pointer, len(flat)) != flat:
        raise ValueError('Leaf registry changed during enumeration')
    for address, raw in observed.items():
        if reader.read(address, len(raw)) != raw:
            raise ValueError('Leaf state/tag metadata changed during enumeration')
    return output


def item_definitions(reader, base, keys, diagnostics=None):
    """Mirror the item->native outfit descriptor lookup in 14739B0/3E97600.

    The caller fingerprints those functions separately. This returns the
    actual mapped key/state; it never assumes inventory and kit hashes match.
    """
    if len(keys) > 2048 or any(type(k) is not int or not 0 < k <= 0xffffffff for k in keys):
        raise ValueError('Item definition query exceeds its key bounds')
    address = base + 0xab567b8
    header = reader.read(address, 16)
    count, data = u32(header), u64(header, 8)
    if not count or count > 65536 or count & (count - 1):
        raise ValueError('Item definition registry is unavailable or unbounded')
    observed, output = {}, {}
    for key in keys:
        index = (key >> 7) & (count - 1)
        result = None
        for _ in range(count):
            at = data + index * 528
            group = observed.get(at)
            if group is None:
                group = reader.read(at, 528); observed[at] = group
            hits = []
            for slot in range(16):
                if group[slot] == key & 127 and u32(group, 16 + slot * 32) == key:
                    row = 16 + slot * 32
                    hits.append({'item_hash': hx(key), 'native_owner': group[row + 12] ^ 1,
                                 'runtime_key': hx(u32(group, row + 16)),
                                 'runtime_state': hx(u32(group, row + 20))})
            if len(hits) > 1:
                raise ValueError('Ambiguous item definition entries')
            if hits:
                result = hits[0]; break
            if 128 in group[:16]:
                break
            index = (index + 1) & (count - 1)
        output[key] = result
    for at, raw in observed.items():
        if reader.read(at, len(raw)) != raw:
            raise ValueError('Item definition registry changed during snapshot')
    if reader.read(address, 16) != header:
        raise ValueError('Item definition registry header changed')
    if diagnostics is not None:
        occupied = []
        for raw in observed.values():
            for slot in range(16):
                if raw[slot] < 128:
                    occupied.append(hx(u32(raw, 16 + slot * 32)))
        diagnostics.update(groups=count, inspected_groups=len(observed),
                           occupied_in_inspected_groups=len(occupied), sample_keys=occupied[:8])
    return output
