"""Find LARP-family save profiles on this PC and copy one into ProjectMandy.

LARP, VODKA, Darner, VIctory/FoxHound and earlier ProjectMandy builds all keep a
profile folder <data>/7952987A holding saves/ and storage/. Discovery is bounded
and read-only. Import copies (never moves) both folders as whole units: LARP
opens the highest complete numbered slot version and prunes older ones, so slot
folders are never merged. Existing destination folders move to a timestamped
backup first; rollback restores such a backup. Save Garage exports are listed
but need the separate template-slot import (tools/savegarage_import.py).
"""
from __future__ import annotations

import argparse
import collections
import datetime
import errno
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import sys
import time
import uuid

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
TITLE = '7952987A'
MAX_PROFILE_FILES = 50000
MAX_PROFILE_BYTES = 4 << 30
MAX_SOURCES = 64
MAX_SCAN_ENTRIES = 250000
MAX_SESSIONS = 128
DISABLED = 'auto-import-disabled.json'
SLOT = re.compile(r'SARC[0-9]{4}', re.I)
FORKS = re.compile(r'larp|vodka|darner|victory|foxhound|americas', re.I)
EXECUTABLES = {'larp.exe': 'larp', 'vodka.exe': 'vodka', 'darner.exe': 'darner',
               'projectmandy.exe': 'projectmandy', 'projectmandy_launcher.exe': 'projectmandy',
               'projectmandylauncher.exe': 'projectmandy'}
SKIP = frozenset(('windows', 'programdata', 'appdata', 'node_modules', '__pycache__', 'site-packages',
                  'winsxs', 'recovery', 'perflogs', 'msocache', 'config.msi', 'windowsapps',
                  'system volume information', 'saves', 'storage', 'cache', 'runtime-cache'))
# Searched separately: user folders and Program Files have their own depth limits.
DRIVE_SKIP = frozenset(('users', 'program files', 'program files (x86)'))
LABELS = {'larp': 'LARP', 'vodka': 'VODKA', 'darner': 'Darner', 'victory': 'VIctory / FoxHound',
          'projectmandy': 'Earlier ProjectMandy', 'savegarage': 'Save Garage export',
          'unknown': 'Other LARP-family runtime'}


class SaveSourceError(ValueError):
    pass


def _linked(path):
    """Symbolic links and junctions are reported, never traversed or copied."""
    try:
        info = os.lstat(path)
    except OSError:
        return True
    return stat.S_ISLNK(info.st_mode) or bool(getattr(info, 'st_file_attributes', 0) & 0x400)


def _entry_linked(entry):
    try:
        info = entry.stat(follow_symlinks=False)
    except OSError:
        return True
    return entry.is_symlink() or bool(getattr(info, 'st_file_attributes', 0) & 0x400)


def _plain_dir(path):
    try:
        return Path(path).is_dir() and not _linked(path)
    except OSError:
        return False


def _key(path):
    try:
        return os.path.normcase(os.path.realpath(path))
    except (OSError, ValueError):
        return os.path.normcase(os.path.abspath(path))


def _within(child, parent):
    return child == parent or child.startswith(parent.rstrip('\\/') + os.sep)


def _iso(ns):
    return datetime.datetime.fromtimestamp(ns / 1e9, datetime.timezone.utc).isoformat(timespec='seconds') if ns else None


def _stamp():
    return datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')


def _write(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + '.' + uuid.uuid4().hex[:8] + '.tmp')
    temporary.write_text(json.dumps(value, indent=2) + '\n', encoding='utf-8')
    os.replace(temporary, path)


def classify(path, default='unknown'):
    # A LARP install may sit under a ProjectMandy backups folder.
    # The nearest recognizable folder identifies the runtime.
    for part in reversed(str(path).replace('\\', '/').casefold().split('/')):
        for kind, words in (('vodka', ('vodka',)), ('darner', ('darner',)), ('victory', ('victory', 'foxhound')),
                            ('projectmandy', ('projectmandy',)), ('larp', ('larp',))):
            if any(word in part for word in words):
                return kind
    return default


