"""Original bounded read-only metadata snapshot for loader preparation.

The caller owns process identity, title-fingerprint qualification and lifecycle.
This module invokes no native functions and writes no process memory. Returned
identities are static metadata, never ownership, compatibility or mutation rights.
"""
from __future__ import annotations

import struct
import time

PRIMARY_NAME = 0x1e32a1bb
PRIMARY_QUALIFIER = 0x73186832
ALTERNATE_QUALIFIER = 0x00dca6e6
LABEL_KINDS = frozenset((PRIMARY_NAME, PRIMARY_QUALIFIER, ALTERNATE_QUALIFIER))


class MetadataNotReady(ValueError):
    """The loader can wait, within its own deadline, for metadata registration."""


class MetadataInvalid(ValueError):
    """A layout, consistency or resource bound failed; never publish this pass."""


def _u16(raw, at=0): return struct.unpack_from('<H', raw, at)[0]
def _u32(raw, at=0): return struct.unpack_from('<I', raw, at)[0]
def _u64(raw, at=0): return struct.unpack_from('<Q', raw, at)[0]
def _key(value): return f'0x{value:08x}'


class _Snapshot:
    def __init__(self, reader, deadline, byte_limit, call_limit):
        self.reader = getattr(reader, 'read', reader)
        self.deadline, self.byte_limit, self.call_limit = deadline, byte_limit, call_limit
        self.bytes = self.calls = 0
        self.observed = {}

    def _read(self, address, size):
        if (type(address) is not int or not 0x10000 <= address < 0x800000000000 or
                type(size) is not int or not 0 < size <= 8 << 20 or
                address + size > 0x800000000000):
            raise MetadataInvalid('Metadata pointer or read size exceeds bounds')
        if time.monotonic() > self.deadline:
            raise MetadataInvalid('Read-only metadata snapshot deadline exceeded')
        if self.bytes + size > self.byte_limit or self.calls >= self.call_limit:
            raise MetadataInvalid('Read-only metadata snapshot budget exceeded')
        self.bytes += size; self.calls += 1
        raw = self.reader(address, size)
        if not isinstance(raw, bytes) or len(raw) != size:
            raise MetadataInvalid('Metadata reader returned an incomplete byte span')
        return raw

    def read(self, address, size):
        identity = address, size
        if identity not in self.observed:
            self.observed[identity] = self._read(address, size)
        return self.observed[identity]

    def verify(self):
        # Re-read root pointers first; no changed generation can be committed.
        for (address, size), original in self.observed.items():
            if self._read(address, size) != original:
                raise MetadataInvalid('Metadata changed during preparation snapshot')


