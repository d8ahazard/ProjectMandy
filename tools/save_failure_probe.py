"""Read-only save-pump scalar observation for the verified title build.

Records branch evidence, not named game error messages or gameplay acceptance.
No native calls, target writes, injection, or target allocations.
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import json
from pathlib import Path
import struct

from pm_runtime import identity, private_path, read_json
from save_perschar_probe import Reader, probe

ERROR_RVA = 0x692cf10
AUTOSAVE_RVA = 0x78ccd7c
PUMP_RVA = 0x78cce1c
FINGERPRINTS = {
    0x28948b0: (7, '37b719e245ba93b6e2008e1b033a7589ca3c279830c1252bf0e333c6dc1d3201'),
    0x289b800: (48, '075f9c2d99b03ae1ab29fa4338cb7d0e4abdc2277dc13e0ff72b8532503c8c8b'),
    0x28b8330: (48, '2d34ebd6a9f27c0168f4c10a6f67d6ee4ab1451307472efb89004cfcd05b6493'),
}


def decode_scalars(error_block: bytes, autosave: bytes, pump_block: bytes) -> dict:
    """Pure bounded decoder; labels describe measured branches only."""
    if len(error_block) != 44 or len(autosave) != 1 or len(pump_block) != 16:
        raise ValueError('Unexpected save-state observation sizes')
    code = struct.unpack_from('<I', error_block)[0]
    branch = {
        9: 'Save pump reported a precondition or queue-start refusal.',
        10: 'Save pump reported its completed-operation failure branch.',
        22: 'Save pump reported the 0x2894140 guard branch.',
    }.get(code, 'No branch classification established for this value.')
    return {
        'save_error_enum': code,
        'save_error_enum_hex': f'0x{code:08x}',
        'save_error_branch': branch,
        'header_slot_word': struct.unpack_from('<I', error_block, 40)[0],
        'header_autosave_byte': autosave[0],
        'pump_pending_byte': pump_block[0],
        'pump_object_index': struct.unpack_from('<i', pump_block, 12)[0],
        'hresult': None,
        'interpretation': 'A title enum and scalar snapshot, not an HRESULT; may describe a prior operation.',
    }


def observe(state: dict) -> dict:
    # Existing probe pins PID creation/image, mapped title timestamp and lookup
    # code before giving us its image base. No character records are requested.
    header = probe(state, [])
    base = int(header['image_base'], 16)
    reader = Reader(state['pid'])
    try:
        if identity(state['pid']) != state['identity']:
            raise ValueError('Owned process identity changed')
        fingerprints = {}
        for rva, (size, expected_hash) in FINGERPRINTS.items():
            actual = reader.read(base + rva, size)
            actual_hash = hashlib.sha256(actual).hexdigest()
            if actual_hash != expected_hash:
                raise ValueError(f'Save code fingerprint mismatch at {rva:#x}')
            fingerprints[f'0x{rva:x}'] = actual_hash

        def snapshot():
            return (reader.read(base + ERROR_RVA, 44),
                    reader.read(base + AUTOSAVE_RVA, 1),
                    reader.read(base + PUMP_RVA, 16))

        first = snapshot()
        second = snapshot()
        if first != second:
            raise ValueError('Save state changed during observation; retry later')
        decoded = decode_scalars(*second)
        if identity(state['pid']) != state['identity']:
            raise ValueError('Owned process identity changed during observation')
        return {
            'utc': datetime.datetime.now(datetime.timezone.utc).isoformat(),
            'pid': state['pid'], 'identity': state['identity'],
            'image_base': header['image_base'], 'module': header['module'],
            'timestamp_verified': header['timestamp_verified'],
            'save_code_sha256': fingerprints, 'stable_snapshot': True,
            'state': decoded, 'process_writes': 0, 'native_calls': 0,
            'read_bytes': header['read_bytes'] + reader.bytes_read,
        }
    finally:
        reader.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, default=Path('D:/XValkyrie-cache/ProjectMandy/latest.json'))
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    output = private_path(args.out)
    report = observe(read_json(args.state))
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open('x', encoding='utf-8') as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