def walk_profile(profile, tops=('saves', 'storage'), *, max_files=MAX_PROFILE_FILES, max_bytes=MAX_PROFILE_BYTES):
    """Bounded listing: files [(relative, bytes, mtime_ns)], directories and a summary."""
    profile = Path(profile)
    files, folders, slots = [], [], set()
    total = links = unreadable = newest = 0
    overflow = False
    for top in tops:
        base = profile / top
        if not _plain_dir(base):
            continue
        folders.append(top)
        pending = [base]
        while pending and not overflow:
            folder = pending.pop()
            try:
                with os.scandir(folder) as entries:
                    for entry in entries:
                        if _entry_linked(entry):
                            links += 1
                            continue
                        path = Path(entry.path)
                        relative = path.relative_to(profile).as_posix()
                        if entry.is_dir(follow_symlinks=False):
                            pending.append(path)
                            folders.append(relative)
                        elif entry.is_file(follow_symlinks=False):
                            info = entry.stat(follow_symlinks=False)
                            files.append((relative, info.st_size, info.st_mtime_ns))
                            total += info.st_size
                            parts = relative.split('/')
                            if top == 'saves':
                                slot = next((i for i, part in enumerate(parts[:-1]) if SLOT.match(part)), None)
                                if slot is not None:
                                    slots.add('/'.join(parts[:slot + 1]).casefold())
                                    newest = max(newest, info.st_mtime_ns)
                            if len(files) > max_files or total > max_bytes:
                                overflow = True
                                break
            except OSError:
                unreadable += 1
    return files, folders, dict(files=len(files), bytes=total, slots=len(slots), newest_ns=newest,
                                links=links, unreadable=unreadable, overflow=overflow)


def describe(profile, kind='unknown', label=None, origin=None):
    profile = Path(profile)
    _, _, summary = walk_profile(profile)
    saves, storage = _plain_dir(profile / 'saves'), _plain_dir(profile / 'storage')
    reasons = []
    if not saves:
        reasons.append('no saves folder')
    if not storage:
        reasons.append('no storage folder')
    if saves and not summary['slots']:
        reasons.append('no story save slots')
    if summary['overflow']:
        reasons.append('larger than the copy limit')
    if summary['links']:
        reasons.append('contains links or junctions')
    if summary['unreadable']:
        reasons.append('some folders are unreadable')
    valid = not reasons
    return dict(path=str(profile), data_dir=str(profile.parent), kind=kind, label=label or LABELS.get(kind, kind),
                origin=origin, nested=profile.parent.name.upper() == TITLE, slots=summary['slots'],
                newest=_iso(summary['newest_ns']), newest_ns=summary['newest_ns'], bytes=summary['bytes'],
                files=summary['files'], saves=saves, storage=storage, valid=valid, importable=valid,
                reason='Complete profile (saves and storage)' if valid else '; '.join(reasons).capitalize())


def _children(folder, budget):
    rows = []
    try:
        with os.scandir(folder) as entries:
            for entry in entries:
                budget[0] -= 1
                if budget[0] < 0:
                    break
                if entry.is_dir(follow_symlinks=False) and not _entry_linked(entry):
                    rows.append(Path(entry.path))
    except OSError:
        pass
    return rows


def _read_json(path, limit=4 << 20):
    try:
        path = Path(path)
        if not path.is_file() or path.stat().st_size > limit:
            return None
        value = json.loads(path.read_text(encoding='utf-8-sig'))
        return value if isinstance(value, dict) else None
    except (OSError, ValueError):
        return None


def _configured(value, base):
    if not isinstance(value, str) or not value.strip():
        return None
    path = Path(os.path.expandvars(value)).expanduser()
    return path if path.is_absolute() else Path(base) / path


def _portable_state(package):
    """State roots used by an earlier portable at package (folder with its frontend or manifest)."""
    package = Path(package)
    roots = []
    for data in (package / 'Data', package):
        if not (data / 'portable-manifest.json').is_file():
            continue
        configured = _configured((_read_json(data / 'portable-settings.json') or {}).get('state_root'), data)
        roots += ([configured] if configured else []) + [data / 'state', package / 'state']
    return roots


