"""Observe police, summarize a study or explicitly arm a private witnessed test."""
from __future__ import annotations

import argparse
import collections
import json
from pathlib import Path
import time
import uuid

import menu
from pm_runtime import private_output, read_json

SCENES = ('quiet', 'player-pursuit', 'attack-visible', 'attack-hidden', 'defend',
          'after-retreat', 'player-first', 'bystander-hit', 'airport-player',
          'airport-rival', 'airport-both', 'airport-race')
ACTION = 'tests.police.observe'


def verify_files(exe, bindings):
    """Check the installed build and licensed metadata without touching a process."""
    import mmap
    import native_binding_preparation as prep
    import qualify_features
    import sandbox_qualification

    contract = prep.collect_contracts()
    if prep.digest(exe) != contract['title_sha256']:
        raise ValueError('Unsupported installation')
    if prep.digest(bindings) != prep.LICENSED_TABLE_SHA256:
        raise ValueError('Expected the pinned full ScriptHook VI metadata')
    table = read_json(bindings)
    spans = qualify_features.POLICE_READS
    with exe.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
        image = prep.PE(data)
        if image.timestamp != contract['timestamp']:
            raise ValueError('Unsupported build timestamp')
        names = sandbox_qualification.verify(image, 0, table, spans)
        checked = 0
        for name, rva, cells, _, _ in spans:
            if cells is None:
                continue
            row = table['natives'][name]
            if row.get('deny') or prep.handler_id(image.handler(rva)) != int(row['id'], 0):
                raise ValueError('Handler unavailable or changed: ' + name)
            checked += 1
    if prep.digest(exe) != contract['title_sha256'] or prep.digest(bindings) != prep.LICENSED_TABLE_SHA256:
        raise ValueError('Inputs changed during inspection')
    return dict(build=image.timestamp, verified_spans=len(names), verified_bytes=sum(s[3] for s in spans),
                verified_handlers=checked, live=False, gameplay_verified=False)


def validate(sample):
    if not isinstance(sample, dict) or sample.get('schema') != 1:
        raise ValueError('No study snapshot returned')
    actors = sample.get('actors')
    if (type(sample.get('tick_ms')) is not int or sample['tick_ms'] < 0
            or type(sample.get('wanted')) is not int or not 0 <= sample['wanted'] <= 6
            or type(sample.get('partial')) is not bool
            or not isinstance(actors, list) or not 1 <= len(actors) <= 9):
        raise ValueError('Invalid sample header')
    ids = {row['id'] for row in actors}
    if len(ids) != len(actors) or actors[0]['id'] != sample.get('player'):
        raise ValueError('Ambiguous actor identity')
    for row in actors:
        if (not isinstance(row['id'], str) or not isinstance(row['model'], str)
                or type(row['incident_raw']) is not int
                or type(row['pursuers_raw']) is not int or not 0 <= row['pursuers_raw'] <= 255
                or any(type(row[k]) is not bool for k in ('mission', 'shooting_signal', 'awareness_signal'))
                or not isinstance(row['aim_candidates'], list)
                or not set(row['aim_candidates']) <= ids - {row['id']}):
            raise ValueError('Invalid actor observation')
    return sample


def heat_context(raw):
    """Last explicit scan. Its level is neither a suspect ID nor proof of a clear HUD."""
    if not isinstance(raw, dict) or raw.get("scanning") is not False:
        return None
    level, serial = raw.get("level"), raw.get("serial")
    if type(level) is not int or not 0 <= level <= 6 or not isinstance(serial, str):
        return None
    if not serial.isdecimal() or len(serial) > 20 or not int(serial) or raw.get("outcome") not in (1, 2, 3, 4, 7):
        return None
    return dict(serial=serial, level=level or None, outcome=raw["outcome"])


def capture(state, scene, path, count, interval):
    env = state.get('native_environment') or {}
    if (env.get('PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE') != '1'
            or env.get('PROJECTMANDY_PUBLIC_RELEASE') == '1' or state.get('mode') != 'play'):
        raise ValueError('Requires a private diagnostic play qualification state')
    if scene not in SCENES or not 1 <= count <= 240 or not 0.25 <= interval <= 5:
        raise ValueError('Unknown scene or sample count/interval outside bounds')
    path = private_output(path, must_be_new=True)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('x', encoding='utf-8') as stream:
        def save(row):
            stream.write(json.dumps(row, allow_nan=False, separators=(',', ':')) + '\n')
            stream.flush()

        save(dict(version=1, scene=scene, pid=state['pid'], created=str(state['identity']['created']),
                  planned=count, interval_s=interval))
        for index in range(count):
            if index:
                time.sleep(interval)
            request_id = uuid.uuid4().hex
            try:
                reply = menu.call(state, 'activate', ACTION, timeout=3, request_id=request_id)
                if (reply.get('id') != request_id or reply.get('ok') is not True
                        or reply.get('pending') or reply.get('completed') is not True):
                    raise ValueError('Observation refused or unfinished: ' + str(reply.get('message')))
                observation = validate(reply['result']['police_observation'])
                save(dict(request=request_id, sample=observation,
                          last_heat_scan=heat_context(reply["result"].get("police_heat"))))
            except (OSError, ValueError, TypeError, KeyError) as error:
                save(dict(request=request_id, error=str(error)))
                raise


