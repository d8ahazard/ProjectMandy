"""Bounded read-only persistence lookup diagnostic for an owned live session.

No native calls, injection, allocations in the target, or process writes.
Mirrors the verified 1.0.2.1 lookup's 16-slot control-byte hash table.
"""
from __future__ import annotations

import argparse
import ctypes
from ctypes import wintypes as w
import datetime
import hashlib
import json
from pathlib import Path
import struct
import subprocess

from pm_runtime import identity, private_path, read_json

TIMESTAMP = 1794606036
COUNT_RVA, TABLE_RVA = 0x78b0dc0, 0x78b0dc8
GETTER_RVA, GETTER_BYTES = 0x4fcd1c0, 0xae
LUCIA = 0xd058819f


def locate_record(read, count, table, key, max_buckets=128):
    """Pure read callback; keys/control bytes and parent table are rechecked."""
    if count == 0:
        return {'status': 'registry_empty', 'record_found': False, 'buckets_examined': 0}
    if count > 1 << 20 or count & (count - 1) or table < 0x10000:
        raise ValueError('Unexpected registry layout')
    start = (key >> 7) & (count - 1)
    fingerprint = key & 0x7f
    limit = min(count, max_buckets)
    for offset in range(limit):
        bucket = (start + offset) & (count - 1)
        address = table + bucket * 0x110
        block = read(address, 0x110)
        controls = block[:16]
        match = None
        for slot, control in enumerate(controls):
            if control != fingerprint:
                continue
            entry_key, _, pointer = struct.unpack_from('<IIQ', block, 0x10 + slot * 16)
            if entry_key == key:
                match = (slot, pointer)
                break
        if block != read(address, 0x110):
            raise ValueError('Registry bucket changed during observation; retry later')
        if match is not None:
            slot, pointer = match
            result = {'bucket': bucket, 'slot': slot, 'entry_key': f'0x{key:08x}',
                      'buckets_examined': offset + 1, 'record_pointer': f'0x{pointer:x}'}
            if pointer == 0:
                return dict(result, status='key_found_null_record', record_found=False)
            record = read(pointer, 0x20)
            if record != read(pointer, 0x20):
                raise ValueError('Persistent character record changed during observation')
            return dict(result, status='record_found', record_found=True,
                        model_key_token=f'0x{struct.unpack_from("<Q", record, 8)[0]:016x}',
                        model_set_word=f'0x{struct.unpack_from("<I", record, 0x10)[0]:08x}',
                        outfit_hash=f'0x{struct.unpack_from("<I", record, 0x14)[0]:08x}')
        # vpsignb(ctrl, ctrl, ctrl) has a high bit only for ctrl==0x80.
        if 0x80 in controls:
            return {'status': 'key_absent', 'record_found': False, 'bucket': bucket,
                    'buckets_examined': offset + 1, 'empty_control_seen': True}
    return {'status': 'probe_limit', 'record_found': False, 'buckets_examined': limit,
            'absence_proven': False}


class Reader:
    class Region(ctypes.Structure):
        _fields_ = [('base', ctypes.c_void_p), ('allocation', ctypes.c_void_p),
                    ('allocation_protection', w.DWORD), ('partition', w.WORD),
                    ('size', ctypes.c_size_t), ('state', w.DWORD),
                    ('protection', w.DWORD), ('kind', w.DWORD)]

    def __init__(self, pid):
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        self.k.OpenProcess.argtypes = (w.DWORD, w.BOOL, w.DWORD)
        self.k.OpenProcess.restype = w.HANDLE
        self.k.ReadProcessMemory.argtypes = (w.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t))
        self.k.VirtualQueryEx.argtypes = (w.HANDLE, ctypes.c_void_p, ctypes.POINTER(self.Region), ctypes.c_size_t)
        self.k.VirtualQueryEx.restype = ctypes.c_size_t
        self.k.CloseHandle.argtypes = (w.HANDLE,)
        self.handle = self.k.OpenProcess(0x1000 | 0x0010, False, pid)
        if not self.handle:
            raise ctypes.WinError(ctypes.get_last_error())
        self.bytes_read = 0

    def close(self):
        self.k.CloseHandle(self.handle)

    def read(self, address, size):
        if not 0 < size <= 65536 or self.bytes_read + size > 256 * 1024:
            raise ValueError('Read budget exceeded')
        cursor = address
        while cursor < address + size:
            region = self.Region()
            if not self.k.VirtualQueryEx(self.handle, cursor, ctypes.byref(region), ctypes.sizeof(region)):
                raise ctypes.WinError(ctypes.get_last_error())
            if region.state != 0x1000 or region.protection & (0x100 | 1):
                raise ValueError('Target page is not safely readable')
            stop = int(region.base) + region.size
            if stop <= cursor:
                raise ValueError('Invalid region boundary')
            cursor = min(stop, address + size)
        data = ctypes.create_string_buffer(size)
        received = ctypes.c_size_t()
        if not self.k.ReadProcessMemory(self.handle, address, data, size, ctypes.byref(received)) or received.value != size:
            raise ctypes.WinError(ctypes.get_last_error())
        self.bytes_read += size
        return data.raw


