"""Original bounded discovery of local Save Garage exports, never cloud state.

Only save payloads in documented export/cache directories are opened. Account,
broker, token and key files are neither parsed nor returned. Discovery grants no
installation authority; installation revalidates source, template and idle state.
"""
from __future__ import annotations

import datetime
import itertools
import json
import os
from pathlib import Path
import re
import time
import uuid

from .import_stage import ImportError, MAX_INPUT, _read, inspect_export, stage_import
from .install_stage import SCID, _idle, _path, _target, install_import

MAX_FILES = 4096
MAX_CANDIDATES = 64
MAX_TOTAL_BYTES = 128 << 20
SENSITIVE = re.compile(r'key|token|auth|credential|account|cookie|broker', re.I)


def _regular(path):
    """Do not traverse Windows junctions or symbolic-link ancestors."""
    for part in (path, *path.parents):
        if part.is_symlink():
            return False
        if part.exists() and getattr(part.lstat(), 'st_file_attributes', 0) & 0x400:
            return False
    return True


def local_roots(environ=None):
    env = os.environ if environ is None else environ
    roots = []
    local = env.get('LOCALAPPDATA')
    if local:
        base = Path(local) / 'SaveGarage'
        # Deliberately exclude xbox/keys.json and xbox-cloud/broker.
        roots += [(base / 'decrypted-edits', 5, 'SaveGarage decoded cache'),
                  (base / 'xbox-cloud' / 'downloads', 6, 'SaveGarage local downloads')]
    home = env.get('USERPROFILE')
    if home:
        roots.append((Path(home) / 'Downloads', 1, 'Downloads'))
    return roots


def _walk(roots, deadline, errors):
    count = 0
    for root, depth, origin in roots:
        root = Path(root).absolute()
        if not root.is_dir() or not _regular(root):
            continue
        pending = [(root, 0)]
        while pending:
            if time.monotonic() >= deadline:
                errors.append('Discovery reached its time limit; choose Browse for another file')
                return
            folder, level = pending.pop()
            try:
                with os.scandir(folder) as entries:
                    for entry in entries:
                        count += 1
                        if count > MAX_FILES:
                            errors.append('Discovery reached its directory-entry limit; choose Browse for another file')
                            return
                        if SENSITIVE.search(entry.name):
                            continue
                        path = Path(entry.path)
                        if not _regular(path):
                            continue
                        if entry.is_dir(follow_symlinks=False):
                            if level < depth:
                                pending.append((path, level + 1))
                        elif entry.is_file(follow_symlinks=False):
                            yield path, origin
            except OSError:
                errors.append('A local export folder could not be read: ' + str(folder))


def _profile_data(profile):
    if profile is None:
        return None
    path = _path(profile)
    value = json.loads(_read(path, 1 << 20))
    data = value.get('data') if isinstance(value, dict) else None
    if not isinstance(data, str) or not Path(data).is_absolute():
        raise ImportError('The launch profile must specify an absolute local data directory')
    return _path(data)


def discover_targets(profile):
    """Inspect only this profile's existing local story slots; do not create any."""
    data = _profile_data(profile)
    if data is None:
        return []
    saves = data / '7952987A' / 'saves'
    if not saves.is_dir() or not _regular(saves):
        return []
    results, visited = [], 0
    for account in saves.iterdir():
        visited += 1
        if visited > 256:
            raise ImportError('Too many local save accounts for bounded discovery')
        if not re.fullmatch(r'[0-9a-fA-F]{16}', account.name) or not _regular(account):
            continue
        directory = account / SCID
        if not directory.is_dir() or not _regular(directory):
            continue
        for container in directory.iterdir():
            visited += 1
            if visited > 512:
                raise ImportError('Too many local save containers for bounded discovery')
            if not re.fullmatch(r'SARC[0-9]{4}~[0-9a-f]{16}', container.name) or not _regular(container):
                continue
            versions = []
            for entry in container.iterdir():
                visited += 1
                if visited > 2048:
                    raise ImportError('Too many local save versions for bounded discovery')
                match = re.fullmatch(r'v([1-9][0-9]{0,15})', entry.name)
                if match:
                    versions.append((int(match[1]), entry))
            if not versions:
                continue
            try:
                version, _, _, _, identity = _target(max(versions)[1])
            except (OSError, ValueError):
                continue
            results.append(dict(path=str(version), slot=identity['slot'],
                                name=identity['slot'], account=identity['account'],
                                compatible=True, reason='Validated local plain story-slot template'))
            if len(results) >= MAX_CANDIDATES:
                return results
    return sorted(results, key=lambda row: (row['slot'], row['path']))


