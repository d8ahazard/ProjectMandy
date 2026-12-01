"""Bounded static call-path candidates from an external native table to selected RVAs.

Byte-pattern edges are research candidates, never evidence of callable semantics.
The output contains private game-derived metadata and must stay in the cache.
"""
import argparse
import bisect
import collections
import hashlib
import json
from pathlib import Path
import re
import struct


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('exe', type=Path)
    ap.add_argument('--db', type=Path, required=True)
    ap.add_argument('--target', action='append', type=lambda text: int(text, 0), required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--depth', type=int, default=3)
    args = ap.parse_args()
    if not 1 <= args.depth <= 5 or len(args.target) > 16:
        raise SystemExit('Depth1..5, at most16 targets')
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents:
        raise SystemExit('Private output required')
    data = args.exe.read_bytes()
    pe = struct.unpack_from('<I', data, 0x3c)[0]; opt = pe + 24
    sections = []
    for i in range(struct.unpack_from('<H', data, pe + 6)[0]):
        at = opt + struct.unpack_from('<H', data, pe + 20)[0] + i * 40
        _, rva, size, offset = struct.unpack_from('<IIII', data, at + 8)
        flags = struct.unpack_from('<I', data, at + 36)[0]
        sections.append((rva, size, offset, flags))
    def file_offset(rva):
        for start, size, offset, _ in sections:
            if start <= rva < start + size:
                return offset + rva - start
        raise ValueError('RVA is not file backed')
    er, size = struct.unpack_from('<II', data, opt + 112 + 3 * 8)
    pdata = file_offset(er)
    functions = sorted(struct.unpack_from('<III', data, pdata + i)[:2] for i in range(0, size, 12))
    starts = [f[0] for f in functions]
    starts_set = set(starts) | set(args.target)
    reverse = collections.defaultdict(list)
    edges = 0
    for rva, size, offset, flags in sections:
        if not flags & 0x20000000:
            continue
        block = data[offset:offset + size]
        for match in re.finditer(rb'[\xe8\xe9]....', block, re.DOTALL):
            site = rva + match.start()
            target = site + 5 + struct.unpack_from('<i', match.group(), 1)[0]
            if target not in starts_set:
                continue
            index = bisect.bisect_right(starts, site) - 1
            if index >= 0 and site + 5 <= functions[index][1]:
                reverse[target].append((functions[index][0], site))
                edges += 1
                if edges > 2000000:
                    raise SystemExit('Static edge bound exceeded')
    db = json.loads(args.db.read_text(encoding='utf-8-sig'))
    natives = {int(v['vi']['rva'], 0): {'namespace': ns, 'hash': key, 'name': v['name'],
                    'params': v['params'], 'return': v['return_type']}
               for ns, group in db.items() for key, v in group.items() if v.get('vi', {}).get('rva')}
    queue = collections.deque((target, []) for target in args.target)
    visited, results = set(), []
    while queue:
        target, path = queue.popleft()
        if target in visited:
            continue
        visited.add(target)
        if len(visited) > 10000:
            raise SystemExit('Traversal bound exceeded')
        if target in natives:
            results.append(dict(natives[target], wrapper=hex(target), path=path))
        if len(path) < args.depth:
            for caller, site in reverse.get(target, []):
                queue.append((caller, [{'function': hex(caller), 'candidate_callsite': hex(site), 'target': hex(target)}] + path))
    report = {'sha256': hashlib.sha256(data).hexdigest(), 'depth': args.depth,
              'candidate_paths': results, 'edge_count': edges,
              'limitation': 'Raw E8/E9 candidates. Validate every complete path using instruction boundaries before inferring semantics.'}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open('x', encoding='utf-8') as file:
        json.dump(report, file, indent=2); file.write('\n')
    print(json.dumps({'report': str(args.out), 'paths': len(results), 'edges': edges}))


if __name__ == '__main__':
    main()
