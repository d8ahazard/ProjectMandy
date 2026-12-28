"""Original, local-only save import inspection and NEW-directory staging.

Save Garage remains external. No editor, crypto keys, game tables, account or
running-process access is needed to import its decoded JSAV output.
"""
from __future__ import annotations

import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import struct
import uuid
import zipfile
import zlib

from . import codec

MAX_INPUT = 64 << 20
MAX_UNPACKED = 96 << 20
MAX_ENTRIES = 4096
STORY = re.compile(r'SARC[0-9]{4}\Z')
DEVICE = re.compile(r'(CON|PRN|AUX|NUL|COM[0-9¹²³]|LPT[0-9¹²³])\Z', re.I)
REPO = Path(__file__).resolve().parents[2]


class ImportError(codec.SaveError):
    """A bounded, actionable import refusal; never permission to deploy."""


def _read(path: Path, limit=MAX_INPUT):
    if path.is_symlink() or not path.is_file():
        raise ImportError('Choose a regular local save file, not a link')
    before = path.stat()
    if not 0 < before.st_size <= limit:
        raise ImportError('Save input exceeds the supported size limit')
    raw = path.read_bytes()
    after = path.stat()
    identity = lambda s: (s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns)
    if identity(before) != identity(after) or len(raw) != before.st_size:
        raise ImportError('Save changed while reading; export or copy it again')
    return raw


def _manifest(raw):
    if not raw or len(raw) > 65536:
        raise ImportError('Container manifest is missing or too large')
    values, at = [], 0
    while at < len(raw):
        if at + 4 > len(raw):
            raise ImportError('Truncated container manifest')
        size = struct.unpack_from('<I', raw, at)[0]
        at += 4
        if size > 4096 or at + size > len(raw) or len(values) >= 130:
            raise ImportError('Invalid container manifest string bounds')
        try:
            value = raw[at:at + size].decode('utf-8')
        except UnicodeDecodeError as error:
            raise ImportError('Container manifest is not UTF-8') from error
        if '\0' in value:
            raise ImportError('Container manifest contains a NUL')
        values.append(value)
        at += size
    if len(values) < 2 or len(set(values[2:])) != len(values[2:]):
        raise ImportError('Container manifest has missing or duplicate names')
    return values


def _story_blobs(values):
    if len(values) < 4:
        raise ImportError('Container manifest must name distinct data and header blobs')
    if 'Save Game Data' not in values[2:] or 'Save Game Header' not in values[2:]:
        raise ImportError('Container manifest does not identify both story-save blobs')
    return values


def _container_name(slot):
    value = 0xcbf29ce484222325
    for byte in slot.encode('ascii'):
        value = ((value ^ byte) * 0x100000001b3) & 0xffffffffffffffff
    return f'{slot}~{value:016x}'