def projectmandy_roots(environ, state_roots=(), budget=None):
    """Earlier ProjectMandy data folders: game-data, recorded session data and runs."""
    budget = budget or [MAX_SCAN_ENTRIES]
    local = environ.get('LOCALAPPDATA')
    pending = [Path(p) for p in (environ.get('PROJECTMANDY_DATA_DIR'), environ.get('PROJECTMANDY_PRIVATE_DIR')) if p]
    if local:
        pending.append(Path(local) / 'ProjectMandy')
    pending += [Path(p) for p in state_roots if p]
    rows, seen = [], set()
    while pending:
        root = pending.pop(0)
        if _key(root) in seen or not root.is_dir():
            continue
        seen.add(_key(root))
        origin = 'ProjectMandy storage ' + str(root)
        rows += [(root / 'game-data', 'projectmandy', origin), (root / 'frontend-data', 'projectmandy', origin)]
        settings = _read_json(root / 'portable-settings.json') or {}
        data = _configured(settings.get('data_directory'), root)
        if data:
            rows.append((data, 'projectmandy', origin + ' (data_directory)'))
        other = _configured(settings.get('state_root'), root)
        if other and len(seen) < 16:
            pending.append(other)
        for folder in sorted(_children(root / 'portable-sessions', budget), key=lambda p: p.name, reverse=True)[:MAX_SESSIONS]:
            profile = _read_json(folder / 'profile.private.json')
            if profile and isinstance(profile.get('data'), str) and Path(profile['data']).is_absolute():
                rows.append((Path(profile['data']), 'projectmandy', 'Earlier ProjectMandy session data'))
        for folder in sorted(_children(root / 'runs', budget), key=lambda p: p.name, reverse=True)[:MAX_SESSIONS]:
            rows.append((folder / 'data', 'projectmandy', 'Earlier ProjectMandy development run'))
    return rows


def fixed_roots(environ, game=None, budget=None):
    budget = budget or [MAX_SCAN_ENTRIES]
    rows = []
    for name, default in (('LARP_DATA_DIR', 'larp'), ('VICTORY_DATA_DIR', 'victory')):
        if environ.get(name):
            rows.append((Path(environ[name]), classify(environ[name], default), name))
    local = environ.get('LOCALAPPDATA')
    if local:
        local = Path(local)
        rows += [(local / 'larp' / 'data', 'larp', r'LARP / VODKA default (%LOCALAPPDATA%\larp)'),
                 (local / 'vodka' / 'data', 'vodka', r'%LOCALAPPDATA%\vodka'),
                 (local / 'darner' / 'data', 'darner', r'%LOCALAPPDATA%\darner'),
                 (local / 'victory' / 'data', 'victory', r'%LOCALAPPDATA%\victory'),
                 (local / 'foxhound' / 'data', 'victory', r'%LOCALAPPDATA%\foxhound')]
    for base in filter(None, (environ.get('LOCALAPPDATA'), environ.get('APPDATA'))):
        for child in _children(Path(base), budget):
            if not FORKS.search(child.name):
                continue
            kind, origin = classify(child.name), 'App data folder ' + child.name
            rows += [(child, kind, origin), (child / 'data', kind, origin)]
            for sub in _children(child, budget)[:64]:
                rows += [(sub, kind, origin), (sub / 'data', kind, origin)]
                rows += [(deeper / 'data', kind, origin) for deeper in _children(sub, budget)[:64]]
    if game:
        game = Path(game)
        rows += [(game / 'data', classify(game, 'unknown'), 'Game folder data'),
                 (game.parent / 'data', classify(game.parent, 'unknown'), 'Beside the game folder')]
    return rows


def _fixed_drives():
    if os.name != 'nt':
        return []
    import ctypes
    kernel = ctypes.WinDLL('kernel32')
    mask, drives = kernel.GetLogicalDrives(), []
    for index in range(26):
        if mask & (1 << index):
            root = chr(65 + index) + ':\\'
            if kernel.GetDriveTypeW(ctypes.c_wchar_p(root)) == 3:
                drives.append(Path(root))
    return drives


def scan_roots(environ, game=None):
    """Folders searched for runtime executables, each with a depth limit."""
    rows = []
    home = environ.get('USERPROFILE')
    if home:
        for name in ('Desktop', 'Downloads', 'Documents', 'Games', 'OneDrive/Desktop', 'OneDrive/Documents', 'OneDrive/Downloads'):
            rows.append((Path(home) / name, 3))
    if game:
        rows.append((Path(game).parent, 2))
    for name in ('ProgramFiles', 'ProgramFiles(x86)'):
        if environ.get(name):
            rows.append((Path(environ[name]), 2))
    rows += [(drive, 3) for drive in _fixed_drives()]
    return rows


