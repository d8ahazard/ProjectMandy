"""Exact garment-label metadata from the qualified preparation TextStore reader.

Names establish display identity only. They never grant ownership, physical fit
or process mutation authority. Missing ItemDB relationships remain missing.
"""
from __future__ import annotations
import hashlib
import json
import re

SCHEMA = 'ProjectMandy.PreparedGarmentNames'
MAX_LABEL_KEYS = 2048
QUALIFIER = '0x73186832'


def _key(value):
    if isinstance(value, str):
        if not re.fullmatch(r'0x[0-9a-fA-F]{1,8}', value):
            raise ValueError('An exact hexadecimal label identity is required')
        value = int(value, 16)
    if type(value) is not int or not 0 < value <= 0xffffffff:
        raise ValueError('An exact nonzero unsigned32 identity is required')
    return value


def _hx(value): return f'0x{value:08x}'


def _digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(',', ':'),
                                    ensure_ascii=True, allow_nan=False).encode()).hexdigest()


def _fingerprint(value):
    return isinstance(value, str) and re.fullmatch(r'[0-9a-f]{64}', value) is not None


def label_requirements(itemdb):
    """Select only exact owner-0 aliases and the two existing UI label roles."""
    if (not isinstance(itemdb, dict) or itemdb.get('schema') != 'ProjectMandy.ItemDefinitions'
            or itemdb.get('version') != 1 or itemdb.get('complete') is not True
            or itemdb.get('read_only') is not True or itemdb.get('no_native_calls') is not True):
        raise ValueError('Complete read-only ItemDB metadata is required')
    items = itemdb.get('items')
    if not isinstance(items, list) or len(items) > 131072:
        raise ValueError('ItemDB definitions exceed their bounded list')
    seen = set(); projection = []; wanted = set()
    for item in items:
        if not isinstance(item, dict): raise ValueError('Invalid ItemDB definition')
        ident = _key(item.get('item_key'))
        if ident in seen: raise ValueError('Duplicate ItemDB item identity')
        seen.add(ident)
        pairs = item.get('appearance_pairs')
        if not isinstance(pairs, list) or len(pairs) > 256:
            raise ValueError('ItemDB appearance aliases exceed their bound')
        if not any(isinstance(pair, dict) and type(pair.get('native_owner')) is int
                   and pair['native_owner'] == 0 for pair in pairs):
            continue
        primary = item.get('primary_label_key')
        primary = _key(primary) if primary is not None else None
        declared = item.get('primary_label_keys', [])
        if not isinstance(declared, list) or len(declared) > 256:
            raise ValueError('Primary label values exceed their bound')
        if primary is not None and (not declared or _key(declared[0]) != primary):
            raise ValueError('Primary label does not match its exact ItemDB definition')
        qualifiers = item.get('qualifier_labels', {})
        if not isinstance(qualifiers, dict): raise ValueError('Invalid ItemDB qualifier labels')
        values = qualifiers.get(QUALIFIER, [])
        if not isinstance(values, list) or len(values) > 256:
            raise ValueError('Qualifier label values exceed their bound')
        qualifier = _key(values[0]) if values else None
        if (primary is not None or qualifier is not None) and item.get('label_definition_present') is not True:
            raise ValueError('A label key lacks its exact ItemDB label definition')
        projection.append(dict(item_key=_hx(ident),
            primary_label_key=_hx(primary) if primary else None,
            qualifier_label_key=_hx(qualifier) if qualifier else None))
        wanted.update(key for key in (primary, qualifier) if key is not None)
    projection.sort(key=lambda row: row['item_key'])
    if len(wanted) > MAX_LABEL_KEYS:
        raise ValueError(f'Exact wardrobe label keys exceed the {MAX_LABEL_KEYS}-key preparation budget; no keys were truncated')
    return dict(items=projection, keys=wanted, item_projection_sha256=_digest(projection),
        counts=dict(alias_items=len(projection),
            primary_label_definitions=sum(row['primary_label_key'] is not None for row in projection),
            missing_primary_relationships=sum(row['primary_label_key'] is None for row in projection),
            exact_label_keys=len(wanted)))


def _identity(value, *, locale, title_sha256):
    if (not isinstance(locale, str) or not re.fullmatch(r'[A-Za-z0-9_-]{2,32}', locale)
            or not _fingerprint(title_sha256) or not isinstance(value, dict)
            or value.get('title_sha256') != title_sha256 or value.get('locale') != locale
            or value.get('read_only') is not True or value.get('no_native_calls') is not True):
        raise ValueError('Prepared garment names require matching title, explicit game locale and read-only origin')