def _payload(name, raw, metadata=None, manifest=None):
    if raw.startswith(b'JSAV'):
        body = codec.parse_jsav(raw).raw
        return dict(member=name, format='JSAV-v3', slot=None, supported=True,
                    body=body, sha256=codec.digest(raw), reason='Decoded save; local story-slot template required')
    if len(raw) < codec.HEADER or raw[:4] != b'ASAV':
        raise ImportError('Expected decoded JSAV or a story ASAV container')
    version, kind, mode, flags, size = struct.unpack_from('<5I', raw, 4)
    if version not in (1, 2) or kind != 1 or mode != 3 or size != codec.HEADER:
        raise ImportError('Unsupported story container version, kind, mode or header size')
    header = bytearray(raw[:codec.HEADER])
    header[0x160:0x164] = b'\0' * 4
    if codec.signed_joaat(header, 0x4bf672ed) != codec.u32(raw, 0x160):
        raise ImportError('Story container header checksum mismatch')
    try:
        slot = raw[0x128:0x150].split(b'\0', 1)[0].decode('ascii')
    except UnicodeDecodeError as error:
        raise ImportError('Story slot name is not ASCII') from error
    if not STORY.fullmatch(slot):
        raise ImportError('Only named story slots can be imported; profile/settings are excluded')
    if manifest is not None and _manifest(manifest)[0] != slot:
        raise ImportError('Manifest and story container identify different slots')
    if metadata is not None:
        if len(metadata) != 296 or codec.u32(metadata, 0) != 6 or codec.u32(metadata, 4) != len(raw):
            raise ImportError('Save Game Header size differs from its data')
        if codec.signed_joaat(raw) != codec.u32(metadata, 8) or codec.metadata_hash(metadata) != codec.u32(metadata, 12):
            raise ImportError('Save Game Header checksums differ from its data')
    record = dict(member=name, format=f'ASAV-v{version}', slot=slot,
                  sha256=codec.digest(raw), supported=False, flags=flags)
    if flags & 0x180:
        record['reason'] = ('Encrypted ASAV recognized. Export the decoded save file from Save Garage '
                            '(JSAV / PS5 file), then import it with a local plain story-slot template. '
                            'This importer does not decrypt; native runtime compatibility is unqualified.')
        return record
    if flags or version != 2:
        raise ImportError('Only plain Xbox ASAV-v2 or decoded JSAV is supported for conversion')
    packed, expanded = struct.unpack_from('<II', raw, 24)
    if packed != len(raw) or struct.unpack_from('<Q', raw, 0x168)[0] != len(raw) or expanded < codec.HEADER:
        raise ImportError('Plain story container size mismatch')
    if metadata is not None and (codec.u32(metadata, 0x1c), codec.u32(metadata, 0x20)) != (packed, expanded):
        raise ImportError('Save Game Header compressed/expanded sizes differ from its data')
    body = codec.decode_lz4(raw[codec.HEADER:], expanded - codec.HEADER)
    codec.parse_jsav(body)
    record.update(supported=True, body=body, reason='Plain story save; local same-slot template required')
    return record


def _zip_files(raw):
    try:
        archive = zipfile.ZipFile(io.BytesIO(raw))
        entries = archive.infolist()
        if len(entries) > MAX_ENTRIES:
            raise ImportError('Save ZIP contains too many entries')
        seen, files, names, total = set(), set(), [], 0
        for entry in entries:
            original = entry.orig_filename
            name = entry.filename.rstrip('/')
            parts = name.split('/')
            mode = (entry.external_attr >> 16) & 0o170000
            if ('\0' in original or '\\' in original or original != entry.filename
                    or not name or original.startswith('/')
                    or any(not p or p in ('.', '..') or p.endswith((' ', '.'))
                           or any(ord(c) < 32 or c in '\\:<>"|?*' for c in p)
                           or DEVICE.fullmatch(p.split('.')[0]) for p in parts)
                    or mode not in (0, stat.S_IFREG, stat.S_IFDIR)
                    or (mode == stat.S_IFDIR and not entry.is_dir())
                    or entry.flag_bits & 1 or entry.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED)):
                raise ImportError('Save ZIP contains an unsafe path, link or unsupported packing')
            folded = name.casefold()
            if folded in seen:
                raise ImportError('Save ZIP contains duplicate or case-colliding paths')
            seen.add(folded)
            if not entry.is_dir():
                files.add(folded)
            total += entry.file_size
            if entry.file_size > MAX_INPUT or total > MAX_UNPACKED:
                raise ImportError('Save ZIP exceeds its uncompressed size budget')
            names.append((name, entry))
        for name, _ in names:
            parts = name.casefold().split('/')
            if any('/'.join(parts[:i]) in files for i in range(1, len(parts))):
                raise ImportError('Save ZIP uses a file as a parent directory')
        result = {}
        for name, entry in names:
            if not entry.is_dir():
                with archive.open(entry) as stream:
                    value = stream.read(entry.file_size + 1)
                if len(value) != entry.file_size:
                    raise ImportError('Save ZIP member length differs from its directory')
                result[name] = value
        return result
    except (zipfile.BadZipFile, OSError, RuntimeError, EOFError, NotImplementedError, zlib.error) as error:
        raise ImportError('Save ZIP is corrupt or uses unsupported compression') from error


