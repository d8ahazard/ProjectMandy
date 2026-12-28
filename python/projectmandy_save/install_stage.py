"""Explicit, backed-up installation of one staged story slot for the next launch."""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import shutil
import sys
import uuid

from . import codec
from .import_stage import ImportError, REPO, _container_name, _manifest, _read, _story_blobs

VERSION = re.compile(r'v([1-9][0-9]{0,15})\Z')
SCID = '00000000-0000-0000-0000-00007952987a'
MAX_BACKUP = 256 << 20
MAX_FILES = 4096


def _active_titles():
    if os.name != 'nt':
        raise ImportError('Save installation requires the Windows runtime process guard')
    tools = str(REPO / 'tools')
    if tools not in sys.path:
        sys.path.insert(0, tools)
    from pm_runtime import active_titles
    return active_titles()


def _idle():
    if _active_titles():
        raise ImportError('Close every running game/preloader before installing or rolling back a save')


def _path(value, existing=True):
    path = Path(value).absolute()
    for part in (path, *path.parents):
        if part.is_symlink() or (part.exists() and getattr(part.lstat(), 'st_file_attributes', 0) & 0x400):
            raise ImportError('Save installation does not follow links or reparse points')
    return path.resolve(strict=existing)


def _target(value):
    version = _path(value)
    if not version.is_dir() or not VERSION.fullmatch(version.name):
        raise ImportError('Select the exact current local story-slot vN directory')
    container = version.parent
    scid, account, saves, title = container.parent, container.parent.parent, container.parent.parent.parent, container.parent.parent.parent.parent
    if (scid.name.lower() != SCID or not re.fullmatch(r'[0-9a-fA-F]{16}', account.name)
            or saves.name.lower() != 'saves' or title.name.upper() != '7952987A'):
        raise ImportError('Target is not the supported local LARP title/account/container layout')
    if REPO == version or REPO in version.parents:
        raise ImportError('Save installation target may not be inside source')
    names = _story_blobs(_manifest(_read(version / 'manifest', 65536)))
    if container.name != _container_name(names[0]):
        raise ImportError('Target container directory and exact story-slot identity differ')
    if names[2:] != ['Save Game Data', 'Save Game Header']:
        raise ImportError('Only the reviewed two-blob local story-slot layout is supported')
    decoded = codec.read_save(version)
    if not decoded.header or decoded.header['slot'] != names[0]:
        raise ImportError('Target must be a validated local plain story-slot template')
    current, highest = _current(container, names[0])
    if current != version:
        raise ImportError('Selected target is not the current complete local story-slot version')
    return version, container, decoded, highest, {'title': title.name.upper(), 'account': account.name, 'scid': scid.name, 'slot': names[0]}


def _current(container, slot, ignore_pending=None):
    entries = list(container.iterdir())
    if len(entries) > 256:
        raise ImportError('Story container has too many entries for a bounded installation')
    versions, highest = [], 0
    for entry in entries:
        if entry.name.endswith('.new'):
            if entry == ignore_pending:
                continue
            raise ImportError('Story container has an unfinished update; do not race runtime recovery')
        match = VERSION.fullmatch(entry.name)
        if match:
            _path(entry)
            number = int(match[1])
            highest = max(highest, number)
            if entry.is_dir():
                versions.append((number, entry))
    for _, entry in sorted(versions, reverse=True):
        try:
            names = _manifest(_read(entry / 'manifest', 65536))
            if names[0] != slot or any(not (entry / str(i)).is_file() for i in range(len(names) - 2)):
                continue
            return entry, highest
        except (OSError, ValueError):
            continue
    raise ImportError('No complete current story version was found')