def collect(reader, title_base, *, timeout=15.0, byte_limit=64 << 20,
            call_limit=262144):
    """Snapshot exact ItemDB labels AND the distinct ItemId→appearance map.

    Use only after the loader qualifies the supported title and owned process.
    Null/empty roots raise MetadataNotReady, allowing bounded readiness polling
    before gameplay. All other failures discard this generation. `complete`
    means both structures were fully and stably enumerated, not that every item
    has resolved text, a garment mapping, physical fit or player availability.
    """
    if (type(title_base) is not int or not 0x10000 <= title_base < 0x800000000000 or
            not 0 < timeout <= 60 or not 0 < byte_limit <= 128 << 20 or
            not 0 < call_limit <= 524288):
        raise MetadataInvalid('Invalid preparation snapshot configuration')
    snap = _Snapshot(reader, time.monotonic() + timeout, byte_limit, call_limit)
    root = _u64(snap.read(title_base + 0xabb75a0, 8))
    if not root: raise MetadataNotReady('Item definitions have not registered yet')
    header = snap.read(root + 0x110, 16)
    pointer, count = _u64(header), _u16(header, 8)
    if not pointer or not count: raise MetadataNotReady('Item label definitions are not ready')
    raw = snap.read(pointer, count * 48)
    ids = [_u32(raw, index * 48) for index in range(count)]
    if not ids[0] or any(a >= b for a, b in zip(ids, ids[1:])):
        raise MetadataInvalid('Item definition identities are not nonzero and strictly sorted')
    items = {}
    label_count = 0
    for index, ident in enumerate(ids):
        at = index * 48
        group_pointer, group_count = _u64(raw, at + 0x10), _u16(raw, at + 0x18)
        if group_count > 256 or (group_count and not group_pointer):
            raise MetadataInvalid('Item label group list is unavailable or unbounded')
        groups = snap.read(group_pointer, group_count * 24) if group_count else b''
        labels = {}; seen = set()
        for group in range(group_count):
            offset = group * 24; kind = _u32(groups, offset)
            if not kind or kind in seen: raise MetadataInvalid('Item has an invalid or duplicate label group')
            seen.add(kind)
            if kind not in LABEL_KINDS: continue
            values, value_pointer = _u16(groups, offset + 16), _u64(groups, offset + 8)
            if values > 256 or (values and not value_pointer):
                raise MetadataInvalid('Item label values are unavailable or unbounded')
            data = snap.read(value_pointer, values * 4) if values else b''
            labels[kind] = [_u32(data, n * 4) for n in range(values)]
            label_count += values
        primary = labels.get(PRIMARY_NAME, [])
        items[ident] = dict(item_key=_key(ident),
            primary_label_key=_key(primary[0]) if primary and primary[0] else None,
            primary_label_keys=[_key(value) for value in primary],
            qualifier_labels={_key(kind): [_key(value) for value in values]
                for kind, values in labels.items() if kind != PRIMARY_NAME},
            appearance_pairs=[], label_definition_present=True)

    header = snap.read(title_base + 0xab567b8, 16)
    capacity, pointer = _u32(header), _u64(header, 8)
    if not capacity or not pointer: raise MetadataNotReady('Appearance item definitions are not ready')
    if capacity > 65536 or capacity & (capacity - 1) or capacity * 528 > 32 << 20:
        raise MetadataInvalid('Appearance definition table exceeds its bounded power-of-two layout')
    # The complete table can exceed a single read's 8MiB budget.
    span = capacity * 528
    blocks = [snap.read(pointer + offset, min(8 << 20, span - offset))
              for offset in range(0, span, 8 << 20)]
    table = b''.join(blocks); seen = set(); binding_count = 0
    for group in range(capacity):
        start = group * 528
        for slot in range(16):
            control = table[start + slot]
            if control >= 128: continue
            at = start + 16 + slot * 32; ident = _u32(table, at)
            if not ident or control != ident & 127 or ident in seen:
                raise MetadataInvalid('Appearance item identity is ambiguous or invalid')
            seen.add(ident); probe = (ident >> 7) & (capacity - 1)
            for _ in range(capacity):
                if probe == group: break
                if 128 in table[probe * 528:probe * 528 + 16]:
                    raise MetadataInvalid('Appearance item is not reachable by its native lookup')
                probe = (probe + 1) & (capacity - 1)
            else: raise MetadataInvalid('Appearance definition probe cycle')
            key, state = _u32(table, at + 16), _u32(table, at + 20)
            owner = table[at + 12] ^ 1
            row = items.setdefault(ident, dict(item_key=_key(ident), primary_label_key=None,
                primary_label_keys=[], qualifier_labels={}, appearance_pairs=[],
                label_definition_present=False))
            row['appearance_pairs'].append(dict(native_key=_key(key), state=_key(state),
                native_owner=owner, source='registered_item_definition'))
            binding_count += 1
    if not binding_count:
        raise MetadataNotReady('Appearance item table is allocated but definitions have not registered')
    snap.verify()
    return dict(schema='ProjectMandy.ItemDefinitions', version=1, complete=True,
        read_only=True, no_native_calls=True,
        items=[items[key] for key in sorted(items)], blockers=[],
        counts=dict(items=len(items), label_definitions=count,
            appearance_definitions=binding_count, label_values=label_count),
        scope='Stable preparation metadata only; no ownership, physical-fit or mutation authority')