def _load(source):
    supplied = Path(source).absolute()
    if supplied.is_symlink():
        raise ImportError('Save input may not be a link')
    source = supplied.resolve(strict=True)
    if source.is_dir():
        names = _story_blobs(_manifest(_read(source / 'manifest', 65536)))
        raw = _read(source / str(names[2:].index('Save Game Data')))
        header = _read(source / str(names[2:].index('Save Game Header')), 65536)
        manifest = _read(source / 'manifest', 65536)
        return source, [_payload(str(source), raw, header, manifest)], {
            'kind': 'container-folder', 'files': {name: codec.digest(value) for name, value in
            [('data', raw), ('header', header), ('manifest', manifest)]}}
    raw = _read(source)
    identity = {'sha256': codec.digest(raw), 'bytes': len(raw)}
    if raw[:4] != b'PK\x03\x04':
        return source, [_payload(source.name, raw)], dict(identity, kind='file')
    files = _zip_files(raw)
    records, consumed = [], set()
    for member, manifest in files.items():
        if PurePosixPath(member).name != 'manifest':
            continue
        names = _manifest(manifest)
        if not STORY.fullmatch(names[0]):
            continue
        _story_blobs(names)
        parent = str(PurePosixPath(member).parent)
        folder = PurePosixPath(parent).parent.name
        if '~' in folder and folder != _container_name(names[0]):
            raise ImportError('Story container directory does not match its exact slot name')
        data_name = str(PurePosixPath(parent) / str(names[2:].index('Save Game Data')))
        header_name = str(PurePosixPath(parent) / str(names[2:].index('Save Game Header')))
        if data_name not in files or header_name not in files:
            raise ImportError('Story container ZIP is missing a named blob')
        records.append(_payload(data_name, files[data_name], files[header_name], manifest))
        consumed.update((data_name, header_name))
    for name, data in files.items():
        if name in consumed:
            continue
        if PurePosixPath(name).name == 'Save Game Data':
            parent = str(PurePosixPath(name).parent)
            record = _payload(name, data, files.get(parent + '/Save Game Header'))
            if PurePosixPath(parent).name != record['slot']:
                raise ImportError('Xbox blob folder and story slot differ')
            records.append(record)
        elif data.startswith(b'JSAV'):
            records.append(_payload(name, data))
    if not records:
        raise ImportError('No story ASAV or decoded JSAV found in the save ZIP')
    return source, records, dict(identity, kind='zip', archive_entries=len(files))


def inspect_export(source):
    """JSON-ready display information; inspection grants no deployment authority."""
    path, records, identity = _load(source)
    return {'schema': 'ProjectMandy.SaveImportInspection', 'version': 1,
            'source': str(path), 'input': identity,
            'saves': [{k: v for k, v in row.items() if k != 'body'} for row in records],
            'requires_local_template': True, 'live_save_modified': False}