def _snapshot(folder):
    result, total, entries = {}, 0, 0
    for base, dirs, files in os.walk(folder, followlinks=False):
        entries += len(dirs) + len(files)
        if entries > MAX_FILES:
            raise ImportError('Story-container backup exceeds its entry budget')
        for name in dirs:
            _path(Path(base) / name)
        for name in files:
            path = _path(Path(base) / name)
            raw = _read(path, 128 << 20)
            total += len(raw)
            if total > MAX_BACKUP:
                raise ImportError('Story-container backup exceeds its byte budget')
            result[path.relative_to(folder).as_posix()] = raw
    if not result:
        raise ImportError('Story-container backup is empty')
    return result


def _hashes(files):
    return {name: codec.digest(raw) for name, raw in files.items()}


def _directories(folder):
    result = []
    for base, dirs, _ in os.walk(folder, followlinks=False):
        for name in dirs:
            path = _path(Path(base) / name)
            result.append(path.relative_to(folder).as_posix())
            if len(result) > MAX_FILES:
                raise ImportError('Story backup directory count exceeds its bound')
    return sorted(result)


def _write(path, raw):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('xb') as stream:
        stream.write(raw)
        stream.flush()
        os.fsync(stream.fileno())


def _json(path, value):
    pending = path.with_name(path.name + '.part-' + uuid.uuid4().hex)
    try:
        _write(pending, (json.dumps(value, indent=2) + '\n').encode())
        os.replace(pending, path)
    finally:
        pending.unlink(missing_ok=True)


def _publish(container, highest, files, expected_version, expected_files, slot):
    number = highest + 1
    if number > 9999999999999999:
        raise ImportError('Story version number exceeds the supported bound')
    pending, final = container / f'v{number}.new', container / f'v{number}'
    if pending.exists() or final.exists():
        raise ImportError('The new local version already exists; no overwrite performed')
    pending.mkdir()
    try:
        for name, raw in files.items():
            _write(pending / name, raw)
        codec.read_save(pending)
        if _hashes(_snapshot(pending)) != _hashes(files):
            raise ImportError('New local version failed disk readback')
        _idle()
        if (_current(container, slot, ignore_pending=pending) != (expected_version, highest)
                or _hashes(_snapshot(expected_version)) != expected_files):
            raise ImportError('Current local version changed before publication; nothing replaced')
        pending.rename(final)
        return final
    finally:
        if pending.exists():
            # Only this invocation's uncommitted directory is removed.
            if (_path(pending) != container / f'v{number}.new'
                    or pending.resolve().parent != container.resolve()):
                raise ImportError('Unsafe cleanup path refused')
            shutil.rmtree(pending)