def find_runtimes(roots, deadline, budget, notices, hints=None):
    """Bounded executable search; links, junctions and unreadable folders are skipped."""
    found, seen = [], set()
    # Breadth-first across every root: a time limit leaves shallow folders covered everywhere.
    pending = collections.deque((Path(root), 0, depth) for root, depth in roots)
    while pending:
        if time.monotonic() > deadline:
            notices.append('The PC search reached its time limit; use Browse to choose another folder')
            break
        if budget[0] < 0:
            notices.append('The PC search reached its folder limit; use Browse to choose another folder')
            break
        folder, level, depth = pending.popleft()
        key = _key(folder)
        if key in seen or (level == 0 and (not folder.is_dir() or (_linked(folder) and folder.parent != folder))):
            continue
        seen.add(key)
        try:
            with os.scandir(folder) as entries:
                for entry in entries:
                    budget[0] -= 1
                    name = entry.name.casefold()
                    try:
                        if name in EXECUTABLES and entry.is_file(follow_symlinks=False):
                            kind = EXECUTABLES[name]
                            found.append((Path(entry.path), classify(folder, kind) if kind == 'larp' else kind))
                            continue
                        if name in ('state', 'game-data') and hints is not None and entry.is_dir(follow_symlinks=False):
                            # ProjectMandy storage folders, possibly below the depth limit.
                            hints.append(Path(entry.path) / 'game-data' if name == 'state' else Path(entry.path))
                        if ((level < depth or (level == depth and name == 'bin')) and name not in SKIP
                              and not (level == 0 and folder.parent == folder and name in DRIVE_SKIP)
                              and not name.startswith(('.', '$')) and entry.is_dir(follow_symlinks=False)
                              and not _entry_linked(entry)):
                            pending.append((Path(entry.path), level + 1, depth))
                    except OSError:
                        continue
        except OSError:
            continue
    return found


def runtime_roots(executable, kind):
    folder = executable.parent
    origin = executable.name + ' at ' + str(folder)
    if kind == 'projectmandy':
        if folder.name.casefold() == 'bin' and folder.parent.name.casefold() == 'app':
            package = folder.parent.parent
        else:
            package = folder.parent if folder.name.casefold() == 'app' else folder
        rows = []
        for state in _portable_state(package):
            rows += [(state / 'game-data', kind, origin), (state, kind, origin + ' (state)')]
        return rows
    rows = [(folder / 'data', kind, origin)]
    if folder.name.casefold() == 'bin':
        rows.append((folder.parent / 'data', kind, origin))
    return rows


def _savegarage(environ, notices):
    try:
        python = str(REPO / 'python')
        if python not in sys.path:
            sys.path.insert(0, python)
        from projectmandy_save.discovery import discover as garage
        value = garage(None, environ=environ, seconds=5)
    except Exception as error:  # Save Garage listing is optional context, never a failure.
        notices.append('Save Garage exports could not be listed: ' + str(error))
        return []
    notices.extend(value.get('notices', [])[:4])
    rows = []
    for row in value.get('candidates', []):
        rows.append(dict(path=row['path'], data_dir=None, kind='savegarage', label=LABELS['savegarage'],
                         origin=row.get('origin'), nested=False, slots=1, newest=row.get('modified'),
                         newest_ns=row.get('mtime_ns') or 0, bytes=row.get('bytes') or 0, files=1, saves=False,
                         storage=False, valid=bool(row.get('compatible')), importable=False, format=row.get('format'),
                         encryption_state=row.get('encryption_state'),
                         reason=('Single exported save (' + str(row.get('format')) + ', ' + str(row.get('encryption_state'))
                                 + '): use the Save Garage import, which installs into an existing local slot')))
    return rows


