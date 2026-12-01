"""Bounded static VM-case inspection, private interoperability research only."""
import argparse
import json
from pathlib import Path
import struct


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('exe', type=Path)
    ap.add_argument('--case', action='append', type=int, required=True)
    ap.add_argument('--out', type=Path, required=True)
    args = ap.parse_args()
    if len(args.case) > 16 or any(not 0 <= case < 530 for case in args.case):
        raise SystemExit('Bounded measured VM cases only')
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents:
        raise SystemExit('Private output required')
    from capstone import Cs, CS_ARCH_X86, CS_MODE_64
    data = args.exe.read_bytes()
    pe = struct.unpack_from('<I', data, 0x3c)[0]; opt = pe + 24
    sections = []
    for i in range(struct.unpack_from('<H', data, pe + 6)[0]):
        at = opt + struct.unpack_from('<H', data, pe + 20)[0] + i * 40
        _, rva, size, offset = struct.unpack_from('<IIII', data, at + 8)
        sections.append((rva, size, offset))
    def at(rva):
        for start, size, offset in sections:
            if start <= rva < start + size:
                return offset + rva - start
        raise ValueError('Not file backed')
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    rows = []
    for case in args.case:
        va = struct.unpack_from('<Q', data, at(0x6553900) + case * 8)[0]
        rva = va - 0x140000000
        if not 0x3de2550 <= rva < 0x3de9bab:
            raise ValueError('VM case target outside measured dispatcher')
        instructions = []
        for ins in md.disasm(data[at(rva):at(rva) + 256], va):
            instructions.append({'rva': hex(ins.address - 0x140000000), 'op': ins.mnemonic, 'args': ins.op_str})
            if ins.mnemonic in ('jmp', 'ret'):
                break
        rows.append({'case': case, 'rva': hex(rva), 'instructions': instructions})
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open('x', encoding='utf-8') as file:
        json.dump(rows, file, indent=2); file.write('\n')
    print(json.dumps({'report': str(args.out), 'cases': args.case}))


if __name__ == '__main__':
    main()
