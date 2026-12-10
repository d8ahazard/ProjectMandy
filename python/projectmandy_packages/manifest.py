"""Bounded, strict metadata for recipe-only packages. No game data required."""
from __future__ import annotations

import json
import re
from pathlib import PurePosixPath

SDK_VERSION = '0.1.0'
MANIFEST = 'mandy.mod.json'
PROJECT = 'mandy.project.json'
MAX_ARCHIVE = 8 << 20
MAX_TOTAL = 16 << 20
MAX_FILE = 1 << 20
MAX_MANIFEST = 64 << 10
MAX_FILES = 256
IDENTIFIER = re.compile(r'[a-z][a-z0-9]*(?:[.-][a-z0-9]+){1,15}\Z')
VERSION = re.compile(r'(?:0|[1-9][0-9]{0,5})\.(?:0|[1-9][0-9]{0,5})\.(?:0|[1-9][0-9]{0,5})\Z')
CAPABILITY = re.compile(r'[a-z][a-z0-9]*(?:\.[a-z][a-z0-9_]*){1,7}\Z')
HASH = re.compile(r'[0-9a-f]{64}\Z')
RESERVED = re.compile(r'(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\..*)?\Z', re.I)
CONTEXTS = ('simulator', 'local-story')
FIELDS = {'schemaVersion', 'id', 'name', 'version', 'license', 'sdk', 'runtime',
          'entry', 'capabilities', 'contexts', 'dependencies', 'description', 'files'}


class PackageError(ValueError):
    """A package was refused before execution or an uncommitted operation failed."""


def _pairs(rows):
    result = {}
    for key, value in rows:
        if key in result:
            raise PackageError('Duplicate JSON key: ' + key)
        result[key] = value
    return result


def json_bytes(raw, limit=MAX_FILE):
    if not isinstance(raw, bytes) or not 0 < len(raw) <= limit:
        raise PackageError('JSON input is empty or exceeds its size limit')
    try:
        def constant(value):
            raise PackageError('Non-finite JSON number: ' + value)
        value = json.loads(raw.decode('utf-8-sig'), object_pairs_hook=_pairs,
                           parse_constant=constant)
    except (UnicodeError, json.JSONDecodeError, RecursionError) as error:
        raise PackageError('Invalid or excessively nested UTF-8 JSON') from error
    def depth(node, level=0):
        if level > 32:
            raise PackageError('JSON nesting exceeds32 levels')
        if isinstance(node, dict):
            for child in node.values(): depth(child, level + 1)
        elif isinstance(node, list):
            for child in node: depth(child, level + 1)
    depth(value)
    return value


def identifier(value):
    if not isinstance(value, str) or len(value) > 96 or not IDENTIFIER.fullmatch(value):
        raise PackageError('Package IDs use lower-case dotted or hyphenated words')
    return value


def version(value):
    if not isinstance(value, str) or not VERSION.fullmatch(value):
        raise PackageError('Versions must be exact major.minor.patch numbers')
    return value


def member(value):
    if not isinstance(value, str) or not 1 <= len(value) <= 240:
        raise PackageError('Package member path is empty or too long')
    parts = value.split('/')
    if (PurePosixPath(value).is_absolute() or '\\' in value
            or any(not p or p in ('.', '..') or p.endswith((' ', '.'))
                   or any(ord(c) < 32 or c in ':<>"|?*' for c in p)
                   or RESERVED.fullmatch(p) for p in parts)):
        raise PackageError('Unsafe package member path: ' + value)
    if PurePosixPath(value).suffix.lower() not in ('.json', '.md', '.txt'):
        raise PackageError('Recipe packages contain only JSON and plain documentation')
    return value


def text(value, name, maximum):
    if (not isinstance(value, str) or not 1 <= len(value) <= maximum
            or any(ord(c) < 32 and c not in '\n\r\t' for c in value)):
        raise PackageError(name + ' is missing, too long or contains control characters')
    return value


