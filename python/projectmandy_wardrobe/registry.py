"""Original bounded registry queries; callers supply a read-only memory reader.

No game code or catalog payload is included. These offsets describe only the
separately fingerprinted runtime layout, not a portable title ABI.
"""
import struct
import hashlib
from projectmandy_catalog import pedtype as policy_rules


def u32(data, at=0):
    return struct.unpack_from('<I', data, at)[0]


def u64(data, at=0):
    return struct.unpack_from('<Q', data, at)[0]


def hx(value):
    return f'0x{value:08x}'


_PARTIAL_RECORD_FAILURES = frozenset((
    'registry-record-retired', 'registry-record-replaced', 'registry-record-changed',
    'registry-storage-replaced', 'state-or-qualifier-changed',
    'Catalog metadata changed during enumeration', 'State/tag enumeration exceeds its bounds',
    'Duplicate leaf state keys', 'Leaf qualifier values exceed the bounded list',
))


def _recheck_observed(reader, observed, message, chunk_bytes=65536):
    """Recheck the same bytes using bounded adjacent/overlapping reads.

    Never bridge an unobserved gap or a chunk boundary. This changes syscall
    granularity only: every original byte, including unused fields, remains
    required to match. Contradictory overlapping observations also fail closed.
    """
    if type(chunk_bytes) is not int or chunk_bytes <= 0:
        raise ValueError('Readback chunk size must be positive')
    fragments = []
    for address, raw in observed.items():
        offset = 0
        while offset < len(raw):
            start = address + offset
            length = min(len(raw) - offset, chunk_bytes - start % chunk_bytes)
            fragments.append((start, raw[offset:offset + length]))
            offset += length
    fragments.sort(key=lambda row:row[0])
    start = None
    expected = bytearray()

    def check():
        if reader.read(start, len(expected)) != expected:
            raise ValueError(message)

    for address, raw in fragments:
        if start is None:
            start, expected = address, bytearray(raw)
            continue
        end = start + len(expected)
        if address > end or address // chunk_bytes != start // chunk_bytes:
            check()
            start, expected = address, bytearray(raw)
            continue
        overlap = min(end - address, len(raw))
        if expected[address - start:address - start + overlap] != raw[:overlap]:
            raise ValueError(message)
        expected.extend(raw[overlap:])
    if start is not None:
        check()