def contact_edges(samples):
    """Correlate new pair signals with a target. Never infer a crime or command an officer."""
    edges = []
    prev = {}
    for sample in samples:
        if sample is None:
            prev = {}
            continue
        pid, now = sample['player'], sample['tick_ms']
        player = sample['actors'][0]
        active = {}
        for actor in sample['actors'][1:]:
            key = (pid, player['model'], actor['id'], actor['model'])
            active[key] = now, actor, player
            if key not in prev:
                continue
            then, old, old_player = prev[key]
            if not 0 < now - then <= 1250:
                continue
            for field, reverse, source, last, dest in (
                    ('damage_to_player', 'damage_from_player', actor, old, pid),
                    ('damage_from_player', 'damage_to_player', player, old_player, actor['id'])):
                if (old.get(field) is False and actor.get(field) is True
                        and old.get(reverse) is False and actor.get(reverse) is False
                        and dest in (source.get('melee_target'), last.get('melee_target'))):
                    edges.append(dict(tick_ms=now, source=source['id'], target=dest))
        prev = active
    return edges


def report(path, officer=None, suspect=None):
    """An operator labels roles from video. Never assign them from a model or a flag."""
    if path.stat().st_size > 8 << 20:
        raise ValueError('Study exceeds size bound')
    with path.open(encoding='utf-8') as stream:
        header = json.loads(stream.readline())
        if (header.get('version') != 1 or header.get('scene') not in SCENES
                or not 1 <= header['planned'] <= 240):
            raise ValueError('Invalid study header')
        rows = [json.loads(line) for line in stream]
    if len(rows) > header['planned'] or len({r['request'] for r in rows}) != len(rows):
        raise ValueError('Duplicate request or extra sample')
    if bool(officer) != bool(suspect) or (officer and officer == suspect):
        raise ValueError('Choose both distinct visual identities or neither')
    summaries = {}
    wanted, errors, heat = [], [], []
    prior, player = -1, None
    pair_counts = collections.Counter()
    pair_run = longest = 0
    partial = 0
    for record in rows:
        if 'error' in record:
            errors.append(record['error'])
            pair_run = 0
            continue
        sample = validate(record['sample'])
        tick = sample['tick_ms']
        if tick <= prior or (player and player != sample['player']):
            raise ValueError('Stale sample or changed player. Start a fresh study')
        prior, player = tick, sample['player']
        partial += sample['partial']
        scan = record.get("last_heat_scan")
        if scan and (not heat or heat[-1]["last_scan"] != scan):
            heat.append(dict(tick_ms=tick, last_scan=scan))
        if not wanted or wanted[-1]['value'] != sample['wanted']:
            wanted.append(dict(tick_ms=tick, value=sample['wanted']))
        actors = {actor['id']: actor for actor in sample['actors']}
        for key, actor in actors.items():
            summary = summaries.setdefault(key, dict(model=actor['model'], first_ms=tick,
                first_position=actor['xyz'], samples=0, shooting=0, awareness=0,
                driver=0, mission=0, incidents=[], pursuit_counts=[], aim_hits=collections.Counter()))
            if summary['model'] != actor['model']:
                raise ValueError('Actor model changed during study')
            summary['samples'] += 1
            summary['shooting'] += actor['shooting_signal']
            summary['awareness'] += actor['awareness_signal']
            summary['mission'] += actor['mission']
            summary['driver'] += (actor.get('vehicle') or {}).get('driver') == key
            summary['aim_hits'].update(actor['aim_candidates'])
            for dest, field in [('incidents','incident_raw'), ('pursuit_counts','pursuers_raw')]:
                if actor[field] not in summary[dest]:
                    summary[dest].append(actor[field])
        if officer and officer in actors and suspect in actors:
            targets = actors[officer]['aim_candidates']
            hit = suspect in targets
            pair_counts['both_present'] += 1
            pair_counts['aim_at_suspect'] += hit
            pair_counts['aim_at_player'] += player in targets
            pair_counts['suspect_shooting'] += actors[suspect]['shooting_signal']
            pair_run = pair_run + 1 if hit else 0
            longest = max(longest, pair_run)
        else:
            pair_run = 0
    if officer and (officer == player or officer not in summaries or suspect not in summaries):
        raise ValueError('Visual role missing or player labeled as officer')
    return dict(study=header, samples=len(rows)-len(errors), partial_samples=partial,
                complete=len(rows)==header['planned'] and not errors, errors=errors, player=player,
                wanted=wanted, heat_history=heat, actors=summaries,
                melee_damage_edges=contact_edges(row.get('sample') for row in rows),
                labeled_pair=dict(officer=officer, suspect=suspect, longest_consecutive_aim=longest,
                                  **pair_counts) if officer else None,
                limits='Signals only. No inference of officer role, guilt, witnessing, dispatch or pursuit.')


