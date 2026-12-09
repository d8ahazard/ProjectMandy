"""Bounded decoder for locally supplied self-describing text-table resources.

Format reference: SixNG text.rs at ba3b9baa8ec77f3b08d9298f1b41e3992f925d48,
GPL-3.0; this is an original implementation of its documented layout. It ships
no labels, localized strings, dictionaries or example game resources.
"""
from __future__ import annotations
import struct

STRING_REFS = 0xa8478889
HASH_MAP = 0x101
STRING_BLOB = 0x10


def parse(data, *, max_strings=1_000_000, max_string_bytes=1 << 20):
    if len(data) < 0x50 or data[0x10:0x15] != b'0DRPz':
        raise ValueError('Not a supported metadata resource')
    def word(at, size):
        if at < 0 or at+size > len(data): raise ValueError('Text-table integer is out of bounds')
        return int.from_bytes(data[at:at+size], 'little')
    def system(pointer):
        at = pointer & 0x0fffffff
        if pointer >> 28 != 5 or at >= len(data): raise ValueError('Text-table system pointer is out of bounds')
        return at
    table = system(word(0x38, 8)); count = word(0x4c, 2)
    if not 1 <= count <= 4096 or table+count*16 > len(data):
        raise ValueError('Text-table block count is out of bounds')
    blocks = []
    for i in range(count):
        at = table+i*16; kind = word(at, 4); size = word(at+4, 4); start = system(word(at+8, 8))
        if start+size > len(data): raise ValueError('Text-table block extends past the resource')
        blocks.append((kind, start, size))
    def unique(kind):
        rows = [row for row in blocks if row[0] == kind]
        if len(rows) != 1: raise ValueError('Text-table required block is absent or ambiguous')
        return rows[0]
    _, refs, refs_size = unique(STRING_REFS); _, mapping, mapping_size = unique(HASH_MAP)
    if refs_size % 16 or mapping_size % 16 or refs_size//16 > max_strings:
        raise ValueError('Text-table reference/map size is invalid')
    references = refs_size//16; result = {}; indices = set()
    for at in range(mapping, mapping+mapping_size, 16):
        label, reserved, pointer = struct.unpack_from('<IIQ', data, at)
        # Control groups are interspersed with slots; only canonical occupied
        # values are records. Every accepted reference is checked independently.
        if not label or reserved or pointer & 0xffffff != 1: continue
        index = pointer >> 24
        if index >= references: raise ValueError('Localized label references an absent string')
        ref = word(refs+index*16+8, 8); offset, block = ref >> 20, ref & 0xfffff
        if not 1 <= block <= len(blocks) or blocks[block-1][0] != STRING_BLOB:
            raise ValueError('Localized string does not reference a string-blob block')
        _, start, size = blocks[block-1]
        if offset >= size: raise ValueError('Localized string offset exceeds its blob')
        end = data.find(b'\0', start+offset, min(start+size, start+offset+max_string_bytes+1))
        if end < 0: raise ValueError('Localized string is unterminated or exceeds its bound')
        text = data[start+offset:end].decode('utf-8', errors='strict')
        if label in result and result[label] != text:
            raise ValueError('Localized label has conflicting text in one bank')
        result[label] = text; indices.add(index)
    if references and not result: raise ValueError('Text table has references but no readable occupied labels')
    return {'labels': result, 'string_references': references, 'mapped_references': len(indices),
            'unused_references': references-len(indices), 'block_count': len(blocks)}
