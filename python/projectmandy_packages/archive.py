"""Read and build explicit recipe archives without executing package content."""
from __future__ import annotations

import hashlib
import io
import json
import os
from pathlib import Path
import stat
import uuid
import zipfile
import zlib

from .manifest import (FIELDS, MANIFEST, PROJECT, MAX_ARCHIVE, MAX_TOTAL, MAX_FILE,
                       MAX_FILES, MAX_MANIFEST, PackageError, json_bytes, member,
                       validate_manifest)


def digest(raw): return hashlib.sha256(raw).hexdigest()


def regular_path(value, *, must_exist=True):
    path = Path(value).expanduser().absolute()
    for part in (path, *path.parents):
        if part.is_symlink() or (part.exists() and getattr(part.lstat(), 'st_file_attributes', 0) & 0x400):
            raise PackageError('Package operations do not follow links or reparse points')
    return path.resolve(strict=must_exist)


def read_regular(path, limit):
    path = regular_path(path)
    if not path.is_file() or not 0 <= path.stat().st_size <= limit:
        raise PackageError('Expected a bounded regular file: ' + str(path))
    before = path.stat()
    with path.open('rb') as stream: raw = stream.read(limit + 1)
    after = path.stat()
    if (before.st_size, before.st_mtime_ns) != (after.st_size, after.st_mtime_ns) or len(raw) != before.st_size:
        raise PackageError('File changed during inspection')
    return raw


def check_contents(manifest, files):
    validate_manifest(manifest)
    if set(files) != set(manifest['files']):
        raise PackageError('Archive contains missing or unlisted files')
    for name, raw in files.items():
        expected = manifest['files'][name]
        if len(raw) != expected['bytes'] or digest(raw) != expected['sha256']:
            raise PackageError('Package integrity mismatch: ' + name)
        # All permitted package content is UTF-8 data/documentation, not binaries.
        try: raw.decode('utf-8-sig')
        except UnicodeError as error: raise PackageError('Package contains non-UTF-8 content') from error
    recipe = json_bytes(files[manifest['entry']])
    if not isinstance(recipe, dict): raise PackageError('Recipe entry must be an object')
    from projectmandy_sdk import validate_recipe
    try: recipe = validate_recipe(recipe)
    except ValueError as error: raise PackageError('Invalid typed recipe: ' + str(error)) from error
    used = {step['capability'] for step in recipe['steps']}
    if recipe['id'] != manifest['id'] or used != set(manifest['capabilities']):
        raise PackageError('Recipe identity/capabilities differ from the package declaration')
    return recipe


def inspect_package(archive, *, include_contents=False):
    """Return validated metadata; no install, extraction or code execution."""
    raw = read_regular(archive, MAX_ARCHIVE)
    try:
        with zipfile.ZipFile(io.BytesIO(raw)) as source:
            entries = source.infolist()
            if not 1 <= len(entries) <= MAX_FILES + 1:
                raise PackageError('Too many archive entries')
            seen, total, files = set(), 0, {}
            for row in entries:
                # Directory records are unnecessary in this deliberately small format.
                name = member(row.filename)
                mode = (row.external_attr >> 16) & 0o170000
                if (row.orig_filename != row.filename or row.is_dir() or mode not in (0, stat.S_IFREG)
                        or row.flag_bits & 1 or row.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED)
                        or name.casefold() in seen or row.file_size > (MAX_MANIFEST if name == MANIFEST else MAX_FILE)):
                    raise PackageError('Unsafe, duplicate, linked or unsupported archive entry')
                seen.add(name.casefold()); total += row.file_size
                if total > MAX_TOTAL + MAX_MANIFEST:
                    raise PackageError('Archive exceeds its expanded byte budget')
                with source.open(row) as stream: content = stream.read(row.file_size + 1)
                if len(content) != row.file_size: raise PackageError('Archive entry size mismatch')
                files[name] = content
            if MANIFEST not in files: raise PackageError('Archive has no root ' + MANIFEST)
            manifest_raw = files.pop(MANIFEST)
            manifest = validate_manifest(json_bytes(manifest_raw, MAX_MANIFEST))
            recipe = check_contents(manifest, files)
    except (zipfile.BadZipFile, NotImplementedError, RuntimeError, EOFError, zlib.error) as error:
        raise PackageError('Invalid or unsupported recipe archive') from error
    result = {'schema': 'ProjectMandy.PackageInspection', 'version': 1,
              'manifest': manifest, 'archive_sha256': digest(raw),
              'manifest_sha256': digest(manifest_raw), 'bytes': len(raw),
              'installed': False, 'executed': False, 'recipe': recipe}
    if include_contents: result.update(contents=files, manifest_bytes=manifest_raw)
    return result


def build_package(project, output):
    """Build an explicit source allowlist; never modifies the project directory."""
    folder = regular_path(project)
    if not folder.is_dir(): raise PackageError('Choose a project directory')
    spec = json_bytes(read_regular(folder / PROJECT, MAX_MANIFEST), MAX_MANIFEST)
    if not isinstance(spec, dict) or set(spec) != (FIELDS - {'files'}) | {'include'}:
        raise PackageError('Project fields must match the manifest plus an explicit include list')
    include = spec.pop('include')
    if not isinstance(include, list) or not 1 <= len(include) <= MAX_FILES:
        raise PackageError('Project needs a bounded include list')
    contents, folded = {}, set()
    for name in include:
        member(name)
        if name.casefold() in folded or name.casefold() in (MANIFEST, PROJECT):
            raise PackageError('Duplicate or reserved project member')
        folded.add(name.casefold())
        path = regular_path(folder / name)
        if folder not in path.parents: raise PackageError('Project file escapes its directory')
        contents[name] = read_regular(path, MAX_FILE)
    spec['files'] = {name: {'bytes': len(raw), 'sha256': digest(raw)} for name, raw in sorted(contents.items())}
    check_contents(spec, contents)
    manifest_raw = (json.dumps(spec, ensure_ascii=False, sort_keys=True, indent=2) + '\n').encode()
    if len(manifest_raw) > MAX_MANIFEST: raise PackageError('Manifest exceeds its byte limit')
    destination = regular_path(output, must_exist=False)
    if destination.exists() or folder == destination or folder in destination.parents:
        raise PackageError('Choose a new archive outside the project directory')
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_name('.' + destination.name + '.part-' + uuid.uuid4().hex)
    try:
        with temporary.open('xb') as stream:
            with zipfile.ZipFile(stream, 'w', compression=zipfile.ZIP_DEFLATED) as out:
                for name, data in [(MANIFEST, manifest_raw), *sorted(contents.items())]:
                    info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
                    info.compress_type = zipfile.ZIP_DEFLATED
                    info.external_attr = (stat.S_IFREG | 0o644) << 16
                    out.writestr(info, data)
            stream.flush(); os.fsync(stream.fileno())
        checked = inspect_package(temporary)
        if destination.exists(): raise PackageError('Archive destination appeared; nothing replaced')
        temporary.rename(destination)
        return {**checked, 'archive': str(destination)}
    finally:
        temporary.unlink(missing_ok=True)
