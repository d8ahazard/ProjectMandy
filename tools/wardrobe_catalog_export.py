"""Read-only registered wardrobe export. No native calls, requests or writes."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe.registry import collect
import appearance_live_probe as live


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--qualification', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--exe', type=Path, default=Path('D:/GTA6/game_scarlett_master.exe'))
    args = parser.parse_args()
    out = args.out.resolve()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in out.parents or out.exists():
        raise SystemExit('Output must be a NEW private cache directory')
    state = json.loads(args.state.read_text(encoding='utf-8-sig'))
    qualification = json.loads(args.qualification.read_text(encoding='utf-8-sig'))
    if (qualification.get('qualified') is not True or qualification.get('pid') != state['pid'] or
            str(qualification.get('creation_filetime')) != str(state['identity']['created']) or
            qualification.get('title_sha256') != live.TITLE_SHA256 or
            qualification.get('program') != '48391B87'):
        raise SystemExit('Qualified linked-program receipt must match PID and creation identity')
    size, tails = live.profile(args.exe)
    process = live.Process(state)
    try:
        reader = live.BudgetReader(process.read, 192 << 20, calls=300000)
        base = live.find_title(reader, process, args.state, size, tails)
        root_bytes = reader.read(base + live.LEAF_ROOT, 8)
        bucket = live.Bucket(reader, live.u64(root_bytes), 88)
        rows = collect(reader, bucket)
        if reader.read(base + live.LEAF_ROOT, 8) != root_bytes:
            raise live.Refusal('Leaf registry root changed')
        process.verify()
        evidence = dict(status='runtime_wardrobe_catalogue', schema=1, read_only=True,
            pid=process.pid, identity=state['identity'], title_sha256=live.TITLE_SHA256,
            registry_owner=0, registered_registry_complete=True, game_catalog_complete=False,
            bytes_read=reader.bytes_read, read_calls=reader.read_calls,
            limitation='Registered metadata only; unloaded content, physical fit, ownership and application are not established.')
    finally:
        process.close()
    # Keep each service input below its independent 16 MiB bounded read.
    shards = []
    for start in range(0, len(rows), 8000):
        report = dict(evidence, rows=rows[start:start + 8000])
        raw = json.dumps(report, separators=(',', ':')).encode()
        if len(raw) > 16 << 20:
            raise SystemExit('Metadata shard exceeds the service input bound')
        shards.append(raw)
    if len(shards) > 8:
        raise SystemExit('Metadata exceeds the eight-report service contract')
    out.mkdir(parents=True)
    paths = []
    for index, raw in enumerate(shards):
        path = out / f'catalog-{index}.private.json'
        path.write_bytes(raw); paths.append(str(path))
    manifest = dict(evidence, leaves=len(rows), variants=sum(len(r['state_keys']) for r in rows), catalog_inputs=paths)
    (out / 'manifest.private.json').write_text(json.dumps(manifest, indent=2))
    print(json.dumps(manifest))


if __name__ == '__main__':
    main()
