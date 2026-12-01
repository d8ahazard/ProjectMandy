"""Inspect a linked native script's call sites with a read-only process handle.

External SDK supplies the instruction length metadata; no game code is shipped.
All program bytes and decoded reports remain in the private cache.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

import appearance_live_probe as live


def decode(data, at, obfuscated, lengths):
    if at < 0 or at + 2 > len(data):
        return None
    raw = struct.unpack_from('<H', data, at)[0]
    case = (raw * 0x3315) & 0xffff if obfuscated else raw
    if case >= len(lengths):
        return None
    size = lengths[case]
    if not 2 <= size <= 18 or at + size > len(data):
        return None
    payload = data[at + 2:at + size]
    if obfuscated:
        keys = bytes([0x85, 0x94, 0xa7, 0xb6, 0xc1, 0xd0, 0xe3, 0xf2,
                      0x0d, 0x1c, 0x2f, 0x3e, 0x49, 0x58, 0x6b, 0x7a])
        payload = bytes(((byte ^ keys[i]) * 0x6d) & 0xff for i, byte in enumerate(payload))
    return {'offset': at, 'case': case, 'length': size, 'operand': payload.hex()}


def instruction_lengths(sdk):
    """Load a bounded external metadata table, without accepting zero strides."""
    try:
        block = sdk.split('kCaseLength{{', 1)[1].split('}};', 1)[0]
    except IndexError as error:
        raise ValueError('Missing external instruction metadata') from error
    lengths = [int(x) for x in re.findall(r'\d+', re.sub(r'//[^\n]*', '', block))]
    if (len(lengths) != 530 or any(not 2 <= size <= 18 for size in lengths)
            or lengths[139] != 8 or lengths[144] != 2):
        raise ValueError('Unsupported instruction metadata')
    return lengths


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--state', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--sdk-source', type=Path, required=True)
    ap.add_argument('--program', type=lambda s: int(s, 0), default=0x48391b87)
    ap.add_argument('--handler', action='append', required=True, type=lambda s: int(s, 0))
    ap.add_argument('--window', action='append', default=[], help='Private decoded code window offset:bytes')
    ap.add_argument('--type-token', action='append', type=lambda s: int(s, 0), default=[])
    args = ap.parse_args()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents:
        raise SystemExit('Private output required')
    if len(args.handler) > 32:
        raise SystemExit('At most32 native handlers')
    state = json.loads(args.state.read_text(encoding='utf-8-sig'))
    log = (args.state.parent / 'shvi/shvi.log').read_text(encoding='utf-8', errors='replace')
    if len(log) > 8 << 20:
        raise SystemExit('Log bound exceeded')
    programs = set(int(x, 16) for x in re.findall(r'script linked ([0-9A-Fa-f]+) name 0x%08X\b' % args.program, log))
    globals_found = set(int(x, 16) for x in re.findall(r'native base global ([0-9A-Fa-f]+)', log))
    if len(programs) != 1 or len(globals_found) != 1:
        raise SystemExit('Expected unique linked program/native-base provenance')
    sdk = args.sdk_source.read_text(encoding='utf-8')
    lengths = instruction_lengths(sdk)
    process = live.Process(state)
    try:
        reader = live.BudgetReader(process.read, 8 << 20)
        size, tails = live.profile(Path('D:/GTA6/game_scarlett_master.exe'))
        title = live.find_title(reader, process, args.state, size, tails)
        program = programs.pop(); global_address = globals_found.pop()
        if not title <= global_address < title + size - 8:
            raise live.Refusal('Native-base global outside validated title')
        native_base = live.u64(reader.read(global_address, 8))
        header = reader.read(program, 0x150)
        if live.u32(header, 0x10) != args.program or struct.unpack_from('<H', header, 0x18)[0] != 111:
            raise live.Refusal('Linked program header/name/version mismatch')
        code, code_bytes = live.u64(header, 0xe8), live.u32(header, 0xf8)
        # The external host's measured native-program vehicle wrapper profile
        # checks this exact size at+f8; data+f0 can precede code after placement.
        if args.program != 0x48391b87 or code_bytes != 0x30528:
            raise live.Refusal('Unsupported native program code-size profile')
        data = reader.read(code, code_bytes)
        obfuscated = bool(header[0x111] & 1)
        instructions, resyncs, at = [], 0, 0
        while at < len(data):
            ins = decode(data, at, obfuscated, lengths)
            if ins is None:
                at += 2; resyncs += 1
                continue
            if ins['case'] == 139:
                operand = bytes.fromhex(ins['operand'])
                ins['native_handler'] = hex(native_base + live.u32(operand) - title)
            instructions.append(ins); at += ins['length']
        targets, matches = set(args.handler), []
        for i, ins in enumerate(instructions):
            if ins['case'] != 139:
                continue
            operand = bytes.fromhex(ins['operand'])
            offset = live.u32(operand)
            handler = (native_base + offset) - title
            if handler in targets:
                matches.append({'site': hex(ins['offset']), 'handler': hex(handler),
                                'argc': operand[4], 'retc': operand[5],
                                'instructions': instructions[max(0, i - 18):i + 4]})
        calibration = [ins for ins in instructions if 0x18247 <= ins['offset'] < 0x18247 + 40]
        windows = []
        for window in args.window:
            start, length = (int(value, 0) for value in window.split(':'))
            if not 0 <= start < len(data) or not 1 <= length <= 1024 or start + length > len(data):
                raise live.Refusal('Code window exceeds bound')
            windows.append({'offset': hex(start), 'bytes': length,
                            'sha256': hashlib.sha256(data[start:start + length]).hexdigest(),
                            'instructions': [ins for ins in instructions if start <= ins['offset'] < start + length]})
        types = []
        for token in args.type_token:
            if not 0 <= token < live.u32(header, 0x2c) or len(types) >= 8:
                raise live.Refusal('Type token exceeds bound')
            record_address = live.u64(header, 0x30) + token * 136
            record = reader.read(record_address, 136)
            parent = live.u64(record, 0x20)
            parent_record = reader.read(parent, 136) if parent else bytes(136)
            types.append({'token': hex(token), 'address': hex(record_address),
                          'handle': hex(live.u32(record, 0x1c)), 'full_name_hash': hex(live.u32(record, 0x18)),
                          'flags': hex(live.u32(record, 0x6c)),
                          'size_field': struct.unpack_from('<H', record, 0x70)[0],
                          'base_handle': hex(live.u32(parent_record, 0x1c)),
                          'base_full_name_hash': hex(live.u32(parent_record, 0x18)),
                          'record_private': record.hex()})
        if reader.read(program, len(header)) != header or reader.read(code, len(data)) != data:
            raise live.Refusal('Program changed during code snapshot')
        process.verify()
        report = {'pid': state['pid'], 'identity': state['identity'], 'program': hex(args.program),
                  'program_address': hex(program), 'title_base': hex(title), 'native_base': hex(native_base),
                  'code_base': hex(code), 'code_bytes': len(data), 'code_sha256': hashlib.sha256(data).hexdigest(),
                  'type_count': live.u32(header, 0x2c), 'obfuscated': obfuscated,
                  'instructions': len(instructions), 'resyncs': resyncs, 'matches': matches,
                  'windows': windows, 'types': types,
                  'known_ped_wrapper_calibration': calibration,
                  'limitation': 'Read-only static snapshot; call sites are not accepted wrapper entrypoints until validated.'}
        args.out.parent.mkdir(parents=True, exist_ok=True)
        with args.out.open('x', encoding='utf-8') as file:
            json.dump(report, file, indent=2); file.write('\n')
        print(json.dumps({'report': str(args.out), 'matches': [{k:v for k,v in m.items() if k != 'instructions'} for m in matches], 'resyncs': resyncs}))
    finally:
        process.close()


if __name__ == '__main__':
    try:
        main()
    except (live.Refusal, OSError, ValueError, KeyError, struct.error) as error:
        # An exited process or changing linked program is an ordinary refusal,
        # never a partly qualified receipt.
        print(json.dumps({'status': 'refused', 'qualified': False, 'reason': str(error)}), file=sys.stderr)
        sys.exit(2)