def discover(current=None, *, environ=None, state_roots=(), game=None, scan=True, seconds=6.0, roots=None, savegarage=True):
    """Return JSON-safe save sources, newest complete profile first. Read-only."""
    env = os.environ if environ is None else environ
    deadline, budget, notices = time.monotonic() + seconds, [MAX_SCAN_ENTRIES], []
    current = Path(current) if current else None
    current_key = _key(current) if current else None
    candidates = fixed_roots(env, game, budget) + projectmandy_roots(env, state_roots, budget)
    if scan:
        hints = []
        for executable, kind in find_runtimes(scan_roots(env, game) if roots is None else roots, deadline, budget, notices, hints):
            candidates += runtime_roots(executable, kind)
        candidates += [(path, 'projectmandy', 'ProjectMandy storage folder ' + str(path.parent)) for path in hints]
    sources, seen = [], set()
    for data, kind, origin in candidates:
        for profile in (Path(data) / TITLE, Path(data) / TITLE / TITLE):
            try:
                if not profile.is_dir():
                    continue
            except OSError:
                continue
            key = _key(profile)
            if key in seen or key == current_key:
                continue
            seen.add(key)
            row = describe(profile, kind, origin=origin)
            if not row['saves'] and not row['storage']:
                continue
            sources.append(row)
        if len(sources) >= MAX_SOURCES:
            notices.append('Save discovery reached its profile limit')
            break
    sources.sort(key=lambda row: (not row['importable'], -row['newest_ns'], row['path']))
    if savegarage:
        sources += _savegarage(env, notices)
    auto = next((row for row in sources if row['importable']), None)
    return dict(ok=True, schema='ProjectMandy.SaveSources', version=1,
                current=describe(current, 'projectmandy', 'This ProjectMandy profile') if current else None,
                sources=sources, auto_candidate=auto['path'] if auto else None, notices=notices[:16],
                live_save_modified=False,
                message=(f'{len(sources)} save source(s) found.' if sources else 'No other saves were found on this PC.'))


def ensure_idle():
    python = str(REPO / 'python')
    if python not in sys.path:
        sys.path.insert(0, python)
    from projectmandy_save.install_stage import _idle
    _idle()


