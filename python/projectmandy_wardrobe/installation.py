"""Read a completed local-installation index without granting runtime authority.

Only original mapping/validation code ships. Reports are generated privately by
the loader against the user's installation before playable gameplay starts.
"""
from __future__ import annotations
import hashlib
import json
import re
from pathlib import Path

SCHEMA = 'ProjectMandy.InstallationCatalog'
DOMAINS = ('wardrobe', 'weapons', 'vehicles')
DISPOSITIONS = ('selectable', 'non_player', 'unresolved')


def validate_qualifier_provenance(report):
    """Validate references, never promote provenance presence to eligibility."""
    graph=report.get('qualifier_provenance');rows=report.get('items',[])
    if not isinstance(rows,list) or len(rows)>1_000_000 or any(not isinstance(row,dict)for row in rows):
        raise ValueError('Catalog qualifier references require a bounded item list')
    if graph is None:
        if any('qualifier_ancestry_keys'in row or 'pedtype_policy_key'in row for row in rows):
            raise ValueError('Catalog qualifier references have no provenance table')
        return
    if (not isinstance(graph,dict) or set(graph)!={'schemaVersion','ancestors','policies'}
            or type(graph['schemaVersion'])is not int or graph['schemaVersion']!=1
            or not isinstance(graph['ancestors'],dict) or len(graph['ancestors'])>262144
            or not isinstance(graph['policies'],dict) or len(graph['policies'])>262144):
        raise ValueError('Catalog qualifier provenance table is invalid or unbounded')
    ancestors,policies=graph['ancestors'],graph['policies']
    def digest(value):
        return hashlib.sha256(json.dumps(value,ensure_ascii=False,allow_nan=False,sort_keys=True,separators=(',',':')).encode('utf-8')).hexdigest()
    for reference,node in ancestors.items():
        if (not isinstance(reference,str) or not re.fullmatch(r'0x[0-9a-f]{8}(?:\.[0-9a-f]{64})?',reference)
                or not isinstance(node,dict) or identity(node.get('key'))!=reference.split('.')[0]
                or not isinstance(node.get('qualifiers'),(dict,list))
                or ('qualifier_records'in node and not isinstance(node['qualifier_records'],list))):
            raise ValueError('Catalog qualifier ancestor has an invalid identity or payload')
        if '.'in reference and reference.split('.')[1]!=digest(node):
            raise ValueError('Catalog qualifier variant digest does not match its payload')
    for reference,policy in policies.items():
        if not isinstance(reference,str) or not isinstance(policy,dict) or reference!=digest(policy):
            raise ValueError('Catalog qualifier policy digest does not match its payload')
    for row in rows:
        if row.get('domain')!='wardrobe':continue
        refs=row.get('qualifier_ancestry_keys');policy=row.get('pedtype_policy_key')
        if ('qualifier_ancestry'in row or 'pedtype_policy'in row or not isinstance(refs,list) or len(refs)>32
                or any(not isinstance(reference,str) or reference not in ancestors for reference in refs)
                or len(set(refs))!=len(refs) or 'pedtype_policy_key'not in row
                or (policy is not None and (not isinstance(policy,str) or policy not in policies))):
            raise ValueError('Catalog item has missing, ambiguous or invalid qualifier references')
        if refs and identity(ancestors[refs[0]]['key'])!=identity(row.get('native_key')):
            raise ValueError('Catalog item qualifier ancestry starts at another definition')


def identity(value):
    if isinstance(value, bool):
        raise ValueError('Boolean is not an application identity')
    number = int(value, 0) if isinstance(value, str) else value
    if type(number) is not int or not 0 < number <= 0xffffffff:
        raise ValueError('Application identity must be a nonzero unsigned32 value')
    return f'0x{number:08x}'


def text(value, maximum=240):
    if not isinstance(value, str) or not value.strip() or len(value.encode('utf-8')) > maximum or any(ord(c) < 32 or ord(c) == 127 for c in value):
        raise ValueError('Installation metadata needs bounded, nonempty readable text')
    return value


def token(value):
    value = text(value, 128)
    if any(ord(c) > 126 or c.isspace() for c in value):
        raise ValueError('Installation item identifiers must be stable ASCII tokens')
    return value


def verified_bundled_clothing_source(row,*,title_sha256,locale,entries):
    """Exact reviewed display mapping only; this does not qualify application."""
    if not isinstance(row,dict) or not isinstance(entries,dict):return False
    source=row.get('label_source')
    if not isinstance(source,dict):return False
    try:
        key=int(identity(row.get('native_key')),16)
        category=int(identity(row.get('slot',row.get('category'))),16)
    except (ValueError,TypeError):return False
    return (source.get('kind')=='bundled_mapping' and source.get('origin')=='bundled_clothing_mapping'
        and source.get('scope')=='base_garment_key_category' and source.get('title_sha256')==title_sha256
        and source.get('locale')==locale and type(source.get('key'))is int and source['key']==key
        and type(source.get('category'))is int and source['category']==category
        and entries.get((key,category))==row.get('label') and row.get('state_specific_label_verified')is not True
        and row.get('visual_color_verified')is not True)


