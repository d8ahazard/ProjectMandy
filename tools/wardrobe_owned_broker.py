"""Refresh owned wardrobe mappings for one exact private game session."""
from __future__ import annotations
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import uuid

from pm_runtime import PRIVATE, REPO, identity, read_json, sha256, write_json


@contextmanager
def context_lock(path):
    """Cross-process advisory lock; Windows releases it if a helper exits."""
    if os.name == 'nt':
        import msvcrt
        take = lambda stream: msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
        release = lambda stream: msvcrt.locking(stream.fileno(), msvcrt.LK_UNLCK, 1)
    else:
        import fcntl
        take = lambda stream: fcntl.flock(stream.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        release = lambda stream: fcntl.flock(stream.fileno(), fcntl.LOCK_UN)
    lock_path = Path(path).with_name(Path(path).name + '.lock')
    lock_path.parent.mkdir(parents=True, exist_ok=True)
    with lock_path.open('a+b') as stream:
        stream.seek(0, 2)
        if stream.tell() == 0: stream.write(b'\0'); stream.flush()
        deadline = time.monotonic() + 3
        while True:
            try:
                stream.seek(0); take(stream); break
            except OSError:
                if time.monotonic() >= deadline: raise TimeoutError('Wardrobe context writer is busy')
                time.sleep(.05)
        try:
            yield
        finally:
            stream.seek(0); release(stream)


def qualification_matches(value, state):
    return (value.get('qualified') is True and value.get('pid') == state['pid'] and
            str(value.get('creation_filetime')) == str(state['identity']['created']) and
            value.get('program') == '48391B87' and
            value.get('title_sha256') == 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993')


def merge_reports(context, paths, state, expected_save_sha):
    """Merge only current mappings, preserving the latest scene/owner settings."""
    if len(paths) != 2 or len(set(map(str, paths))) != 2:
        raise ValueError('Exactly two distinct owned mapping reports are required')
    inventories, reports = set(), []
    for path in paths:
        path = Path(path)
        if path.stat().st_size > 4 << 20: raise ValueError('Owned report exceeds its bound')
        report = read_json(path)
        candidate = report.get('status') == 'ownership_catalog_candidates'
        rows = report.get('runtime_catalog_candidates') if candidate else report.get('runtime_item_links')
        if (report.get('status') not in {'ownership_item_mapping', 'ownership_catalog_candidates'} or report.get('schema') != 1 or
                report.get('read_only') is not True or report.get('pid') != state['pid'] or
                report.get('identity') != state['identity'] or report.get('source_save_sha256') != expected_save_sha or
                report.get('title_sha256') != 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993' or
                not isinstance(rows, list) or len(rows) > 2048 or
                (candidate and report.get('projection') != 'experimental_same_key_catalog')):
            raise ValueError('Owned report does not belong to this process and checkpoint')
        inventory = report.get('inventory_id')
        if inventory not in {'0xc0000002', '0xc0000003'} or inventory in inventories:
            raise ValueError('Owned reports do not cover the two distinct player inventories')
        inventories.add(inventory); reports.append(report)
    previous = context.get('catalog_inputs', [])
    if not isinstance(previous, list) or len(previous) > 8:
        raise ValueError('Invalid base wardrobe context inputs')
    base = []
    for path in previous:
        # Old-session mappings must never survive beside the fresh pair. Other
        # frozen metadata retains its own provenance and is left untouched.
        old = read_json(path)
        if not isinstance(old, dict) or old.get('status') not in {'ownership_item_mapping', 'ownership_catalog_candidates'}: base.append(path)
    if len(base) > 6: raise ValueError('Owned refresh needs at most six base catalog reports')
    result = dict(context, catalog_inputs=base + [str(Path(p).resolve()) for p in paths])
    result['owned_refresh'] = {'pid': state['pid'], 'identity': state['identity'],
        'source_save_sha256': expected_save_sha, 'read_only': True}
    return result, reports


def publish_indexed_context(path, transform, state, alive=identity, indexer=None):
    """Build immutable indexes outside the short context publication lock.

    Readers retain the preceding valid generation while a potentially large
    replacement is built. A concurrent scene/source update forces a bounded
    retry rather than being overwritten by the older builder snapshot.
    """
    for _ in range(2):
        with context_lock(path):current=read_json(path)
        if alive(state['pid'])!=state['identity']:raise ValueError('Owned game exited or changed identity')
        merged=transform(current)
        if current.get('catalog_index_root'):
            if indexer is None:
                sys.path.insert(0,str(REPO/'python'))
                from projectmandy_wardrobe.index import prepare
                build=prepare
            else:build=indexer
            merged,_=build(merged,current['catalog_index_root'])
        with context_lock(path):
            if alive(state['pid'])!=state['identity']:raise ValueError('Owned process changed before publication')
            if read_json(path)!=current:continue
            write_json(path,merged)
            return merged
    raise ValueError('Wardrobe context changed during both index attempts; prior generation retained')


def install_reports(path, paths, state, save_input, expected_sha, alive=identity, indexer=None):
    reports=[]
    def merge(current):
        nonlocal reports
        if (Path(current.get('save_input','')).resolve()!=Path(save_input).resolve() or
                sha256(save_input)!=expected_sha):
            raise ValueError('Frozen wardrobe checkpoint changed while the exporter ran')
        merged,reports=merge_reports(current,paths,state,expected_sha)
        return merged
    publish_indexed_context(path,merge,state,alive,indexer)
    return reports


def export_once(state_path, qualified_path, save_input, out):
    command = [sys.executable, str(REPO/'tools/wardrobe_owned_export.py'), '--state', str(state_path),
               '--qualification', str(qualified_path), '--save', str(save_input), '--out', str(out)]
    state=read_json(state_path);exe=state.get('game_executable')
    if not exe:
        directory=state.get('native_environment',{}).get('VICTORY_GAME_DIR')
        if directory:exe=str(Path(directory)/'game_scarlett_master.exe')
    if not exe or not Path(exe).is_absolute():raise ValueError('Owned wardrobe export requires the session\'s explicit game executable')
    command.extend(['--exe',exe])
    # This helper owns the exporter handle and cancels it when the pinned game
    # ends, rather than leaving a subprocess behind after supervisor cleanup.
    from catalog_preparation import _run_export
    _run_export(command,dict(os.environ),timeout=90)
    manifest = read_json(Path(out)/'manifest.private.json')
    paths = manifest.get('catalog_inputs', [])
    if len(paths) != 2: raise ValueError('Owned exporter did not produce both inventory reports')
    if any(Path(path).resolve().parent != Path(out).resolve() for path in paths):
        raise ValueError('Owned exporter report escaped its new private output directory')
    counts = manifest.get('counts', {})
    if sum(c.get('owned', 0) for c in counts.values()) and not sum(c.get('mapped_registered_states', 0) + c.get('catalog_candidate_items', 0) for c in counts.values()):
        raise ValueError('Item/appearance metadata is not ready for any owned garment yet')
    return paths, manifest


def refresh(state_path, config_path, *, max_wait=1800, max_attempts=12, interval=15,
            alive=identity, sleeper=time.sleep, clock=time.monotonic, exporter=export_once):
    state_path, config_path = Path(state_path), Path(config_path)
    state = read_json(state_path); run = Path(state['run']).resolve()
    if config_path.resolve().parent != run or state_path.resolve().parent != run:
        raise ValueError('Refresh may update only its owned RUN-private context')
    qualified_path = Path(state['native_environment']['SHVI_HOME'])/'appearance_qualification.json'
    if run not in qualified_path.resolve().parents: raise ValueError('Qualification receipt is outside the owned run')
    started = clock(); attempts = 0; previous_signature = None; published = False
    status_path = run/'wardrobe-owned-status.json'
    write_json(status_path, {'status': 'waiting_qualification', 'read_only': True,
        'pid': state['pid'], 'identity': state['identity'], 'attempts': 0})
    while clock() - started < max_wait and attempts < max_attempts:
        if alive(state['pid']) != state['identity']:
            write_json(status_path, {'status': 'stopped', 'reason': 'Owned game exited or changed identity', 'attempts': attempts})
            return False
        try:
            qualified = read_json(qualified_path)
        except (OSError, ValueError):
            qualified = {}
        if not qualification_matches(qualified, state):
            sleeper(1); continue
        attempts += 1
        try:
            with context_lock(config_path): context = read_json(config_path)
            save = context.get('save_input')
            if not save: raise ValueError('Frozen save_input is missing from the run context')
            expected_sha = sha256(save)
            out = run/'wardrobe-owned'/f'attempt-{attempts:02d}-{uuid.uuid4().hex}'
            paths, manifest = exporter(state_path, qualified_path, save, out)
            reports = install_reports(config_path, paths, state, save, expected_sha, alive)
            published = True
            signature = json.dumps([r.get('runtime_catalog_candidates', r.get('runtime_item_links')) for r in reports], sort_keys=True)
            stable = previous_signature == signature
            write_json(status_path, {'status': 'updated', 'read_only': True, 'pid': state['pid'],
                'identity': state['identity'], 'attempts': attempts, 'stable_two_snapshots': stable,
                'counts': manifest.get('counts'), 'reports': list(map(str, paths))})
            if stable: return True
            previous_signature = signature
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            write_json(status_path, {'status': 'waiting_metadata', 'attempts': attempts, 'reason': str(error)[-500:]})
        sleeper(interval)
    write_json(status_path, {'status': 'updated_partial' if published else 'bounded_stop', 'attempts': attempts,
        'reason': 'Refresh reached its wait/attempt bound; no unverified mapping was published'})
    return published


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--config', type=Path, required=True)
    parser.add_argument('--wait-seconds', type=int, default=1800)
    args = parser.parse_args()
    run = args.state.resolve().parent
    private = PRIVATE.resolve()
    # The session supervisor deliberately sets PRIVATE to this exact owned
    # run. Equality is valid; refresh still verifies both context parents,
    # current PID/creation identity and the linked-program qualification.
    if (run != private and private not in run.parents) or not 1 <= args.wait_seconds <= 3600:
        raise SystemExit('An owned private run and bounded wait are required')
    return 0 if refresh(args.state, args.config, max_wait=args.wait_seconds) else 2


if __name__ == '__main__': raise SystemExit(main())
