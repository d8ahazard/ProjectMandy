"""Bounded ASAV/JSAV inspection and plain-container rebuilding.

The JSON bytes are never reserialized. Object pairs and exact integer tokens
remain available to diagnostics, including duplicate keys and 64-bit GUIDs.
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import collections
import hashlib
import json
import struct

MAX_BYTES = 128 * 1024 * 1024
HEADER = 0x170


class SaveError(ValueError):
    pass


class ObjectPairs(list):
    """Ordered JSON members; intentionally does not collapse duplicate keys."""


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from('<I', data, offset)[0]


def signed_joaat(data: bytes, seed: int = 0) -> int:
    value = seed
    for byte in data:
        value = (value + (byte if byte < 128 else byte - 256)) & 0xffffffff
        value = (value + (value << 10)) & 0xffffffff
        value ^= value >> 6
    value = (value + (value << 3)) & 0xffffffff
    value ^= value >> 11
    return (value + (value << 15)) & 0xffffffff


def _bad_constant(value):
    raise SaveError('Non-finite JSON number: ' + value)


def parse_json(raw: bytes):
    try:
        return json.loads(raw, object_pairs_hook=ObjectPairs, parse_constant=_bad_constant)
    except (UnicodeError, json.JSONDecodeError, RecursionError) as error:
        raise SaveError('Malformed or excessively nested JSON') from error


def member(node, key):
    if not isinstance(node, ObjectPairs):
        raise SaveError('Expected an object')
    found = [value for name, value in node if name == key]
    if len(found) != 1:
        raise SaveError('Missing or ambiguous object member: ' + key)
    return found[0]


def json_stats(node):
    counts = collections.Counter()
    duplicates = []
    def visit(value, path, depth=0):
        if depth > 128:
            raise SaveError('JSON nesting limit')
        if isinstance(value, ObjectPairs):
            counts['objects'] += 1
            keys = collections.Counter(key for key, _ in value)
            duplicates.extend({'path': path, 'key': key, 'count': count}
                              for key, count in keys.items() if count > 1)
            for key, child in value:
                visit(child, path + '/' + key.replace('~', '~0').replace('/', '~1'), depth + 1)
        elif isinstance(value, list):
            counts['arrays'] += 1
            for index, child in enumerate(value):
                visit(child, path + '/' + str(index), depth + 1)
        else:
            counts[type(value).__name__] += 1
            if type(value) is int and abs(value) > 2**53 - 1:
                counts['wide_integer_tokens'] += 1
    visit(node, '')
    return {'types': dict(counts), 'duplicate_keys': duplicates}


def decode_lz4(source: bytes, expected: int) -> bytes:
    if not 0 <= expected <= MAX_BYTES:
        raise SaveError('Decoded size exceeds limit')
    output = bytearray()
    cursor = 0
    def length(initial):
        nonlocal cursor
        if initial != 15:
            return initial
        while True:
            if cursor >= len(source):
                raise SaveError('Truncated LZ4 length')
            byte = source[cursor]
            cursor += 1
            initial += byte
            if initial > MAX_BYTES:
                raise SaveError('LZ4 length exceeds limit')
            if byte != 255:
                return initial
    while cursor < len(source):
        token = source[cursor]
        cursor += 1
        literals = length(token >> 4)
        if cursor + literals > len(source) or len(output) + literals > expected:
            raise SaveError('LZ4 literal bounds')
        output += source[cursor:cursor + literals]
        cursor += literals
        if cursor == len(source):
            break
        if cursor + 2 > len(source):
            raise SaveError('Truncated LZ4 offset')
        distance = int.from_bytes(source[cursor:cursor + 2], 'little')
        cursor += 2
        matched = length(token & 15) + 4
        if not 0 < distance <= len(output) or len(output) + matched > expected:
            raise SaveError('LZ4 match bounds')
        for _ in range(matched):
            output.append(output[-distance])
    if len(output) != expected:
        raise SaveError('LZ4 output length mismatch')
    return bytes(output)


def encode_lz4(data: bytes) -> bytes:
    """Original greedy raw-block encoder, with five final literals."""
    if len(data) > MAX_BYTES:
        raise SaveError('Input exceeds limit')
    out = bytearray()
    table = {}
    anchor = cursor = 0
    def extension(value):
        while value >= 255:
            out.append(255)
            value -= 255
        out.append(value)
    while cursor <= len(data) - 12:
        key = data[cursor:cursor + 4]
        previous = table.get(key)
        table[key] = cursor
        if previous is None or cursor - previous > 65535:
            cursor += 1
            continue
        size = 4
        while cursor + size < len(data) - 5 and data[previous + size] == data[cursor + size]:
            size += 1
        literals = cursor - anchor
        out.append((min(literals, 15) << 4) | min(size - 4, 15))
        if literals >= 15:
            extension(literals - 15)
        out += data[anchor:cursor]
        out += (cursor - previous).to_bytes(2, 'little')
        if size - 4 >= 15:
            extension(size - 4 - 15)
        stop = cursor + size
        for position in range(cursor + 1, stop):
            table[data[position:position + 4]] = position
        cursor = anchor = stop
    literals = len(data) - anchor
    out.append(min(literals, 15) << 4)
    if literals >= 15:
        extension(literals - 15)
    out += data[anchor:]
    return bytes(out)


@dataclass
class Block:
    key: str
    offset: int
    length: int
    raw: bytes
    value: object


@dataclass
class Document:
    raw: bytes
    code_count: int
    script_count: int
    blocks: list[Block]


def parse_jsav(body: bytes) -> Document:
    if len(body) < 16 or len(body) > MAX_BYTES or body[:4] != b'JSAV':
        raise SaveError('Expected bounded JSAV input')
    version, codes, scripts = struct.unpack_from('<III', body, 4)
    count = codes + scripts
    end = 16 + 20 * count
    if version != 3 or count > 4096 or end > len(body):
        raise SaveError('Unsupported JSAV version or index')
    start = (end + 15) & ~15
    whole = parse_json(body[start:].rstrip(b'\0'))
    code_values = member(whole, 'CodeSaveBlocks')
    script_values = member(whole, 'ScriptSaveBlocks')
    if not isinstance(code_values, list) or isinstance(code_values, ObjectPairs) or not isinstance(script_values, list) or isinstance(script_values, ObjectPairs):
        raise SaveError('Invalid block arrays')
    if len(code_values) != codes or len(script_values) != scripts:
        raise SaveError('JSAV document/index count mismatch')
    blocks = []
    seen = set()
    previous_end = start
    for index in range(count):
        key, present, reserved, offset, size = struct.unpack_from('<IIIII', body, 16 + index * 20)
        kind = 'code' if index < codes else 'script'
        name = f'{kind}:{key:08x}'
        if present != 1 or reserved or not size or offset < previous_end or offset + size > len(body):
            raise SaveError('Invalid or overlapping JSAV indexed range')
        if name in seen:
            raise SaveError('Duplicate JSAV block identity')
        seen.add(name)
        previous_end = offset + size
        raw = body[offset:offset + size]
        value = parse_json(raw)
        expected_value = (code_values + script_values)[index]
        if value != expected_value:
            raise SaveError('JSAV indexed block differs from document')
        blocks.append(Block(name, offset, size, raw, value))
    return Document(body, codes, scripts, blocks)


def metadata_hash(metadata: bytes) -> int:
    value = 0
    for part in (metadata[0x10:0x18], metadata[0x24:0x124], metadata[0x18:0x1c],
                 metadata[0x1c:0x20], metadata[0x20:0x24], metadata[8:12]):
        value = signed_joaat(part, value)
    return value


@dataclass
class Save:
    path: Path
    raw: bytes
    document: Document
    metadata: bytes | None = None
    manifest: bytes | None = None
    header: dict | None = None


def stable_read(path: Path) -> bytes:
    before = path.stat()
    if before.st_size > MAX_BYTES:
        raise SaveError('Input exceeds size limit')
    data = path.read_bytes()
    after = path.stat()
    if (before.st_size, before.st_mtime_ns) != (after.st_size, after.st_mtime_ns):
        raise SaveError('Input changed during read; use a frozen snapshot')
    return data


def read_save(path) -> Save:
    path = Path(path).resolve(strict=True)
    if path.is_dir():
        path = path / '0'
    data = stable_read(path)
    if data[:4] == b'JSAV':
        return Save(path, data, parse_jsav(data))
    if len(data) < HEADER or data[:4] != b'ASAV':
        raise SaveError('Expected JSAV or ASAV')
    if (u32(data, 4), u32(data, 8), u32(data, 12), u32(data, 20)) != (2, 1, 3, HEADER):
        raise SaveError('Unsupported ASAV build/container layout')
    if u32(data, 16) & 0x180:
        raise SaveError('Encrypted ASAV is not supported by this plain-save bridge')
    packed, expanded = u32(data, 24), u32(data, 28)
    if packed != len(data) or struct.unpack_from('<Q', data, 0x168)[0] != len(data) or expanded < HEADER:
        raise SaveError('ASAV size mismatch')
    header = bytearray(data[:HEADER])
    header[0x160:0x164] = b'\0' * 4
    if signed_joaat(header, 0x4bf672ed) != u32(data, 0x160):
        raise SaveError('ASAV header checksum mismatch')
    metadata = stable_read(path.with_name('1'))
    manifest = stable_read(path.with_name('manifest'))
    if len(metadata) != 296 or u32(metadata, 0) != 6 or u32(metadata, 4) != len(data):
        raise SaveError('Save metadata layout/size mismatch')
    # The native loader takes decompression bounds from these duplicated sizes.
    if (u32(metadata, 0x1c), u32(metadata, 0x20)) != (packed, expanded):
        raise SaveError('Save metadata compressed/expanded sizes differ from ASAV')
    if signed_joaat(data) != u32(metadata, 8) or metadata_hash(metadata) != u32(metadata, 12):
        raise SaveError('Save metadata checksum mismatch')
    body = decode_lz4(data[HEADER:packed], expanded - HEADER)
    display = data[0x28:0x128].decode('utf-16le').split('\0', 1)[0]
    slot = data[0x128:0x150].split(b'\0', 1)[0].decode('ascii')
    info = {'version': 2, 'display': display, 'slot': slot,
            'progress_display_percent': struct.unpack_from('<f', data, 0x158)[0]}
    return Save(path, data, parse_jsav(body), metadata, manifest, info)


def rebuild_plain(save: Save, body: bytes) -> tuple[bytes, bytes | None, bytes | None]:
    parse_jsav(body)
    if body == save.document.raw:
        return save.raw, save.metadata, save.manifest
    if save.metadata is None:
        return body, None, None
    packed = encode_lz4(body)
    header = bytearray(save.raw[:HEADER])
    length = HEADER + len(packed)
    struct.pack_into('<II', header, 24, length, HEADER + len(body))
    struct.pack_into('<Q', header, 0x168, length)
    struct.pack_into('<I', header, 0x160, 0)
    struct.pack_into('<I', header, 0x160, signed_joaat(header, 0x4bf672ed))
    data = bytes(header) + packed
    metadata = bytearray(save.metadata)
    struct.pack_into('<II', metadata, 4, length, signed_joaat(data))
    # Blob1 mirrors the ASAV packed/expanded totals, including the header.
    # Leaving template values here makes the native decoder overrun a new blob.
    struct.pack_into('<II', metadata, 0x1c, length, HEADER + len(body))
    struct.pack_into('<I', metadata, 12, metadata_hash(metadata))
    return data, bytes(metadata), save.manifest