def install_import(staging, target_version, backup):
    """Install exactly one prepared slot as a new version, preserving originals."""
    _idle()
    stage = _path(staging)
    receipt = json.loads(_read(stage / 'import-receipt.json', 65536))
    if receipt.get('schema') != 'ProjectMandy.SaveImportStaging' or receipt.get('version') != 1:
        raise ImportError('Staged import receipt schema/version is unsupported')
    version, container, original, highest, identity = _target(target_version)
    prepared = _path(stage / 'container')
    if Path(receipt.get('container', '')).resolve() != prepared:
        raise ImportError('Staged receipt container path differs from the selected staging directory')
    files = _snapshot(prepared)
    if set(files) != {'0', '1', 'manifest'} or _hashes(files) != receipt.get('files'):
        raise ImportError('Staged import files differ from their recorded SHA256 values')
    decoded = codec.read_save(prepared)
    if (not decoded.header or decoded.header['slot'] != identity['slot'] or receipt.get('slot') != identity['slot']
            or codec.digest(decoded.document.raw) != receipt.get('body_sha256')
            or codec.digest(original.raw) != receipt.get('template_sha256')
            or decoded.manifest != original.manifest):
        raise ImportError('Staged payload, current template or destination slot identity differs')
    backup = _path(backup, False)
    if backup.exists() or backup == REPO or REPO in backup.parents or container == backup or container in backup.parents:
        raise ImportError('Choose a NEW backup directory outside source and the destination container')
    if any(part.casefold() in ('saves', 'storage') for part in backup.parts):
        raise ImportError('Backup must be outside runtime saves/storage')
    before = _snapshot(container)
    directories = _directories(container)
    backup.parent.mkdir(parents=True, exist_ok=True)
    backup.mkdir()
    for name in directories:
        (backup / 'container' / name).mkdir(parents=True, exist_ok=True)
    for name, raw in before.items():
        _write(backup / 'container' / name, raw)
    if (_hashes(_snapshot(backup / 'container')) != _hashes(before)
            or _directories(backup / 'container') != directories):
        raise ImportError('Backup readback failed; destination was not changed')
    journal = {'schema': 'ProjectMandy.SaveImportInstallation', 'version': 1, 'state': 'backed-up',
               'identity': identity, 'target_container': str(container), 'previous_version': str(version),
               'installed_version': str(container / f'v{highest + 1}'), 'backup': str(backup),
               'backup_files': _hashes(before), 'backup_directories': directories,
               'installed_files': _hashes(files),
               'body_sha256': receipt['body_sha256'], 'runtime_qualified': False,
               'requires_reload_validation': True, 'other_containers_modified': False}
    _json(backup / 'installation-receipt.json', journal)
    if (_hashes(_snapshot(container)) != _hashes(before) or _directories(container) != directories
            or _current(container, identity['slot']) != (version, highest)):
        raise ImportError('Destination changed after backup; nothing installed')
    _idle()
    original_files = {name[len(version.name) + 1:]: raw for name, raw in before.items() if name.startswith(version.name + '/')}
    final = _publish(container, highest, files, version, _hashes(original_files), identity['slot'])
    journal.update(state='installed', installed_version=str(final))
    try:
        _json(backup / 'installation-receipt.json', journal)
    except OSError as error:
        raise ImportError(f'Save committed at {final}, but the final receipt update failed. '
                          f'Keep the backup/journal at {backup}; do not repeat the installation.') from error
    return journal


def rollback_import(backup, target_version):
    """Restore the original slot through a new version; refuse later user progress."""
    _idle()
    backup = _path(backup)
    journal = json.loads(_read(backup / 'installation-receipt.json', 1 << 20))
    if journal.get('schema') != 'ProjectMandy.SaveImportInstallation' or journal.get('version') != 1 or journal.get('state') not in ('backed-up', 'installed'):
        raise ImportError('Backup is not a pending/completed save import installation')
    version, container, _, highest, identity = _target(target_version)
    if (identity != journal.get('identity') or str(container) != journal.get('target_container')
            or str(version) != journal.get('installed_version') or str(backup) != journal.get('backup')):
        raise ImportError('Rollback belongs to a different account, container or installed version')
    installed = _snapshot(version)
    if _hashes(installed) != journal.get('installed_files'):
        raise ImportError('Imported version changed; rollback will not overwrite later progress')
    saved = _snapshot(backup / 'container')
    if (_hashes(saved) != journal.get('backup_files')
            or _directories(backup / 'container') != journal.get('backup_directories')):
        raise ImportError('Backup files differ from their recorded SHA256 values')
    previous = Path(journal.get('previous_version', ''))
    if previous.parent != container or not VERSION.fullmatch(previous.name):
        raise ImportError('Original backup version identity is invalid')
    files = {name: saved[previous.name + '/' + name] for name in ('0', '1', 'manifest')}
    if _manifest(files['manifest'])[0] != identity['slot']:
        raise ImportError('Backup slot differs from the selected destination')
    _idle()
    final = _publish(container, highest, files, version, journal['installed_files'], identity['slot'])
    journal.update(state='rolled-back', rollback_version=str(final), runtime_qualified=False)
    try:
        _json(backup / 'installation-receipt.json', journal)
    except OSError as error:
        raise ImportError(f'Rollback committed at {final}, but the receipt update failed. '
                          f'Keep the backup at {backup}; do not repeat rollback.') from error
    return journal