def _outcomes(value, wanted):
    groups = [value.get(name) for name in ('rows', 'unresolved_keys', 'ambiguous_keys')]
    if any(not isinstance(rows, list) or len(rows) > MAX_LABEL_KEYS for rows in groups):
        raise ValueError('Prepared garment name outcome lists exceed their bounds')
    seen = set(); rows = []
    for row in groups[0]:
        if not isinstance(row, dict): raise ValueError('Invalid garment name row')
        key = _key(row.get('label_key')); text = row.get('display_name')
        if (key not in wanted or key in seen or row.get('runtime_text_verified') is not True
                or not isinstance(text, str) or not text or text != text.strip()
                or not text.isprintable() or len(text.encode('utf-8')) > 240):
            raise ValueError('Garment label is unverified, invalid or not an exact requested key')
        seen.add(key); rows.append(dict(label_key=_hx(key), display_name=text, runtime_text_verified=True))
    output_groups = []
    for values in groups[1:]:
        result = []
        for value in values:
            key = _key(value)
            if key not in wanted or key in seen: raise ValueError('Garment name outcomes overlap or invent identities')
            seen.add(key); result.append(_hx(key))
        output_groups.append(sorted(result))
    if seen != wanted: raise ValueError('Every requested garment label needs an explicit outcome')
    return sorted(rows, key=lambda row: row['label_key']), output_groups[0], output_groups[1]


def prepare_snapshot(report, itemdb, *, locale, title_sha256):
    """Strip capture details and publish address-free, installation-bound names."""
    _identity(report, locale=locale, title_sha256=title_sha256)
    if report.get('schema') != 1 or report.get('status') != 'runtime_garment_display_names':
        raise ValueError('A qualified wardrobe TextStore report is required')
    requirements = label_requirements(itemdb)
    if itemdb.get('title_sha256') != title_sha256:
        raise ValueError('ItemDB metadata belongs to a different title')
    if report.get('item_projection_sha256') != requirements['item_projection_sha256']:
        raise ValueError('Wardrobe label relationships changed across preparation')
    evidence = report.get('producer_evidence')
    if (not isinstance(evidence, dict) or set(evidence) != {'accessor_profile_sha256', 'text_controls_sha256', 'bank_generation_sha256'}
            or any(not _fingerprint(value) for value in evidence.values())):
        raise ValueError('Qualified accessor, text-control and bank-generation evidence is required')
    rows, unresolved, ambiguous = _outcomes(report, requirements['keys'])
    return dict(schema=SCHEMA, version=1, read_only=True, no_native_calls=True,
        title_sha256=title_sha256, locale=locale,
        item_projection_sha256=requirements['item_projection_sha256'],
        producer_evidence=dict(evidence), producer_sha256=_digest(evidence),
        rows=rows, unresolved_keys=unresolved, ambiguous_keys=ambiguous,
        counts=dict(requirements['counts'], resolved_labels=len(rows),
            unresolved_labels=len(unresolved), ambiguous_labels=len(ambiguous)))


def validate_snapshot(snapshot, itemdb, *, locale, title_sha256):
    _identity(snapshot, locale=locale, title_sha256=title_sha256)
    if snapshot.get('schema') != SCHEMA or snapshot.get('version') != 1:
        raise ValueError('Unsupported prepared garment names snapshot')
    # Rebuild the normalized form; arbitrary capture fields and addresses never survive.
    normalized = prepare_snapshot(dict(snapshot, schema=1, status='runtime_garment_display_names'),
        itemdb, locale=locale, title_sha256=title_sha256)
    if snapshot.get('producer_sha256') != normalized['producer_sha256']:
        raise ValueError('Prepared garment name producer evidence changed')
    return normalized


def labels_from_snapshot(snapshot, itemdb, *, locale, title_sha256):
    value = validate_snapshot(snapshot, itemdb, locale=locale, title_sha256=title_sha256)
    return {int(row['label_key'], 16): dict(text=row['display_name'], source=dict(
        kind='localized', origin='preparation_textstore', domain='wardrobe',
        producer='read_only_typed_TextStore', runtime_text_verified=True,
        title_sha256=title_sha256, locale=locale, key=int(row['label_key'], 16),
        producer_sha256=value['producer_sha256'], item_projection_sha256=value['item_projection_sha256']))
        for row in value['rows']}


def verified_name_source(source, *, title_sha256, locale, label_key):
    return (isinstance(source, dict) and source.get('kind') == 'localized'
        and source.get('origin') == 'preparation_textstore' and source.get('domain') == 'wardrobe'
        and source.get('producer') == 'read_only_typed_TextStore' and source.get('runtime_text_verified') is True
        and _fingerprint(title_sha256) and source.get('title_sha256') == title_sha256
        and isinstance(locale, str) and source.get('locale') == locale
        and type(source.get('key')) is int and source['key'] == label_key
        and _fingerprint(source.get('producer_sha256')) and _fingerprint(source.get('item_projection_sha256')))