def validate_manifest(value):
    if not isinstance(value, dict) or set(value) != FIELDS:
        raise PackageError('Manifest fields are missing or unknown')
    if type(value['schemaVersion']) is not int or value['schemaVersion'] != 1:
        raise PackageError('Unsupported package schemaVersion')
    identifier(value['id']); version(value['version'])
    text(value['name'], 'name', 80); text(value['license'], 'license', 96)
    text(value['description'], 'description', 1024)
    if value['sdk'] != SDK_VERSION:
        raise PackageError('This package requires SDK ' + str(value['sdk']) + '; supported: ' + SDK_VERSION)
    if value['runtime'] != 'recipe-v1':
        raise PackageError('Only inert declarative recipe-v1 packages are supported')
    entry = member(value['entry'])
    if PurePosixPath(entry).suffix != '.json' or entry == MANIFEST:
        raise PackageError('Package entry must be its own JSON recipe')
    caps = value['capabilities']
    if (not isinstance(caps, list) or not 1 <= len(caps) <= 64
            or any(not isinstance(c, str) or len(c) > 96 or not CAPABILITY.fullmatch(c) for c in caps)
            or len(set(caps)) != len(caps)):
        raise PackageError('capabilities must be a bounded unique list of semantic IDs')
    contexts = value['contexts']
    if (not isinstance(contexts, list) or not contexts or len(contexts) > 2
            or any(c not in CONTEXTS for c in contexts) or len(set(contexts)) != len(contexts)):
        raise PackageError('Package contexts must be simulator and/or local-story')
    deps = value['dependencies']
    if not isinstance(deps, dict) or len(deps) > 32:
        raise PackageError('dependencies must be a bounded map of exact versions')
    for name, required in deps.items():
        identifier(name); version(required)
        if name == value['id']: raise PackageError('A package cannot depend on itself')
    files = value['files']
    if not isinstance(files, dict) or not 1 <= len(files) <= MAX_FILES:
        raise PackageError('Manifest needs a bounded explicit file inventory')
    folded, directories, total = set(), {}, 0
    for name, record in files.items():
        member(name)
        if name.casefold() == MANIFEST or name.casefold() in folded:
            raise PackageError('Duplicate or reserved package member')
        folded.add(name.casefold())
        segments = name.split('/')
        for i in range(1, len(segments)):
            directory = '/'.join(segments[:i])
            prior = directories.setdefault(directory.casefold(), directory)
            if prior != directory:
                raise PackageError('Directory paths collide by case')
        if (not isinstance(record, dict) or set(record) != {'bytes', 'sha256'}
                or type(record['bytes']) is not int or not 0 <= record['bytes'] <= MAX_FILE
                or not isinstance(record['sha256'], str) or not HASH.fullmatch(record['sha256'])):
            raise PackageError('File inventory requires bounded bytes and a SHA256')
        total += record['bytes']
    if total > MAX_TOTAL or entry not in files:
        raise PackageError('Package exceeds its budget or entry is not inventoried')
    # Reject a file being used as another member's directory, including case.
    for name in folded:
        pieces = name.split('/')
        if any('/'.join(pieces[:i]) in folded for i in range(1, len(pieces))):
            raise PackageError('A package file is also used as a directory')
    return dict(value)


def manifest_schema():
    """Public structural schema; the Python validator also enforces path/integrity rules."""
    string = lambda n: {'type': 'string', 'minLength': 1, 'maxLength': n}
    return {
        '$schema': 'https://json-schema.org/draft/2020-12/schema',
        '$id': 'urn:projectmandy:mod-manifest:1',
        'title': 'ProjectMandy declarative package manifest v1',
        'type': 'object', 'additionalProperties': False, 'required': sorted(FIELDS),
        'properties': {
            'schemaVersion': {'const': 1}, 'id': {**string(96), 'pattern': IDENTIFIER.pattern.removesuffix('\\Z') + '$'},
            'name': string(80), 'version': {**string(24), 'pattern': VERSION.pattern.removesuffix('\\Z') + '$'},
            'license': string(96), 'description': string(1024), 'sdk': {'const': SDK_VERSION},
            'runtime': {'const': 'recipe-v1'}, 'entry': string(240),
            'capabilities': {'type': 'array', 'minItems': 1, 'maxItems': 64, 'uniqueItems': True,
                             'items': {**string(96), 'pattern': CAPABILITY.pattern.removesuffix('\\Z') + '$'}},
            'contexts': {'type': 'array', 'minItems': 1, 'maxItems': 2, 'uniqueItems': True,
                         'items': {'enum': list(CONTEXTS)}},
            'dependencies': {'type': 'object', 'maxProperties': 32,
                             'propertyNames': {'pattern': IDENTIFIER.pattern.removesuffix('\\Z') + '$'},
                             'additionalProperties': {'type': 'string', 'pattern': VERSION.pattern.removesuffix('\\Z') + '$'}},
            'files': {'type': 'object', 'minProperties': 1, 'maxProperties': MAX_FILES,
                      'additionalProperties': {'type': 'object', 'additionalProperties': False,
                          'required': ['bytes', 'sha256'], 'properties': {
                              'bytes': {'type': 'integer', 'minimum': 0, 'maximum': MAX_FILE},
                              'sha256': {'type': 'string', 'pattern': '^[0-9a-f]{64}$'}}}}
        }
    }
