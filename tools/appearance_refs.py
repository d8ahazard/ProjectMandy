"""Find bounded RIP-relative references; raw game-derived reports stay private."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--target', action='append', required=True, type=lambda value: int(value, 0))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--calls', action='store_true', help='Find rel32 CALL/JMP candidates instead of RIP operands')
    args = parser.parse_args()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents:
        raise SystemExit('Reports must remain in the private cache')
    data = args.exe.read_bytes()
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    opt = pe + 24
    targets, refs = set(args.target), []
    for index in range(struct.unpack_from('<H', data, pe + 6)[0]):
        at = opt + struct.unpack_from('<H', data, pe + 20)[0] + index * 40
        _, rva, size, offset = struct.unpack_from('<IIII', data, at + 8)
        flags = struct.unpack_from('<I', data, at + 36)[0]
        if not flags & 0x20000000:
            continue
        block = data[offset:offset + size]
        # Only seven-byte REX MOV/LEA RIP operands; results require independent
        # instruction/function-boundary validation, never treated as full xrefs.
        pattern = rb'[\xe8\xe9]....' if args.calls else rb'[\x48-\x4f][\x8b\x8d\x89][\x05\x0d\x15\x1d\x25\x2d\x35\x3d]....'
        for match in re.finditer(pattern, block, re.DOTALL):
            instruction = rva + match.start()
            target = instruction + len(match.group()) + struct.unpack_from('<i', match.group(), 1 if args.calls else 3)[0]
            if target in targets:
                refs.append({'candidate_site': hex(instruction), 'target': hex(target)})
                if len(refs) > 4096:
                    raise SystemExit('Reference bound exceeded')
    report = {'sha256': hashlib.sha256(data).hexdigest(), 'candidate_references': refs,
              'limitation': 'Byte-pattern candidates only; not a disassembler or complete xref index.'}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open('x', encoding='utf-8') as file:
        json.dump(report, file, indent=2); file.write('\n')
    print(json.dumps({'report': str(args.out), 'candidates': refs}))


if __name__ == '__main__':
    main()