def load(request):
    path = Path(request['installation_catalog']).resolve()
    with path.open('rb') as stream:
        raw = stream.read((128 << 20) + 1)
    if len(raw) > 128 << 20:
        raise ValueError('Installation catalog exceeds128MiB')
    report = json.loads(raw.decode('utf-8-sig'))
    if report.get('schema') != SCHEMA or report.get('version') != 1:
        raise ValueError('Unsupported installation catalog schema')
    expected = request.get('game_identity', {}).get('title_sha256')
    if not expected or report.get('title_sha256') != expected:
        raise ValueError('Installation catalog belongs to a different executable')
    qualification=(request.get('catalog_mode') == 'qualification' and request.get('qualification_session') is True
        and request.get('disposable_data') is True and report.get('catalog_mode') == 'qualification'
        and report.get('qualification_session') is True and report.get('disposable_data') is True
        and report.get('trainer_ready') is False and report.get('status') == 'qualification'
        and report.get('coverage_complete') is False)
    prepared=(request.get('catalog_mode')=='prepared' and report.get('catalog_mode')=='prepared'
        and report.get('prepared_metadata_only')is True and report.get('status')=='prepared'
        and report.get('coverage_complete')is False and report.get('trainer_ready')is False)
    partial=qualification or prepared
    if request.get('catalog_mode') == 'qualification' and report.get('catalog_mode') != 'qualification':
        raise ValueError('Qualification browsing requires its own catalog generation')
    if report.get('catalog_mode') == 'qualification' and not qualification:
        raise ValueError('Qualification catalogs require an explicit disposable qualification context')
    if report.get('coverage_complete') is not True and not partial:
        raise ValueError('Installation archive/definition coverage is incomplete; repair preparation before launch')
    generation = token(report.get('generation'))
    locale = text(report.get('locale'), 32)
    rows = report.get('items')
    if not isinstance(rows, list) or len(rows) > 1_000_000:
        raise ValueError('Installation item list is missing or unbounded')
    validate_qualifier_provenance(report)
    actual = {domain: {kind: 0 for kind in DISPOSITIONS} for domain in DOMAINS}
    seen = set()
    for row in rows:
        domain, disposition = row.get('domain'), row.get('disposition')
        if domain not in DOMAINS or disposition not in DISPOSITIONS:
            raise ValueError('Every discovered definition needs a domain and disposition')
        item_id = token(row.get('id'))
        if (domain, item_id) in seen:
            raise ValueError('Duplicate installation definition identity')
        seen.add((domain, item_id)); actual[domain][disposition] += 1
    declared = report.get('domains', {})
    for domain in DOMAINS:
        counts = declared.get(domain, {})
        expected_counts = dict(discovered=sum(actual[domain].values()), resolved=actual[domain]['selectable'],
                               unresolved=actual[domain]['unresolved'], non_player=actual[domain]['non_player'])
        if any(type(counts.get(key)) is not int or counts[key] != value for key, value in expected_counts.items()):
            raise ValueError('Installation disposition counts do not account for every definition: ' + domain)
        if expected_counts['unresolved'] and not partial:
            raise ValueError('Installation contains unresolved player definitions: ' + domain)
    return report, {'path': str(path), 'sha256': hashlib.sha256(raw).hexdigest(), 'bytes': len(raw),
                    'generation': generation, 'locale': locale, 'qualification':qualification, 'partial':partial, 'scope': 'Static local definitions, not runtime mutation authority'}


