"""Original bounded, read-only qualifier-policy reader and static validation.

Policy evidence establishes allowed pedtype membership, never physical fit,
ownership or authority to mutate a current actor.
"""
import hashlib
import struct

PROPERTY = 0x3a57a0fc
FEMALE = 0x6d155a1b
MALE = 0x1c2b2213
GUARDS = (
    (0x3e47c30, 399, 'aec93709718f82950ddb07bf67890b0efa3a3a0314a16e677ef631aad7a8c619'),
    (0x6a9c0, 170, '32a146d2e186b99f6192ac57d8d86b5893fe96a1fbfbd8c996f4eb6745ecf879'),
)


class PolicyNotReady(ValueError):
    pass


def qualified(policy):
    return (isinstance(policy, dict) and policy.get('schema') == 'ProjectMandy.PedtypePolicy'
            and policy.get('version') == 1 and policy.get('read_only') is True
            and policy.get('no_native_calls') is True and policy.get('property_key') == '0x3a57a0fc'
            and type(policy.get('mode')) is int and policy['mode'] in (0, 1, 2, 3)
            and policy.get('guard_sha256') == [row[2] for row in GUARDS])


def body(values, policy, complete=True):
    if not qualified(policy) or not complete or policy['mode'] == 2:
        return 'unknown'
    female, male = FEMALE in values, MALE in values
    return 'any' if female and male else 'female' if female else 'male' if male else 'unknown'


def collect_policy(reader, title):
    """Read the qualified map entry twice; no defaults for unregistered policy."""
    read = reader.read if hasattr(reader, 'read') else reader
    def check():
        for rva, size, digest in GUARDS:
            if hashlib.sha256(read(title + rva, size)).hexdigest() != digest:
                raise ValueError('Pedtype policy/predicate code differs from qualified layout')
    check()
    header_at = title + 0xab567c8
    header = read(header_at, 16)
    count, pointer = struct.unpack_from('<I', header)[0], struct.unpack_from('<Q', header, 8)[0]
    if not pointer or not count:
        raise PolicyNotReady('Pedtype property policy has not registered')
    if count > 65536 or count & (count - 1):
        raise ValueError('Pedtype policy table exceeds its bounded power-of-two layout')
    observed = {}; index = (PROPERTY >> 7) & (count - 1); mode = None
    for _ in range(count):
        at = pointer + index * 144
        raw = read(at, 144); observed[at] = raw
        hits = [struct.unpack_from('<I', raw, 20 + slot * 8)[0] for slot in range(16)
                if raw[slot] == PROPERTY & 127 and struct.unpack_from('<I', raw, 16 + slot * 8)[0] == PROPERTY]
        if len(hits) > 1: raise ValueError('Ambiguous pedtype property policy')
        if hits:
            mode = hits[0]; break
        if any(control >= 128 for control in raw[:16]): break
        index = (index + 1) & (count - 1)
    if mode is None: raise PolicyNotReady('Pedtype property is absent from registered policy')
    if mode not in (0, 1, 2, 3): raise ValueError('Unsupported pedtype property policy mode')
    if read(header_at, 16) != header or any(read(at, 144) != raw for at, raw in observed.items()):
        raise ValueError('Pedtype property policy changed during snapshot')
    check()
    return dict(schema='ProjectMandy.PedtypePolicy', version=1, read_only=True,
                no_native_calls=True, property_key='0x3a57a0fc', mode=mode,
                ancestor_union=mode in (0, 3), nearest_override=mode == 1, disabled=mode == 2,
                guard_sha256=[row[2] for row in GUARDS])