def discover(profile=None, *, source=None, roots=None, environ=None, seconds=10):
    """Return JSON-safe export candidates using bounded, read-only local I/O."""
    if not isinstance(seconds, (int, float)) or not 0 < seconds <= 30:
        raise ImportError('Discovery time limit must be between zero and thirty seconds')
    errors, results, seen = [], [], set()
    total = 0
    explicit = []
    if source is not None:
        chosen = _path(source)
        if not chosen.is_file():
            raise ImportError('Browse must select a regular local save file or export ZIP')
        explicit.append((chosen, 'Selected file'))
    for path, origin in itertools.chain(explicit, _walk(local_roots(environ) if roots is None else roots,
                                                        time.monotonic() + seconds, errors)):
        # JSON manifests, app state and metadata are not source save payloads.
        if path.suffix.lower() in ('.json', '.log', '.ini', '.exe', '.dll'):
            continue
        try:
            stat = path.stat()
            if not 4 <= stat.st_size <= MAX_INPUT:
                continue
            with path.open('rb') as stream:
                magic = stream.read(4)
            if magic not in (b'JSAV', b'ASAV', b'PK\x03\x04'):
                continue
            # Downloads ZIPs must be plausible explicit save exports, not all ZIPs.
            if magic == b'PK\x03\x04' and not re.search(r'save|garage|SARC|victory|xbox', path.name, re.I):
                continue
            if str(path).casefold() in seen:
                continue
            seen.add(str(path).casefold())
            total += stat.st_size
            if total > MAX_TOTAL_BYTES:
                errors.append('Discovery reached its save-byte limit; choose Browse for another file')
                break
            inspection = inspect_export(path)
            for save in inspection['saves']:
                encrypted = bool(save.get('flags', 0) & 0x180)
                hinted = path.name if re.fullmatch(r'SARC[0-9]{4}', path.name) else None
                results.append(dict(path=str(path), name=path.name,
                                    member=save['member'], origin=origin,
                                    mtime_ns=stat.st_mtime_ns,
                                    modified=datetime.datetime.fromtimestamp(stat.st_mtime, datetime.timezone.utc).isoformat(),
                                    bytes=stat.st_size, format=save['format'],
                                    encryption_state='encrypted' if encrypted else 'decoded',
                                    slot=save.get('slot'), source_slot_hint=hinted,
                                    slot_source='container' if save.get('slot') else None,
                                    target_scope='explicit_local_story_slot' if save['format'] == 'JSAV-v3' else 'same_container_slot',
                                    compatible=save['supported'], reason=save['reason']))
                if len(results) >= MAX_CANDIDATES:
                    break
            if len(results) >= MAX_CANDIDATES:
                errors.append('Discovery reached its candidate limit; choose Browse for another file')
                break
        except (OSError, ValueError) as error:
            # Only report files with a recognized save signature. No metadata is parsed.
            errors.append('Could not inspect ' + str(path) + ': ' + str(error))
    results.sort(key=lambda row: (not row['compatible'], -row['mtime_ns'], row['path']))
    targets = discover_targets(profile) if profile is not None else []
    return dict(ok=True, schema='ProjectMandy.SaveGarageDiscovery', version=1,
                candidates=results, targets=targets, notices=errors[:16],
                requires_local_template=True, live_save_modified=False,
                message=('Choose a decoded save and local destination slot. Import creates a backup before installing.'
                         if results else 'No local save export found. Export a decoded file in Save Garage, or choose Browse.'))


def import_selected(source, profile, target_version, output_root=None):
    """Explicit next-launch operation; no account access and no title termination."""
    _idle()
    data = _profile_data(profile)
    target = _path(target_version)
    if data not in target.parents:
        raise ImportError('Destination must belong to the selected launcher profile')
    available = discover_targets(profile)
    if str(target) not in {row['path'] for row in available}:
        raise ImportError('Choose an existing validated destination story slot from this profile')
    root = _path(output_root or data.parent / 'save-imports', False)
    if root == data or data in root.parents or root in data.parents:
        raise ImportError('Import staging and backups must stay separate from runtime data')
    if any(part.casefold() in ('saves', 'storage') for part in root.parts):
        raise ImportError('Import staging and backups must stay outside save/storage directories')
    job = root / uuid.uuid4().hex
    slot = next(row['slot'] for row in available if row['path'] == str(target))
    stage = stage_import(source, target, job / 'staged', slot)
    try:
        installed = install_import(job / 'staged', target, job / 'backup')
    except (OSError, ValueError) as error:
        raise ImportError('Save staged at ' + str(job / 'staged') + '; installation did not finish: ' + str(error)) from error
    return dict(ok=True, schema='ProjectMandy.SaveGarageImport', version=1,
                staged=stage, staging=str(job / 'staged'), installation=installed,
                backup=installed['backup'], installed_version=installed['installed_version'], target_slot=slot,
                runtime_qualified=False,
                message=f'Save installed with a verified backup. On next launch, open Load Game and select manual slot {slot}. Continue may load a newer autosave; gameplay reload remains unqualified.')