def wardrobe_item(row,*,bundled_names=None,title_sha256=None,locale=None):
    ident = token(row['id']); label = text(row.get('label'))
    if row.get('application_mapped') is False:raise ValueError('Selectable clothing lacks an application mapping')
    label_source = row.get('label_source', {})
    if label_source.get('origin')=='bundled_clothing_mapping':
        if not verified_bundled_clothing_source(row,title_sha256=title_sha256,locale=locale,entries=bundled_names):
            raise ValueError('Selectable clothing does not match its reviewed bundled base-name mapping')
    elif label_source.get('kind') not in ('localized', 'internal_name'):
        raise ValueError('Selectable clothing has no exact localized/internal name provenance')
    if label_source['kind'] == 'internal_name' and row.get('internal_name') != label:
        raise ValueError('Internal-name fallback must preserve the exact game name')
    proof = row.get('proof', {})
    if any(proof.get(key) is not True for key in ('definition_link', 'category_link', 'state_link', 'body_link')):
        raise ValueError('Selectable clothing lacks its exact definition/category/state/body relationship')
    key, state, slot = (identity(row.get(name)) for name in ('native_key', 'state', 'slot'))
    body = row.get('body')
    if body not in ('female', 'male', 'any'):
        raise ValueError('Selectable clothing has no established body classification')
    category_label = text(row.get('category_label', row.get('category')))
    value = dict(id=ident, label=label, item_name=label, label_source=label_source, label_status=label_source['kind'],
                 category=slot, category_label=category_label, category_kind='clothing', body=body,
                 key=key, state=state, kit=key, application_mapped=True, application_blocker='',
                 variant_group=slot+':'+key,variant_group_verified=True,
                 compatible=False, ownership_known=False, owned=False, scene=False, identity_protected=False,
                 availability='prepared_installation', compatibility_status='Exact static definition; current actor/native validation required')
    if proof.get('family_link') is True:
        value.update(family_id=token(row.get('family_id')), family_verified=True)
        if proof.get('variant_link') is True:
            value.update(variant_id=token(row.get('variant_id')), variant_label=text(row.get('variant_label')),
                         variant_verified=True)
    if proof.get('style_link') is True:
        value.update(style_id=token(row.get('style_id')), style_label=text(row.get('style_label')), style_verified=True)
    return value


def query(request):
    report, receipt = load(request)
    selected=[row for row in report['items'] if row['domain']=='wardrobe' and row['disposition']=='selectable']
    bundled_names={}
    if any(row.get('label_source',{}).get('origin')=='bundled_clothing_mapping'for row in selected):
        from projectmandy_catalog.bundled import load as load_bundled
        bundled_names={(int(entry['key'],16),int(entry['category'],16)):entry['label']
            for entry in load_bundled('clothing',title_sha256=report['title_sha256'],locale=report['locale'])}
    def sourced(row):
        source=row.get('label_source',{})
        if not isinstance(source,dict):return False
        if source.get('origin')=='bundled_clothing_mapping':
            return verified_bundled_clothing_source(row,title_sha256=report['title_sha256'],locale=report['locale'],entries=bundled_names)
        if source.get('origin')=='preparation_textstore':
            from projectmandy_catalog.prepared_garment_names import verified_name_source
            return verified_name_source(source,title_sha256=report['title_sha256'],locale=report['locale'],label_key=source.get('key'))
        return bool(source.get('archive') and source.get('entry'))
    if receipt['partial'] and any(row.get('application_mapped')is not True or not sourced(row) for row in selected):
        raise ValueError('Qualification browsing requires fully mapped and sourced ordinary items')
    items = [wardrobe_item(row,bundled_names=bundled_names,title_sha256=report['title_sha256'],locale=report['locale']) for row in selected]
    categories = {}
    styles = {}
    for row in items:
        existing = categories.setdefault(row['category'], {'id': row['category'], 'label': row['category_label'], 'kind': 'clothing'})
        if existing['label'] != row['category_label']:
            raise ValueError('One actual garment slot has conflicting category names')
        if row.get('style_verified'):
            previous = styles.setdefault(row['style_id'], row['style_label'])
            if previous != row['style_label']: raise ValueError('One actual collection has conflicting display names')
    body = request.get('body', 'current')
    if body != 'current': items = [row for row in items if row['body'] in (body, 'any')]
    if request.get('category'): items = [row for row in items if row['category'] == request['category']]
    items.sort(key=lambda row: (row['category_label'], row['label'], row['id']))
    total = len(items); offset = request.get('offset', 0); limit = request.get('limit', 50)
    if type(offset) is not int or offset < 0 or type(limit) is not int or not 1 <= limit <= 50:
        raise ValueError('Invalid prepared catalog page')
    if request.get('_index_build'): offset = 0; limit = max(total, 1)
    page = items[offset:offset + limit]
    from .service import caps
    return dict(status='available' if items else 'verified_empty',
                summary=[f'{total} prepared clothing choices; names and relationships resolved before gameplay.',
                         'Current actor/native qualification, ownership and physical fit remain separate from the static index.'],
                source='full_compatible_catalog', body=body, categories=sorted(categories.values(), key=lambda row: (row['label'], row['id'])),
                items=page, total=total, offset=offset, limit=limit,
                pagination=dict(offset=offset, limit=limit, total_items=total, has_more=offset + len(page) < total),
                caps=caps(bool(items)), provenance=[receipt], catalog_id=receipt['sha256'],
                catalog_complete=not receipt['partial'],trainer_ready=not receipt['partial'],
                qualification=receipt['qualification'])
