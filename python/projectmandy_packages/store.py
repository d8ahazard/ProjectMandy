"""Local inert-package installation and explicit profile selection.

Packages are immutable data. Enabling selects the next explicit run; it does not
inject code, restart a game or unload a running client. SDK clients own effects.
"""
from __future__ import annotations

from contextlib import contextmanager
import json
import os
from pathlib import Path
import uuid

from .archive import check_contents, digest, inspect_package, read_regular, regular_path
from .manifest import MANIFEST, MAX_FILES, MAX_MANIFEST, MAX_TOTAL, PackageError, identifier, json_bytes, validate_manifest, version


def _write(path, raw):
    path.parent.mkdir(parents=True, exist_ok=True)
    regular_path(path.parent)
    with path.open('xb') as stream:
        stream.write(raw); stream.flush(); os.fsync(stream.fileno())


def _replace_json(path, value):
    raw = (json.dumps(value, ensure_ascii=False, sort_keys=True, indent=2) + '\n').encode()
    if len(raw) > 1 << 20: raise PackageError('Package state exceeds its byte budget')
    temporary = path.with_name('.' + path.name + '.part-' + uuid.uuid4().hex)
    try:
        _write(temporary, raw)
        regular_path(path, must_exist=False)
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def permissions(manifest):
    from projectmandy_sdk import capability_spec
    return sorted({scope for name in manifest['capabilities']
                   for scope in capability_spec(name).required_permissions})


def validate_authority(manifest, context, approvals):
    from projectmandy_sdk import capability_spec
    if context not in manifest['contexts']:
        raise PackageError('Package does not support the selected context')
    if not isinstance(approvals, (list, tuple, set, frozenset)) or any(not isinstance(x, str) for x in approvals):
        raise PackageError('Explicit permission approval list required')
    required = permissions(manifest)
    if set(required) - set(approvals):
        raise PackageError('Permission approval required: ' + ', '.join(sorted(set(required) - set(approvals))))
    if set(approvals) - set(required):
        raise PackageError('Do not grant permissions this package does not request')
    # Context metadata is checked before enabling as well as by the session SDK.
    for name in manifest['capabilities']:
        if context not in capability_spec(name).contexts:
            raise PackageError(name + ' is not available in ' + context)
    return required