def _hash(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as stream:
        for block in iter(lambda: stream.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def _copy_file(source, destination):
    digest = hashlib.sha256()
    with open(source, 'rb') as reader, open(destination, 'xb') as writer:
        for block in iter(lambda: reader.read(1 << 20), b''):
            digest.update(block)
            writer.write(block)
    shutil.copystat(source, destination)
    return digest.hexdigest()


def _copy_tree(source, destination, tops):
    """Copy tops from source into destination and verify count, bytes and SHA-256."""
    files, folders, summary = walk_profile(source, tops)
    if summary['overflow'] or summary['links'] or summary['unreadable']:
        raise SaveSourceError('Refusing to copy ' + str(source) + ': it is too large, unreadable or contains links')
    for folder in folders:
        (destination / folder).mkdir(parents=True, exist_ok=True)
    manifest = []
    for relative, size, _ in files:
        sha = _copy_file(source / relative, destination / relative)
        if os.path.getsize(source / relative) != size:
            raise SaveSourceError('A source file changed while it was copied: ' + relative)
        manifest.append((relative, size, sha))
    copied, _, check = walk_profile(destination, tops)
    if sorted((r, s) for r, s, _ in copied) != sorted((r, s) for r, s, _ in manifest):
        raise SaveSourceError('Copied file count or sizes differ from the source')
    for relative, _, sha in manifest:
        if _hash(destination / relative) != sha:
            raise SaveSourceError('Copied file failed SHA-256 verification: ' + relative)
    return manifest


def _tree_digest(manifest):
    digest = hashlib.sha256()
    for relative, size, sha in sorted(manifest):
        digest.update(f'{relative}\0{size}\0{sha}\n'.encode('utf-8'))
    return digest.hexdigest()


def _rename(source, destination, *, attempts=20, sleep=time.sleep):
    """Antivirus/indexer scans of freshly written files briefly deny folder renames on Windows."""
    for number in range(1, attempts + 1):
        try:
            return os.replace(source, destination)
        except PermissionError as error:
            if number == attempts or getattr(error, 'winerror', 5) not in (5, 32):
                raise
            sleep(min(1.0, 0.05 * number))


def _move(source, destination):
    try:
        _rename(source, destination)
    except OSError as error:
        if source.name != destination.name or not (error.errno == errno.EXDEV or getattr(error, 'winerror', None) == 17):
            raise
        # Another volume: copy, verify, then remove the original (a verified move).
        _copy_tree(source.parent, destination.parent, (source.name,))
        shutil.rmtree(source)


def _profile_path(value):
    path = Path(value).absolute()
    if path.is_file():
        path = next((parent for parent in path.parents if parent.name.upper() == TITLE), path.parent)
    if path.name.casefold() in ('saves', 'storage') and path.parent.name.upper() == TITLE:
        path = path.parent
    if path.name.upper() != TITLE and (path / TITLE).is_dir():
        path = path / TITLE
    return path


def _check_target(target, state):
    for top in ('saves', 'storage'):
        if (target / top).exists() and _linked(target / top):
            raise SaveSourceError('This profile\'s ' + top + ' folder is a link or junction; move it manually first')
    backups = _key(Path(state))
    if any(_within(backups, _key(target / top)) for top in ('saves', 'storage')):
        raise SaveSourceError('Backups and receipts must stay outside the saves and storage folders')


def _backup(target, state, job, reason, source=None):
    """Move existing saves/storage to a new backup folder; record what moved."""
    root = Path(state) / 'save-backups' / f'{_stamp()}-{job[:8]}'
    root.mkdir(parents=True)
    before, _, summary = walk_profile(target)
    moved = []
    for top in ('saves', 'storage'):
        if (target / top).exists():
            _move(target / top, root / top)
            moved.append(top)
    after, _, check = walk_profile(root, tuple(moved))
    if sorted((r, s) for r, s, _ in after) != sorted((r, s) for r, s, _ in before):
        raise SaveSourceError('Backup verification failed; inspect ' + str(root))
    _write(root / 'backup.json', dict(schema='ProjectMandy.SaveSourceBackup', version=1, created=_stamp(), reason=reason,
                                      target=str(target), moved=moved, files=check['files'], bytes=check['bytes'],
                                      slots=summary['slots'], newest=_iso(summary['newest_ns']),
                                      source=str(source) if source else None))
    return root, moved


def _replace(target, staging, state, job, reason, source, tops, idle):
    """Back up the destination, then rename the verified staging copy into place."""
    idle()
    backup, moved = _backup(target, state, job, reason, source)
    committed = []
    try:
        for top in tops:
            _rename(staging / top, target / top)
            committed.append(top)
    except OSError as error:
        for top in committed:
            _rename(target / top, staging / top)
        for top in moved:
            _move(backup / top, target / top)
        raise SaveSourceError('Could not put the copied saves in place; the previous saves were restored: ' + str(error))
    staging.rmdir()
    return backup, moved


def import_profile(source, data, state, *, automatic=False, origin=None, kind=None, idle=None):
    """Copy a complete profile's saves and storage over this profile, with a backup."""
    source, target, state = _profile_path(source), Path(data).absolute() / TITLE, Path(state).absolute()
    idle = idle or ensure_idle
    idle()
    if _key(source) == _key(target):
        raise SaveSourceError('That is already this ProjectMandy profile')
    for top in ('saves', 'storage'):
        if _within(_key(target), _key(source / top)) or _within(_key(source), _key(target / top)):
            raise SaveSourceError('Source and destination profiles overlap; choose a separate profile')
    _check_target(target, state)
    row = describe(source, kind or classify(source), origin=origin)
    if not row['valid']:
        raise SaveSourceError('That profile cannot be imported: ' + row['reason'])
    target.mkdir(parents=True, exist_ok=True)
    job = uuid.uuid4().hex
    staging = target / f'.projectmandy-import-{job[:12]}'
    staging.mkdir()
    try:
        manifest = _copy_tree(source, staging, ('saves', 'storage'))
        backup, moved = _replace(target, staging, state, job, 'import', source, ('saves', 'storage'), idle)
    except BaseException:
        shutil.rmtree(staging, ignore_errors=True)
        raise
    receipt = dict(schema='ProjectMandy.SaveSourceImport', version=1, ok=True, automatic=automatic, created=_stamp(),
                   source=str(source), kind=row['kind'], label=row['label'], origin=origin, slots=row['slots'],
                   newest=row['newest'], files=len(manifest), bytes=sum(size for _, size, _ in manifest),
                   tree_sha256=_tree_digest(manifest), destination=str(target), backup=str(backup), replaced=moved,
                   source_modified=False, live_save_modified=True,
                   message=(f"Copied {row['slots']} save slot(s) from {row['label']}. The source was not changed. "
                            f"Previous saves (if any) are in the backup; rollback restores them."))
    path = state / 'save-imports' / f'{_stamp()}-{job[:8]}.json'
    _write(path, receipt)
    receipt['receipt'] = str(path)
    return receipt


def rollback(backup, data, state, *, idle=None):
    """Restore a backup made by import/rollback; the current saves get a new backup."""
    backup, target, state = Path(backup).absolute(), Path(data).absolute() / TITLE, Path(state).absolute()
    record = _read_json(backup / 'backup.json')
    if not record or record.get('schema') != 'ProjectMandy.SaveSourceBackup':
        raise SaveSourceError('Choose a save-backups folder created by ProjectMandy save import')
    if _key(record.get('target', '')) != _key(target):
        raise SaveSourceError('This backup belongs to a different profile: ' + str(record.get('target')))
    moved = [top for top in record.get('moved', []) if top in ('saves', 'storage')]
    files, _, summary = walk_profile(backup, tuple(moved))
    if summary['files'] != record.get('files') or summary['bytes'] != record.get('bytes'):
        raise SaveSourceError('The backup folder changed since it was made; restore it manually')
    idle = idle or ensure_idle
    idle()
    _check_target(target, state)
    target.mkdir(parents=True, exist_ok=True)
    job = uuid.uuid4().hex
    staging = target / f'.projectmandy-rollback-{job[:12]}'
    staging.mkdir()
    try:
        _copy_tree(backup, staging, tuple(moved))
        newer, replaced = _replace(target, staging, state, job, 'rollback', backup, tuple(moved), idle)
    except BaseException:
        shutil.rmtree(staging, ignore_errors=True)
        raise
    _write(state / 'save-imports' / DISABLED, dict(schema='ProjectMandy.SaveAutoImport', version=1, enabled=False,
                                                   created=_stamp(), reason='rollback', backup=str(backup)))
    return dict(ok=True, schema='ProjectMandy.SaveSourceRollback', version=1, restored=moved, backup=str(newer),
                replaced=replaced, source_backup=str(backup), destination=str(target), automatic_import_disabled=True,
                message='Restored the backed-up saves. The replaced saves were backed up first; automatic pickup is now off.')


def auto_pickup(data, state, *, environ=None, game=None, enabled=True, log=None, idle=None, roots=None):
    """Import the newest complete profile only when this profile has no saves yet."""
    env = os.environ if environ is None else environ
    log = log or (lambda message: print('Save pickup: ' + message, file=sys.stderr, flush=True))
    target, state = Path(data) / TITLE, Path(state)
    if not enabled or env.get('PROJECTMANDY_SAVE_PICKUP', '').strip() == '0':
        return dict(action='disabled')
    current = describe(target, 'projectmandy') if target.is_dir() else None
    if current and current['slots']:
        found = discover(target, environ=env, state_roots=(state,), game=game, scan=False, savegarage=False, roots=roots)
        newer = [row for row in found['sources'] if row['importable'] and row['newest_ns'] > current['newest_ns']]
        for row in newer[:5]:
            log(f"newer saves exist in {row['label']} at {row['path']} ({row['slots']} slots, {row['newest']}). "
                'Your saves were kept; use Import saves... to switch.')
        return dict(action='kept', slots=current['slots'], newer=[row['path'] for row in newer])
    if (state / 'save-imports' / DISABLED).is_file():
        log('automatic pickup is off after a rollback; use Import saves... to choose saves.')
        return dict(action='disabled-after-rollback')
    found = discover(target, environ=env, state_roots=(state,), game=game, scan=True, roots=roots)
    garage = [row for row in found['sources'] if row['kind'] == 'savegarage']
    if garage:
        log(f'{len(garage)} Save Garage export(s) found; import them with Import saves... (they install into an existing slot).')
    choice = next((row for row in found['sources'] if row['importable']), None)
    if choice is None:
        log('no saves found in other LARP-family profiles on this PC; starting with an empty profile.')
        return dict(action='none', notices=found['notices'])
    log(f"this profile has no saves yet; copying {choice['label']} saves from {choice['path']} "
        f"({choice['slots']} slots, newest {choice['newest']}).")
    try:
        result = import_profile(choice['path'], data, state, automatic=True, origin=choice.get('origin'),
                                kind=choice['kind'], idle=idle)
    except (OSError, ValueError) as error:
        log('automatic import skipped: ' + str(error))
        return dict(action='failed', source=choice['path'], error=str(error))
    log(f"copied {result['files']} files. Receipt: {result['receipt']}. Backup: {result['backup']}.")
    return dict(action='imported', source=choice['path'], kind=choice['kind'], receipt=result['receipt'],
                backup=result['backup'], slots=result['slots'])


def destination(args):
    """(data, state, game) for this ProjectMandy profile."""
    if args.data:
        data = Path(args.data).absolute()
        return data, Path(args.state).absolute() if args.state else data.parent, args.game
    if args.profile:
        value = _read_json(args.profile)
        if not value or not isinstance(value.get('data'), str) or not Path(value['data']).is_absolute():
            raise SaveSourceError('The launch profile must specify an absolute data directory')
        data = Path(value['data'])
        state = value.get('addon_home_state_root')
        return data, Path(state) if isinstance(state, str) and state else data.parent, args.game or value.get('game')
    sys.path.insert(0, str(TOOLS))
    import portable_launch as portable
    root = portable.data_root(args.root or REPO)
    config = portable.preferences(root)[0]
    state = portable.state_root(root, config)
    data = portable.external(config.get('data_directory') or state / 'game-data', root)
    return data, state, args.game or config.get('game_directory')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', help='Portable Data folder (default: this package)')
    parser.add_argument('--profile', help='ProjectMandy launch profile JSON')
    parser.add_argument('--data', help='Explicit runtime data folder containing 7952987A')
    parser.add_argument('--state', help='Folder for save-backups and save-imports (with --data)')
    parser.add_argument('--game', help='Installed game folder, to search beside it')
    commands = parser.add_subparsers(dest='command', required=True)
    lookup = commands.add_parser('discover', help='List save sources (read-only)')
    lookup.add_argument('--quick', action='store_true', help='Skip the bounded PC-wide executable search')
    lookup.add_argument('--folder', help='Also inspect this chosen folder')
    lookup.add_argument('--json', action='store_true')
    copy = commands.add_parser('import', help='Copy a profile\'s saves and storage into this profile')
    copy.add_argument('--source', required=True)
    copy.add_argument('--json', action='store_true')
    restore = commands.add_parser('rollback', help='Restore a save-backups folder')
    restore.add_argument('--backup', required=True)
    restore.add_argument('--json', action='store_true')
    automatic = commands.add_parser('auto', help='Import the newest source only if this profile has no saves')
    automatic.add_argument('--json', action='store_true')
    args = parser.parse_args(argv)
    try:
        data, state, game = destination(args)
        if args.command == 'discover':
            result = discover(data / TITLE, state_roots=(state,), game=game, scan=not args.quick)
            if args.folder:
                chosen = _profile_path(args.folder)
                if not chosen.is_dir() or _key(chosen) == _key(data / TITLE):
                    raise SaveSourceError('Choose a folder containing a separate 7952987A profile with saves and storage')
                row = describe(chosen, classify(chosen), origin='Chosen folder')
                result['sources'] = [row] + [r for r in result['sources'] if _key(r['path']) != _key(chosen)]
        elif args.command == 'import':
            result = import_profile(args.source, data, state)
        elif args.command == 'rollback':
            result = rollback(args.backup, data, state)
        else:
            result = dict(ok=True, **auto_pickup(data, state, game=game))
        result.setdefault('destination', str(data / TITLE))
    except (OSError, ValueError, KeyError) as error:
        result = dict(ok=False, error=str(error), live_save_modified=None if args.command in ('import', 'rollback', 'auto') else False)
    print(json.dumps(result, ensure_ascii=True, allow_nan=False))
    return 0 if result['ok'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