def stage_import(source, template, output, slot=None):
    """Produce container/{0,1,manifest} in a NEW directory, never a live version."""
    source_path, records, identity = _load(source)
    template_path = Path(template).absolute()
    if template_path.is_symlink():
        raise ImportError('Local story-slot template may not be a link')
    local = codec.read_save(template_path)
    if local.metadata is None or not local.header or not STORY.fullmatch(local.header['slot']):
        raise ImportError('Choose a validated local plain ASAV story-slot template with both companions')
    names = _story_blobs(_manifest(local.manifest))
    if names[0] != local.header['slot']:
        raise ImportError('Local template manifest and header slot differ')
    selected = [r for r in records if slot is None or r['slot'] == slot or (r['slot'] is None and len(records) == 1)]
    if len(selected) != 1:
        raise ImportError('Select exactly one source slot from the inspected export')
    row = selected[0]
    if not row['supported']:
        raise ImportError(row['reason'])
    if row['slot'] is not None and row['slot'] != local.header['slot']:
        raise ImportError('Use a local template for the same source slot; cross-slot conversion is not qualified')
    if slot is not None and slot != local.header['slot']:
        raise ImportError('Selected destination must match the local template slot')
    target = Path(output).absolute()
    if target.is_symlink():
        raise ImportError('Staging output may not be a link')
    target = target.resolve()
    if target.exists() or target == REPO or REPO in target.parents:
        raise ImportError('Choose a NEW staging directory outside the source repository')
    if any(part.casefold() in ('saves', 'storage') or re.fullmatch(r'SARC[0-9]{4}~[0-9a-fA-F]{16}', part) for part in target.parts):
        raise ImportError('Staging may not be inside a runtime saves/storage directory')
    for original in (source_path if source_path.is_dir() else source_path.parent, local.path.parent):
        if target == original or original in target.parents:
            raise ImportError('Staging must be outside the source and template directories')
    data, metadata, manifest = codec.rebuild_plain(local, row['body'])
    # The template may index blobs in either order; preserve exact manifest order.
    blob_data = str(names[2:].index('Save Game Data'))
    blob_header = str(names[2:].index('Save Game Header'))
    if blob_data != '0' or blob_header != '1' or len(names) != 4:
        raise ImportError('Local template requires a reviewed two-blob data/header order')
    target.parent.mkdir(parents=True, exist_ok=True)
    pending = target.parent / ('.' + target.name + '.part-' + uuid.uuid4().hex)
    pending.mkdir()
    try:
        container = pending / 'container'
        container.mkdir()
        for name, value in [('0', data), ('1', metadata), ('manifest', manifest)]:
            with (container / name).open('xb') as stream:
                stream.write(value)
                stream.flush()
                os.fsync(stream.fileno())
        checked = codec.read_save(container)
        if checked.document.raw != row['body']:
            raise ImportError('Staged save roundtrip differs from the selected imported payload')
        # Reject changing exports/templates without replacing any original file.
        _, fresh, fresh_identity = _load(source)
        if fresh_identity != identity or [(r['sha256'], r['member']) for r in fresh] != [(r['sha256'], r['member']) for r in records]:
            raise ImportError('Source export changed during staging')
        fresh_local = codec.read_save(template_path)
        if (fresh_local.raw, fresh_local.metadata, fresh_local.manifest) != (local.raw, local.metadata, local.manifest):
            raise ImportError('Local template changed during staging')
        receipt = {'schema': 'ProjectMandy.SaveImportStaging', 'version': 1,
                   'source': str(source_path), 'source_input': identity, 'selected_member': row['member'],
                   'source_format': row['format'], 'slot': local.header['slot'],
                   'source_slot': row['slot'],
                   'source_slot_hint': (PurePosixPath(row['member'].replace('\\', '/')).name
                                        if STORY.fullmatch(PurePosixPath(row['member'].replace('\\', '/')).name) else None),
                   'target_slot': local.header['slot'],
                   'slot_binding': 'explicit_local_template' if row['slot'] is None else 'verified_same_container_slot',
                   'template': str(local.path), 'template_sha256': codec.digest(local.raw),
                   'body_sha256': codec.digest(row['body']),
                   'files': {name: codec.digest(value) for name, value in [('0', data), ('1', metadata), ('manifest', manifest)]},
                   'container': str(target / 'container'), 'runtime_qualified': False,
                   'requires_reload_validation': True, 'live_save_modified': False,
                   'deployment': 'Staged only. Close the game, then explicitly use tools/install_save_import.py with the selected current local version and a new backup directory.'}
        (pending / 'import-receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
        if target.exists():
            raise ImportError('Staging destination appeared; no replacement performed')
        pending.rename(target)
        return receipt
    finally:
        if pending.exists():
            if (pending.is_symlink() or getattr(pending.lstat(), 'st_file_attributes', 0) & 0x400
                    or pending.resolve().parent != target.parent.resolve()
                    or not pending.name.startswith('.' + target.name + '.part-')):
                raise ImportError('Unsafe staging cleanup path refused')
            shutil.rmtree(pending)
