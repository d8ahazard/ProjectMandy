"""Read-only registered wardrobe export. No native calls, requests or writes."""
import argparse
from collections import Counter
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe.registry import collect
from projectmandy_catalog.pedtype import collect_policy
import appearance_live_probe as live
from pm_runtime import private_output


def coverage(rows,allow_partial):
    unresolved=sum(not row.get('metadata_complete',False) or not row.get('ancestry_complete',False) or not row.get('record_snapshot_verified',False)for row in rows)
    errors=Counter(error.get('reason','unspecified')for row in rows for error in row.get('metadata_errors',[]))
    return dict(registered_registry_complete=not allow_partial and unresolved==0,
        snapshot_mode='per-record-runtime'if allow_partial else'strict-generation',
        rows_discovered=len(rows),rows_verified=sum(row.get('record_snapshot_verified')is True for row in rows),
        rows_unresolved=unresolved,metadata_error_occurrences=dict(sorted(errors.items())))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--qualification', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--allow-partial',action='store_true',help='Dedicated runtime metadata only: account changed rows without claiming a complete generation. Preparation stays strict by default.')
    args = parser.parse_args()
    try:out=private_output(args.out,must_be_new=True)
    except ValueError as error:raise SystemExit(str(error)) from None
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
        reader = live.BudgetReader(process.read, 192 << 20, calls=600000 if args.allow_partial else 300000)
        base = live.find_title(reader, process, args.state, size, tails)
        root_bytes = reader.read(base + live.LEAF_ROOT, 8)
        bucket = live.Bucket(reader, live.u64(root_bytes), 88)
        policy=dict(collect_policy(reader,base),title_sha256=live.TITLE_SHA256)
        rows = collect(reader, bucket,pedtype_policy=policy,allow_partial=args.allow_partial)
        if collect_policy(reader,base)!={k:v for k,v in policy.items()if k!='title_sha256'}:
            raise live.Refusal('Pedtype property policy changed during registered export')
        if reader.read(base + live.LEAF_ROOT, 8) != root_bytes:
            raise live.Refusal('Leaf registry root changed')
        process.verify()
        evidence = dict(status='runtime_wardrobe_catalogue', schema=1, read_only=True,
            pid=process.pid, identity=state['identity'], title_sha256=live.TITLE_SHA256,
            registry_owner=0, game_catalog_complete=False,**coverage(rows,args.allow_partial),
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