def witness(state, officer, suspect):
    env = state.get('native_environment') or {}
    if (env.get('PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE') != '1'
            or env.get('PROJECTMANDY_PUBLIC_RELEASE') == '1' or state.get('mode') != 'play'):
        raise ValueError('Requires private diagnostic play')
    if officer == suspect:
        raise ValueError('Roles must be distinct')
    result = menu.call(state, 'activate', ACTION, timeout=3)
    if not result.get('ok') or not result.get('completed'):
        raise ValueError('No fresh observation')
    observed = validate(result['result']['police_observation'])
    available = {a['id'] for a in observed['actors'] if a['id'] != observed['player']}
    if not {officer, suspect} <= available:
        raise ValueError('Witnessed pair missing from fresh observation')
    return menu.call(state, 'activate', f'tests.police.witness.{officer}.{suspect}', timeout=3)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    files = commands.add_parser('verify-files')
    files.add_argument('--exe', type=Path, required=True)
    files.add_argument('--bindings', type=Path, required=True)
    take = commands.add_parser('capture')
    take.add_argument('--state', type=Path, required=True)
    take.add_argument('--scene', choices=SCENES, required=True)
    take.add_argument('--out', type=Path, required=True)
    take.add_argument('--count', type=int, default=30)
    take.add_argument('--interval', type=float, default=.25)
    show = commands.add_parser('report')
    show.add_argument('path', type=Path)
    show.add_argument('--officer')
    show.add_argument('--suspect')
    test = commands.add_parser('witness', help='Allow one private directed combat task against a witnessed shooter')
    test.add_argument('--state', type=Path, required=True)
    test.add_argument('--officer', required=True)
    test.add_argument('--suspect', required=True)
    test.add_argument('--confirmed-visible-civilian-threat', action='store_true', required=True)
    probe = commands.add_parser('incident', help='Request one test incident for an ambient NPC in a disposable private session')
    probe.add_argument('--state', type=Path, required=True)
    probe.add_argument('--subject', required=True)
    args = parser.parse_args()
    try:
        if args.command == 'verify-files':
            print(json.dumps(verify_files(args.exe, args.bindings), indent=2))
        elif args.command == 'incident':
            state = read_json(args.state)
            env = state.get('native_environment') or {}
            if (state.get('mode') != 'play' or env.get('PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE') != '1'
                    or env.get('PROJECTMANDY_PUBLIC_RELEASE') == '1'):
                raise ValueError('Requires private diagnostic play')
            result = menu.call(state, 'activate', ACTION, timeout=3)
            if not result.get('ok') or not result.get('completed'):
                raise ValueError('No fresh observation')
            observed = validate(result['result']['police_observation'])
            if args.subject not in {a['id'] for a in observed['actors'][1:]}:
                raise ValueError('Subject missing from observation')
            time.sleep(.3)
            reply = menu.call(state, 'activate', 'tests.police.incident.' + args.subject, timeout=3)
            print(reply.get('message'))
            if not reply.get('ok'):
                parser.error('Inspect status before continuing')
        elif args.command == 'witness':
            result = witness(read_json(args.state), args.officer, args.suspect)
            print(result.get('message'))
            if result.get('ok') is not True:
                parser.error('Witness refused')
        elif args.command == 'capture':
            capture(read_json(args.state), args.scene, args.out, args.count, args.interval)
            print(args.out)
        else:
            print(json.dumps(report(args.path, args.officer, args.suspect), indent=2))
    except (OSError, KeyError, TypeError, ValueError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