def collect(reader, bucket, max_records=50000, max_states=262144, keys=None, pedtype_policy=None, allow_partial=False,
            unavailable_qualifier_error=None):
    """Enumerate occupied leaf records, exact states and inherited pedtype tags.

    Strict mode rechecks every observed byte before returning. Optional runtime
    mode verifies each record locally and accounts failed rows without claiming
    one simultaneous whole-registry snapshot or granting mutation authority.

    Preparation may explicitly supply its reader's refusal exception class to
    account a noncanonical qualifier value payload as unresolved. No alternative
    union layout is inferred. All generation/layout/budget checks remain fatal;
    the default still refuses this payload error as well.
    """
    if unavailable_qualifier_error is not None and (
            not isinstance(unavailable_qualifier_error, type) or not issubclass(unavailable_qualifier_error, Exception)):
        raise ValueError('Qualifier refusal must be an explicit reader exception class')
    if bucket.stride != 88 or bucket.groups is None or bucket.records > max_records:
        raise ValueError('Unsupported or unavailable bounded leaf registry')
    # Callers may have performed other discovery since capturing this bucket.
    # Reject a stale index before following its captured flat-array pointer.
    bucket.stable()
    pointer = u64(bucket.header, 16)
    flat = reader.read(pointer, bucket.records * 88)
    if allow_partial:
        # Per-record capture still needs one coherent key/index census. This
        # short check does not demand the index stay frozen during all decoding.
        bucket.stable()
    entries = {}; indices={}
    for group in range(bucket.count):
        start = group * 208
        for slot in range(16):
            control = bucket.groups[start + slot]
            if control >= 128:
                continue
            at = start + 16 + slot * 12
            key, index = u32(bucket.groups, at), u32(bucket.groups, at + 4)
            if control != key & 127 or index >= bucket.records or key in entries:
                if not allow_partial:
                    bucket.stable()
                raise ValueError('Ambiguous or invalid occupied registry index')
            record = flat[index * 88:(index + 1) * 88]
            if u32(record) != key:
                # A changing header/index is a discarded generation, while a
                # stable mismatch remains a hard layout/identity failure.
                if not allow_partial:
                    bucket.stable()
                raise ValueError('Registry index/record identity mismatch')
            entries[key] = record
            indices[key] = index
    requested = None if keys is None else set(keys)
    if requested is not None and (len(requested) > 2048 or any(type(k) is not int for k in requested)):
        raise ValueError('Requested leaf subset exceeds bounds')
    needed = set(entries) if requested is None else set()
    for key in requested or ():
        current, visited = key, set()
        while current and current in entries:
            if current in visited or len(visited) >= 32:
                if allow_partial:break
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

    def strict_failure_recheck(address, original):
        # A decode failure is not evidence of a new layout until the bytes it
        # consumed are still current. Only observed changes become retryable
        # generation failures; unreadable/budget errors remain fatal.
        bucket.stable()
        if reader.read(address, 88) != original:
            raise ValueError('Leaf registry changed during enumeration')
        _recheck_observed(reader, observed, 'Leaf state/tag metadata changed during enumeration')

    def decode(key, record):
        nonlocal total_states
        count = u32(record, 12)
        tags = struct.unpack_from('<H', record, 0x38)[0]
        if count > 128 or tags > 128:
            raise ValueError('State/tag enumeration exceeds its bounds')
        if total_states + count > max_states:
            raise ValueError('State/tag enumeration budget exhausted')
        total_states += count
        states = read(u64(record, 16), count * 184) if count else b''
        state_keys = [u32(states, i * 184) for i in range(count)]
        if len(set(state_keys)) != count:
            raise ValueError('Duplicate leaf state keys')
        data = read(u64(record, 0x30), tags * 24) if tags else b''
        pedtypes = None
        all_qualifiers = {}; qualifier_records = []; tag_keys = []; metadata_errors=[]; pedtype_complete=True; qualifier_complete=True
        for i in range(tags):
            at = i * 24
            kind = u32(data, at)
            storage_kind = u32(data, at + 4)
            tag_keys.append(kind)
            # The 24-byte property record is a tagged union, not always a
            # vector. Storage0 is the proven {capacity,count,pointer} layout;
            # preserve other types without interpreting their inline payload
            # as a process pointer or inventing a value/name relationship.
            if storage_kind != 0:
                qualifier_records.append(dict(key=hx(kind),ordinal=i,storage_kind=storage_kind,
                    payload_sha256=hashlib.sha256(data[at+8:at+16]).hexdigest(),values=None,
                    error='Unsupported qualifier storage kind; value semantics are unqualified'))
                metadata_errors.append(dict(qualifier=hx(kind),ordinal=i,storage_kind=storage_kind,
                    reason='unsupported-qualifier-storage'))
                if kind == 0x3a57a0fc:pedtype_complete=False
                continue
            length = u32(data, at + 12)
            if length > 256:
                raise ValueError('Leaf qualifier values exceed the bounded list')
            try:
                raw = read(u64(data, at + 16), length * 4) if length else b''
            except Exception as error:
                # Only the explicitly selected reader refusal, at this exact
                # payload read, is an accountably unavailable value. Permission,
                # process, budget and generation failures must still abort.
                if (unavailable_qualifier_error is None or not isinstance(error, unavailable_qualifier_error)
                        or str(error) != 'Noncanonical/null pointer or invalid size'):
                    raise
                qualifier_records.append(dict(key=hx(kind),ordinal=i,storage_kind=storage_kind,
                    payload_sha256=hashlib.sha256(data[at+8:at+16]).hexdigest(),values=None,
                    error='Qualifier payload is unavailable; value semantics are unresolved'))
                metadata_errors.append(dict(qualifier=hx(kind),ordinal=i,storage_kind=storage_kind,
                    reason='unavailable-qualifier-payload',detail=str(error),error_type=type(error).__name__))
                qualifier_complete=False
                if kind == 0x3a57a0fc:pedtype_complete=False
                continue
            qualifier_values = [u32(raw, j * 4) for j in range(length)]
            qualifier_records.append(dict(key=hx(kind),ordinal=i,storage_kind=storage_kind,values=qualifier_values))
            # The guarded native lower_bound consumes the first equal-key
            # record. Preserve repeats without unioning or dropping them.
            all_qualifiers.setdefault(hx(kind),qualifier_values)
            if kind == 0x3a57a0fc and pedtypes is None:pedtypes = qualifier_values
        return {'key': hx(key), 'category': hx(u32(record, 0x18)),
                       'parent': u32(record, 4), 'own_states': state_keys,
                       'own_pedtypes': pedtypes, 'own_qualifiers': all_qualifiers,
                       'qualifier_records':qualifier_records,'qualifier_lookup_verified':tag_keys==sorted(tag_keys) and pedtype_complete and qualifier_complete,
                       'metadata_errors':metadata_errors,'record_snapshot_verified':True}

    for key, original in entries.items():
        if key not in needed:continue
        if not allow_partial:
            # Do not follow pointers copied from a census row that has already
            # changed. This is equality to the strict snapshot, not permission
            # to silently substitute a newer record or infer which field moved.
            if hasattr(bucket,'address') and reader.read(bucket.address,48) != bucket.header:
                raise ValueError('Bucket changed during snapshot; discard graph')
            address=pointer+indices[key]*88
            if reader.read(address,88) != original:
                raise ValueError('Leaf registry changed during enumeration')
            try:
                values[key]=decode(key,original)
            except Exception:
                strict_failure_recheck(address,original)
                raise
            continue
        observed.clear();stage='record'
        try:
            # A streaming registry can evict/compact rows while its root stays
            # allocated. Do not follow pointers copied from the initial census.
            if hasattr(bucket,'address'):
                header=reader.read(bucket.address,48)
                if header[0x28]!=1 or u64(header,16)!=pointer or indices[key]>=u32(header,12):raise ValueError('registry-record-retired')
            address=pointer+indices[key]*88;record=reader.read(address,88)
            if u32(record)!=key:raise ValueError('registry-record-replaced')
            stage='state-or-qualifier';row=decode(key,record)
            stage='readback'
            _recheck_observed(reader, observed, 'state-or-qualifier-changed')
            if reader.read(address,88)!=record:raise ValueError('registry-record-changed')
            if hasattr(bucket,'address'):
                header=reader.read(bucket.address,48)
                if header[0x28]!=1 or u64(header,16)!=pointer or indices[key]>=u32(header,12):raise ValueError('registry-storage-replaced')
            values[key]=row
        except Exception as error:
            # Only recognized catalog-row consistency/encoding failures are
            # accounted locally. Reader Refusal, OS/permission/process errors,
            # timeouts, global budgets and unexpected defects remain fatal.
            if not isinstance(error,ValueError) or str(error) not in _PARTIAL_RECORD_FAILURES:raise
            values[key]={'key':hx(key),'category':hx(u32(original,0x18)),
                'parent':u32(original,4),'own_states':[],'own_pedtypes':None,
                'own_qualifiers':{},'qualifier_records':[],
                'qualifier_lookup_verified':False,'record_snapshot_verified':False,
                'metadata_errors':[dict(reason='runtime-record-unresolved',stage=stage,
                    detail=str(error)[:160],error_type=type(error).__name__)]}
    output = []
    for key, row in values.items():
        if requested is not None and key not in requested:
            continue
        current, visited, states, pedtypes, chain_complete = key, set(), {}, None, True
        assignments = []; lookup_verified = True; metadata_errors=[]
        while current:
            if current in visited or len(visited) >= 32:
                if allow_partial:
                    chain_complete=False;metadata_errors.append(dict(source_leaf=hx(current),reason='cyclic-or-excessive-ancestry'));break
                raise ValueError('Cyclic or excessive leaf ancestry')
            visited.add(current)
            ancestor = values.get(current)
            if ancestor is None:
                chain_complete = False
                break
            chain_complete = chain_complete and ancestor['record_snapshot_verified']
            for state in ancestor['own_states']:
                states.setdefault(state, current)
            assignments.append(dict(key=hx(current), qualifiers=ancestor['own_qualifiers'],qualifier_records=ancestor['qualifier_records']))
            metadata_errors.extend(dict(source_leaf=hx(current),**error)for error in ancestor['metadata_errors'])
            lookup_verified = lookup_verified and ancestor['qualifier_lookup_verified']
            own = ancestor['own_pedtypes']
            if own is not None:
                if pedtypes is None: pedtypes = list(own)
                elif policy_rules.qualified(pedtype_policy) and pedtype_policy['mode'] in (0, 3):
                    pedtypes.extend(own)
            current = ancestor['parent']
        known = set(pedtypes or [])
        body = policy_rules.body(known, pedtype_policy, chain_complete and lookup_verified)
        output.append({'key': row['key'], 'category': row['category'],
                       'parent': hx(row['parent']), 'state_keys': [hx(s) for s in sorted(states)],
                       'state_sources': {hx(s): hx(source) for s, source in states.items()},
                       'pedtype_values': [hx(v) for v in sorted(known)],
                       'body': body, 'ancestry_complete': chain_complete,'qualifier_lookup_verified':lookup_verified,
                       'qualifier_ancestry': assignments, 'pedtype_policy': pedtype_policy,
                       'metadata_complete':not metadata_errors,'metadata_errors':metadata_errors,
                       'record_snapshot_verified':row['record_snapshot_verified'],
                       'snapshot_complete':not allow_partial,
                       'supported_body_excluded': bool(policy_rules.qualified(pedtype_policy) and pedtype_policy['mode'] != 2 and chain_complete and lookup_verified and known and not known.intersection({policy_rules.FEMALE, policy_rules.MALE})),
                       'compatible': False, 'ownership_known': False})
    if not allow_partial:
        bucket.stable()
        if reader.read(pointer, len(flat)) != flat:
            raise ValueError('Leaf registry changed during enumeration')
        _recheck_observed(reader, observed, 'Leaf state/tag metadata changed during enumeration')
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