class PackageStore:
    def __init__(self, root):
        self.root = regular_path(root, must_exist=False)
        source = Path(__file__).resolve().parents[2]
        boundary = source.parent if source.name.casefold() == 'data' else source
        if self.root == boundary or boundary in self.root.parents:
            raise PackageError('Package state must stay outside source/application payloads')
        from projectmandy_paths import inside_game_installation
        if inside_game_installation(self.root):
            raise PackageError('Package state must stay outside the installed game')
        for parent in (self.root, *self.root.parents):
            if (parent / 'game_scarlett_master.exe').is_file():
                raise PackageError('Package state must stay outside the installed game')
        self.state_path = self.root / 'package-state.json'

    @contextmanager
    def _locked(self):
        self.root.mkdir(parents=True, exist_ok=True)
        regular_path(self.root)
        lock = self.root / '.manager.lock'
        regular_path(lock, must_exist=False)
        stream = lock.open('a+b')
        try:
            stream.seek(0, 2)
            if stream.tell() == 0: stream.write(b'0'); stream.flush()
            stream.seek(0)
            try:
                if os.name == 'nt':
                    import msvcrt
                    msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
                else:
                    import fcntl
                    fcntl.flock(stream.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError as error:
                raise PackageError('Package manager is busy; no operation was performed') from error
            try: yield
            finally:
                stream.seek(0)
                if os.name == 'nt':
                    import msvcrt
                    msvcrt.locking(stream.fileno(), msvcrt.LK_UNLCK, 1)
                else:
                    import fcntl
                    fcntl.flock(stream.fileno(), fcntl.LOCK_UN)
        finally: stream.close()

    def _state(self):
        if not self.state_path.exists(): return {'schemaVersion': 1, 'packages': {}}
        doc = json_bytes(read_regular(self.state_path, 1 << 20), 1 << 20)
        if (not isinstance(doc, dict) or set(doc) != {'schemaVersion', 'packages'}
                or type(doc['schemaVersion']) is not int or doc['schemaVersion'] != 1 or not isinstance(doc['packages'], dict)
                or len(doc['packages']) > 256):
            raise PackageError('Invalid or oversized package-state document')
        for name, row in doc['packages'].items():
            identifier(name)
            if (not isinstance(row, dict) or set(row) != {'active', 'previous', 'versions'}
                    or not isinstance(row['versions'], dict) or len(row['versions']) > 32):
                raise PackageError('Invalid package version state')
            for selected in (row['active'], row['previous']):
                if selected is not None and not isinstance(selected, str):
                    raise PackageError('Selected package version must be an exact string')
                if selected is not None and selected not in row['versions']:
                    raise PackageError('Active/previous package version is missing')
            for ver, record in row['versions'].items():
                version(ver)
                if (not isinstance(record, dict)
                        or set(record) != {'manifest_sha256', 'archive_sha256', 'context', 'permissions'}
                        or not isinstance(record['permissions'], list)):
                    raise PackageError('Invalid package integrity/approval state')
                for key in ('manifest_sha256', 'archive_sha256'):
                    from .manifest import HASH
                    if not isinstance(record[key], str) or not HASH.fullmatch(record[key]):
                        raise PackageError('Invalid stored package hash')
                if record['context'] not in (None, 'simulator', 'local-story'):
                    raise PackageError('Invalid stored package context')
        return doc

    def _package_path(self, name, ver):
        identifier(name); version(ver)
        return regular_path(self.root / 'packages' / name / ver, must_exist=False)

    def _loaded(self, name, ver, state):
        folder = self._package_path(name, ver)
        if not folder.is_dir(): raise PackageError('Installed package directory is missing')
        try: record = state['packages'][name]['versions'][ver]
        except KeyError as error: raise PackageError('Package version is not registered') from error
        raw = read_regular(folder / MANIFEST, MAX_MANIFEST)
        if digest(raw) != record['manifest_sha256']:
            raise PackageError('Installed manifest was changed')
        manifest = validate_manifest(json_bytes(raw, MAX_MANIFEST))
        if (manifest['id'], manifest['version']) != (name, ver):
            raise PackageError('Installed package identity differs from its path')
        files = {n: read_regular(folder / n, row['bytes']) for n, row in manifest['files'].items()}
        found, entries = set(), 0
        for base, dirs, names in os.walk(folder, followlinks=False):
            entries += len(dirs) + len(names)
            if entries > (MAX_FILES + 1) * 2:
                raise PackageError('Installed package directory inventory exceeds its bound')
            for dirname in dirs: regular_path(Path(base) / dirname)
            for filename in names:
                item = regular_path(Path(base) / filename)
                found.add(item.relative_to(folder).as_posix())
                if len(found) > MAX_FILES + 1: raise PackageError('Installed package has too many files')
        if found != {MANIFEST, *manifest['files']}:
            raise PackageError('Installed package contains unlisted files')
        return manifest, check_contents(manifest, files)

    def install(self, archive):
        checked = inspect_package(archive, include_contents=True)
        manifest = checked['manifest']; name, ver = manifest['id'], manifest['version']
        with self._locked():
            state = self._state()
            row = state['packages'].setdefault(name, {'active': None, 'previous': None, 'versions': {}})
            if ver in row['versions']:
                self._loaded(name, ver, state)
                if row['versions'][ver]['archive_sha256'] != checked['archive_sha256']:
                    raise PackageError('This version already exists with different content; nothing replaced')
                return {'state': 'already-installed', 'id': name, 'version': ver, 'executed': False}
            if len(state['packages']) > 256 or len(row['versions']) >= 32:
                raise PackageError('Package storage inventory limit reached')
            final = self._package_path(name, ver)
            stage = final.parent / ('.install-' + uuid.uuid4().hex)
            if final.exists():
                # A previous operation can have committed files before its state write.
                # An explicit install of the same archive may reconcile it, but never replace it.
                raw = read_regular(final / MANIFEST, MAX_MANIFEST)
                if raw != checked['manifest_bytes']:
                    raise PackageError('Unregistered package version differs; preserve it and inspect recovery status')
                for path, content in checked['contents'].items():
                    if read_regular(final / path, len(content)) != content:
                        raise PackageError('Unregistered package content differs; no replacement')
            else:
                stage.mkdir(parents=True)
                for path, content in [(MANIFEST, checked['manifest_bytes']), *checked['contents'].items()]:
                    _write(stage / path, content)
                regular_path(final, must_exist=False)
                if final.exists(): raise PackageError('Install destination appeared; no replacement')
                stage.rename(final)
            row['versions'][ver] = {'manifest_sha256': checked['manifest_sha256'],
                                    'archive_sha256': checked['archive_sha256'],
                                    'context': None, 'permissions': []}
            self._loaded(name, ver, state)
            _replace_json(self.state_path, state)
        return {'state': 'installed-disabled', 'id': name, 'version': ver,
                'path': str(final), 'requested_permissions': permissions(manifest), 'executed': False}

    def _dependencies(self, manifest, state, context):
        visited, active = set(), set()
        def visit(item):
            key = item['id'], item['version']
            if key in active: raise PackageError('Package dependency cycle detected')
            if key in visited: return
            active.add(key)
            for name, ver in item['dependencies'].items():
                entry = state['packages'].get(name)
                if not entry or entry['active'] != ver:
                    raise PackageError('Enable required dependency first: ' + name + '@' + ver)
                dependency, _ = self._loaded(name, ver, state)
                record = entry['versions'][ver]
                validate_authority(dependency, context, record['permissions'])
                if record['context'] != context:
                    raise PackageError('Dependency is enabled for a different context')
                visit(dependency)
            active.remove(key); visited.add(key)
        visit(manifest)

    def enable(self, name, ver, *, context, approvals):
        with self._locked():
            state = self._state(); manifest, _ = self._loaded(name, ver, state)
            required = validate_authority(manifest, context, approvals)
            self._dependencies(manifest, state, context)
            for other, entry in state['packages'].items():
                if other != name and entry['active']:
                    dependent, _ = self._loaded(other, entry['active'], state)
                    pinned = dependent['dependencies'].get(name)
                    if pinned is not None and pinned != ver:
                        raise PackageError('Disable/update dependent package first: ' + other)
            row = state['packages'][name]
            if row['active'] != ver: row['previous'] = row['active']
            row['active'] = ver
            row['versions'][ver].update(context=context, permissions=required)
            _replace_json(self.state_path, state)
        return {'state': 'enabled-for-next-run', 'id': name, 'version': ver,
                'context': context, 'permissions': required, 'executed': False}

    def disable(self, name):
        identifier(name)
        with self._locked():
            state = self._state()
            row = state['packages'].get(name)
            if row is None: raise PackageError('Package is not installed')
            # Refuse breaking an enabled package's exact dependency.
            for other, item in state['packages'].items():
                if other != name and item['active']:
                    manifest, _ = self._loaded(other, item['active'], state)
                    if name in manifest['dependencies']:
                        raise PackageError('Disable dependent package first: ' + other)
            if row['active'] is not None: row['previous'] = row['active']
            row['active'] = None
            _replace_json(self.state_path, state)
        return {'state': 'disabled-for-next-run', 'id': name, 'executed': False,
                'note': 'A running SDK client must still be closed to release its owned effects.'}

    def rollback(self, name):
        identifier(name)
        # enable() locks and revalidates everything; no live runtime action occurs.
        with self._locked():
            state = self._state(); row = state['packages'].get(name)
            if not row or not row['previous']: raise PackageError('No previous version is available')
            ver = row['previous']; record = row['versions'][ver]
            if record['context'] is None: raise PackageError('Previous version has no approved context')
            context, approvals = record['context'], list(record['permissions'])
        return self.enable(name, ver, context=context, approvals=approvals)

    def load_enabled(self, name, *, context):
        """Revalidate every byte and grant, then return immutable JSON recipe data."""
        identifier(name)
        with self._locked():
            state = self._state(); row = state['packages'].get(name)
            if not row or not row['active']: raise PackageError('Package is disabled or absent')
            ver = row['active']; manifest, recipe = self._loaded(name, ver, state)
            record = row['versions'][ver]
            if record['context'] != context: raise PackageError('Package was approved for another context')
            validate_authority(manifest, context, record['permissions'])
            self._dependencies(manifest, state, context)
            return {'manifest': manifest, 'recipe': recipe, 'permissions': list(record['permissions'])}

    def storage_path(self, name):
        identifier(name)
        path = regular_path(self.root / 'package-data' / name, must_exist=False)
        path.mkdir(parents=True, exist_ok=True)
        return path

    def listing(self):
        with self._locked():
            state = self._state(); result = []
            for name, row in sorted(state['packages'].items()):
                result.append({'id': name, 'active': row['active'], 'previous': row['previous'],
                               'versions': sorted(row['versions'])})
            return result

    def recovery_status(self):
        """Report interrupted staging/unregistered installs; never delete user data."""
        with self._locked():
            state = self._state(); results = []
            root = self.root / 'packages'
            if not root.exists(): return results
            count = 0
            for package_number, package in enumerate(root.iterdir(), 1):
                if package_number > 256: raise PackageError('Recovery package limit reached')
                regular_path(package); identifier(package.name)
                for item in package.iterdir():
                    count += 1
                    if count > 8192: raise PackageError('Recovery inventory limit reached')
                    regular_path(item)
                    if item.name.startswith('.install-'):
                        results.append({'path': str(item), 'state': 'interrupted-staging', 'automatic_deletion': False})
                    else:
                        version(item.name)
                        if item.name not in state['packages'].get(package.name, {}).get('versions', {}):
                            results.append({'path': str(item), 'state': 'unregistered-version',
                                            'next_step': 'Inspect files; explicit install of the identical archive may reconcile it.'})
            return results