def module_candidates(pid):
    # Native module metadata only. No interaction with a window or the title.
    command = f'(Get-Process -Id {int(pid)}).Modules | Where-Object {{ $_.ModuleMemorySize -gt {TABLE_RVA + 8} }} | Select-Object FileName,ModuleMemorySize,@{{n="Base";e={{$_.BaseAddress.ToInt64()}}}} | ConvertTo-Json -Compress'
    raw = subprocess.check_output(['powershell', '-NoProfile', '-Command', command], text=True).strip()
    result = json.loads(raw or '[]')
    return result if isinstance(result, list) else [result]


def file_bytes_at(path, rva, size):
    with Path(path).open('rb') as source:
        source.seek(0x3c)
        pe = struct.unpack('<I', source.read(4))[0]
        source.seek(pe + 6)
        count = struct.unpack('<H', source.read(2))[0]
        source.seek(pe + 20)
        opt_size = struct.unpack('<H', source.read(2))[0]
        source.seek(pe + 24 + opt_size)
        for _ in range(count):
            section = source.read(40)
            virtual, raw_size, raw_offset = struct.unpack_from('<III', section, 12)
            if virtual <= rva and rva + size <= virtual + raw_size:
                source.seek(raw_offset + rva - virtual)
                return source.read(size)
    raise ValueError('Requested function not backed by the configured game file')


def probe(state, keys):
    expected = state['identity']
    pid = state['pid']
    if identity(pid) != expected:
        raise ValueError('Owned process identity no longer matches')
    reader = Reader(pid)
    try:
        images = []
        for candidate in module_candidates(pid):
            base = candidate['Base']
            dos = reader.read(base, 0x40)
            if dos[:2] != b'MZ':
                continue
            pe_offset = struct.unpack_from('<I', dos, 0x3c)[0]
            if pe_offset > 0x1000:
                continue
            pe = reader.read(base + pe_offset, 0x60)
            if pe[:4] == b'PE\0\0' and struct.unpack_from('<I', pe, 8)[0] == TIMESTAMP:
                images.append(candidate)
        if len(images) != 1:
            raise ValueError('Expected exactly one compatible mapped title image')
        image = images[0]
        base = image['Base']
        game = Path(state['native_environment'].get('VICTORY_GAME_DIR', 'D:/GTA6')) / 'game_scarlett_master.exe'
        original = file_bytes_at(game, GETTER_RVA, GETTER_BYTES)
        mapped = reader.read(base + GETTER_RVA, GETTER_BYTES)
        if original != mapped:
            raise ValueError('Persistent-character lookup bytes differ from the inspected source build')
        header = reader.read(base + COUNT_RVA, 16)
        count, table = struct.unpack_from('<I', header)[0], struct.unpack_from('<Q', header, 8)[0]
        results = []
        for key in keys:
            row = locate_record(reader.read, count, table, key)
            row['character_hash'] = f'0x{key:08x}'
            results.append(row)
        if reader.read(base + COUNT_RVA, 16) != header:
            raise ValueError('Registry root changed during observation')
        if identity(pid) != expected:
            raise ValueError('Owned process changed during observation')
        return {'utc': datetime.datetime.now(datetime.timezone.utc).isoformat(), 'pid': pid,
                'identity': expected, 'image_base': f'0x{base:x}', 'module': image['FileName'],
                'timestamp_verified': TIMESTAMP, 'lookup_bytes_sha256': hashlib.sha256(mapped).hexdigest(),
                'bucket_count': count, 'registry_pointer': f'0x{table:x}', 'results': results,
                'read_bytes': reader.bytes_read, 'process_writes': 0, 'native_calls': 0,
                'limits': 'Read-only unlocked observation with repeated-root/bucket/record checks; not actor identity or appearance proof.'}
    finally:
        reader.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, default=Path('D:/XValkyrie-cache/ProjectMandy/latest.json'))
    parser.add_argument('--hash', dest='hashes', action='append', type=lambda value: int(value, 0))
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    output = private_path(args.out)
    output.parent.mkdir(parents=True, exist_ok=True)
    report = probe(read_json(args.state), args.hashes or [LUCIA])
    with output.open('x', encoding='utf-8') as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
