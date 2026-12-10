"""Original typed garment-definition mapper; no names, assets or catalogs ship.

Field identities describe the decoded metadata schema. The parent/state/body
relationships are kept explicitly so a missing ancestor is never guessed.
"""
from __future__ import annotations
import copy
import hashlib
import json
import re
from . import pedtype as policy_rules

LEAF_STRUCT = 'f795e8ba'
STATE_STRUCT = '37e52277'
KEY = '65121749'
PARENT = '080eec39'
CATEGORY = 'b53667be'
STATES = 'ebacf18c'
STATE_KEY = '3eaddcd7'
QUALIFIERS = '12f85293'
QUALIFIER_TYPE = '6098a50e'
QUALIFIER_VALUES = '063fa3f2'
PEDTYPE = 0x3a57a0fc
FEMALE = 0x6d155a1b
MALE = 0x1c2b2213


def u32(value, *, zero=False):
    if isinstance(value, str):
        value = int(value, 16) if value.startswith('0x') or len(value) == 8 else int(value)
    if type(value) is not int or not (0 if zero else 1) <= value <= 0xffffffff:
        raise ValueError('Expected an exact unsigned32 metadata identity')
    return value


def hx(value): return f'0x{value:08x}'


def qualifiers(node):
    records = node.get(QUALIFIERS, [])
    if not isinstance(records, list) or len(records) > 256:
        raise ValueError('Unbounded garment qualifier list')
    result = {}
    for record in records:
        if not isinstance(record, dict): raise ValueError('Invalid garment qualifier record')
        kind = u32(record.get(QUALIFIER_TYPE))
        values = record.get(QUALIFIER_VALUES)
        if not isinstance(values, list) or len(values) > 256:
            raise ValueError('Garment qualifier values are not a bounded list')
        values = [u32(value, zero=True) for value in values]
        if kind in result and result[kind] != values:
            raise ValueError('One garment qualifier has conflicting values')
        result[kind] = values
    return result


def collect(document, source):
    """Return actual leaf definitions, not key/state reference-only structures."""
    source = dict(source)
    if not isinstance(source.get('archive'), str) or not isinstance(source.get('entry'), str):
        raise ValueError('Decoded garment metadata requires its archive/entry provenance')
    root = document.get('root', document)
    stack = [('', root)]; result = []; visited = 0
    while stack:
        path, node = stack.pop(); visited += 1
        if visited > 2_000_000: raise ValueError('Typed garment metadata exceeds its node bound')
        if isinstance(node, dict):
            if node.get('_struct') == LEAF_STRUCT:
                key, parent, category = u32(node.get(KEY)), u32(node.get(PARENT), zero=True), u32(node.get(CATEGORY), zero=True)
                own_states = node.get(STATES)
                if not isinstance(own_states, list) or len(own_states) > 128:
                    raise ValueError('Garment state definitions are missing or unbounded')
                states = []; state_rows = []; seen = set()
                for state in own_states:
                    if not isinstance(state, dict) or state.get('_struct') != STATE_STRUCT:
                        raise ValueError('Garment state does not use the proved typed state structure')
                    state_key = u32(state.get(STATE_KEY))
                    if state_key in seen: raise ValueError('Duplicate state in one garment definition')
                    seen.add(state_key); states.append(state_key)
                    state_rows.append(dict(key=state_key, qualifiers=qualifiers(state), resource=copy.deepcopy(state.get('e7cb9e1b'))))
                tags = qualifiers(node)
                result.append(dict(key=key, parent=parent, category=category, own_states=states,
                    own_pedtype_values=tags.get(PEDTYPE), qualifiers={hx(kind): values for kind, values in tags.items()},
                    state_rows=state_rows, source_asset=dict(source, object_path=path), schema=LEAF_STRUCT))
            for name, value in node.items():
                if isinstance(value, (dict, list)): stack.append((path + '/' + name, value))
        elif isinstance(node, list):
            stack.extend((path + '/' + str(i), value) for i, value in enumerate(node) if isinstance(value, (dict, list)))
    return result


def resolve(definitions, *, pedtype_policy=None):
    """Resolve states and qualified qualifier inheritance without actor authority.

    This produces routing evidence only. Labels, native ItemId aliases,
    physical fit and current-process mutation authority are not manufactured.
    """
    rows = {}; sources = {}; conflicts = set()
    resource_variants = set()
    def routing(row):
        pedtypes = row.get('own_pedtype_values')
        return row['parent'], row['category'], tuple(sorted(row['own_states'])), None if pedtypes is None else tuple(sorted(pedtypes))
    for definition in definitions:
        key = u32(definition.get('key'))
        if key in rows:
            if routing(rows[key]) != routing(definition): conflicts.add(key)
            elif rows[key].get('state_rows') != definition.get('state_rows') or rows[key].get('qualifiers') != definition.get('qualifiers'):
                resource_variants.add(key)
        else: rows[key] = definition
        sources.setdefault(key, []).append(definition.get('source_asset'))
    output = []
    for key, definition in sorted(rows.items()):
        current = key; visited = set(); states = {}; pedtypes = None; assignments = []; blockers = []; category = definition['category']; category_source = key if category else None
        while current:
            if current in visited or len(visited) >= 32:
                blockers.append('Cyclic or excessive garment ancestry'); break
            visited.add(current)
            if current in conflicts:
                blockers.append('Conflicting definitions for one garment key'); break
            ancestor = rows.get(current)
            if ancestor is None:
                blockers.append('Missing ancestor ' + hx(current)); break
            for state in ancestor['own_states']: states.setdefault(u32(state), current)
            if not category and ancestor['category']: category = ancestor['category']; category_source = current
            assignments.append(dict(key=hx(current), qualifiers=copy.deepcopy(ancestor.get('qualifiers', {}))))
            own = ancestor.get('own_pedtype_values')
            if own is not None:
                if pedtypes is None: pedtypes = list(own)
                elif policy_rules.qualified(pedtype_policy) and pedtype_policy['mode'] in (0, 3):
                    pedtypes.extend(own)
            current = u32(ancestor['parent'], zero=True)
        body_values = set(pedtypes or [])
        chain_complete = not any('ancestor' in why or 'ancestry' in why or 'Conflicting' in why for why in blockers)
        body = policy_rules.body(body_values, pedtype_policy, chain_complete)
        if not category: blockers.append('No resolved garment category')
        if not states: blockers.append('No resolved garment state')
        if not policy_rules.qualified(pedtype_policy): blockers.append('Qualified pedtype property policy is unavailable')
        if body == 'unknown': blockers.append('No supported player body assignment')
        output.append(dict(key=key, parent=definition['parent'], category=category,declared_category=definition['category'],category_source=category_source,
            state_keys=sorted(states), state_sources={hx(state): hx(owner) for state, owner in states.items()},
            pedtype_values=sorted(body_values), body=body, ancestry_complete=chain_complete,
            qualifier_ancestry=assignments, pedtype_policy=pedtype_policy,
            supported_body_excluded=bool(policy_rules.qualified(pedtype_policy) and pedtype_policy['mode'] != 2 and chain_complete and body_values and not body_values.intersection({FEMALE, MALE})),
            source_asset=definition['source_asset'], sources=sources[key], qualifiers=definition['qualifiers'],
            state_rows=definition['state_rows'], blockers=blockers,
            multiple_resource_variants=key in resource_variants,
            proof=dict(definition_link=key not in conflicts, category_link=bool(category), state_link=bool(states), body_link=body != 'unknown')))
    return output


class _QualifierProvenance:
    """Store immutable ancestor/policy evidence once, without merging variants."""
    def __init__(self):
        self.ancestors={};self.policies={}

    def add(self, ancestry, policy):
        if not isinstance(ancestry,list) or len(ancestry)>32:
            raise ValueError('Garment qualifier ancestry exceeds its bound')
        refs=[]
        for ancestor in ancestry:
            if not isinstance(ancestor,dict):raise ValueError('Garment qualifier ancestor must be an object')
            key=hx(u32(ancestor.get('key')))
            reference=key
            existing=self.ancestors.get(reference)
            if existing is not None and existing!=ancestor:
                encoded=json.dumps(ancestor,ensure_ascii=False,allow_nan=False,sort_keys=True,separators=(',',':')).encode('utf-8')
                reference=key+'.'+hashlib.sha256(encoded).hexdigest()
            if reference not in self.ancestors:self.ancestors[reference]=copy.deepcopy(ancestor)
            refs.append(reference)
        if len(self.ancestors)>262144:raise ValueError('Garment qualifier provenance exceeds its node bound')
        policy_ref=None
        if policy is not None:
            encoded=json.dumps(policy,ensure_ascii=False,allow_nan=False,sort_keys=True,separators=(',',':')).encode('utf-8')
            policy_ref=hashlib.sha256(encoded).hexdigest()
            if policy_ref not in self.policies:self.policies[policy_ref]=copy.deepcopy(policy)
        return refs,policy_ref

    def document(self):
        return dict(schemaVersion=1,ancestors=self.ancestors,policies=self.policies)


def deduplicate_qualifier_provenance(items):
    """Convert an existing private ledger in place; preserve every item outcome."""
    provenance=_QualifierProvenance()
    for row in items:
        if row.get('domain')!='wardrobe':continue
        if 'qualifier_ancestry_keys'in row or 'pedtype_policy_key'in row:
            raise ValueError('Ledger qualifier provenance is already referenced')
        refs,policy_ref=provenance.add(row.get('qualifier_ancestry',[]),row.get('pedtype_policy'))
        row.pop('qualifier_ancestry',None);row.pop('pedtype_policy',None)
        row.update(qualifier_ancestry_keys=refs,pedtype_policy_key=policy_ref)
    return provenance.document()


def finalize(leaves, itemdb, labels, category_info, *, title_sha256=None, locale=None):
    """Join prepared definitions through exact native aliases to local text.

    `leaves` are the read-only preparation registry rows, not current-actor
    authority. `labels` contains locally decoded text and archive provenance.
    Non-clothing definitions are returned separately, not called non-player.
    Every clothing leaf/state remains represented even when its name or exact
    alias is missing. Similar names never establish families or color variants.
    """
    if (not isinstance(leaves, list) or len(leaves) > 50000 or
            not isinstance(itemdb, dict) or itemdb.get('schema') != 'ProjectMandy.ItemDefinitions' or
            itemdb.get('version') != 1 or itemdb.get('complete') is not True or
            itemdb.get('read_only') is not True or not callable(category_info) or
            not isinstance(labels, dict)):
        raise ValueError('Complete bounded preparation definitions and local label metadata are required')
    items = itemdb.get('items')
    if not isinstance(items, list) or len(items) > 131072:
        raise ValueError('Unbounded prepared ItemId definitions')
    bundled_names={}
    if isinstance(title_sha256,str) and re.fullmatch('[0-9a-f]{64}',title_sha256) and isinstance(locale,str):
        from .bundled import load as load_bundled
        bundled_names={(int(entry['key'],16),int(entry['category'],16)):entry['label']
            for entry in load_bundled('clothing',title_sha256=title_sha256,locale=locale)}
    aliases = {}; seen_items = set()
    for item in items:
        ident = u32(item.get('item_key'))
        if ident in seen_items: raise ValueError('Duplicate prepared ItemId definition')
        seen_items.add(ident)
        pairs = item.get('appearance_pairs')
        if not isinstance(pairs, list) or len(pairs) > 256:
            raise ValueError('Unbounded exact appearance alias list')
        seen_pairs = set()
        for pair in pairs:
            key, state = u32(pair.get('native_key'), zero=True), u32(pair.get('state'), zero=True)
            owner = pair.get('native_owner')
            if type(owner) is not int or not 0 <= owner <= 255:
                raise ValueError('Invalid native appearance registry owner')
            identity = key, state, owner
            if identity in seen_pairs: raise ValueError('Duplicate exact appearance alias')
            seen_pairs.add(identity)
            aliases.setdefault((key, state), []).append((ident, owner, item))

    def localized(value):
        if value is None: return None
        key = u32(value)
        record = labels.get(key, labels.get(hx(key), labels.get(f'{key:08x}')))
        if not isinstance(record, dict): return None
        text, source = record.get('text'), record.get('source')
        from .prepared_garment_names import verified_name_source
        qualified_source = isinstance(source, dict) and (
            bool(source.get('archive') and source.get('entry')) or
            verified_name_source(source, title_sha256=title_sha256, locale=locale, label_key=key))
        if (not isinstance(text, str) or not text or text != text.strip() or
                not text.isprintable() or len(text.encode('utf-8')) > 240 or not qualified_source):
            return None
        return text, dict(source, kind='localized',
            key=key if source.get('origin') == 'preparation_textstore' else hx(key))

    output = []; out_of_scope = []; seen_leaves = set(); used_aliases = set();provenance=_QualifierProvenance()
    for leaf in leaves:
        key, category = u32(leaf.get('key')), u32(leaf.get('category'), zero=True)
        if key in seen_leaves: raise ValueError('Duplicate prepared garment leaf')
        seen_leaves.add(key)
        info = category_info(category)
        if not isinstance(info, dict): raise ValueError('Category classifier did not return a record')
        if info.get('kind') == 'identity':
            out_of_scope.append(dict(native_key=hx(key), category=hx(category),
                reason='Protected identity definition; not an ordinary clothing selection'))
            continue
        states = leaf.get('state_keys')
        if not isinstance(states, list) or len(states) > 262144:
            raise ValueError('Missing or unbounded resolved garment state list')
        states = [u32(value) for value in states]
        if len(set(states)) != len(states): raise ValueError('Duplicate resolved garment state')
        ancestry_keys,policy_key=provenance.add(leaf.get('qualifier_ancestry',[]),leaf.get('pedtype_policy'))
        qualifier_metadata_verified = not (leaf.get('metadata_complete') is False
            or leaf.get('qualifier_lookup_verified') is False or leaf.get('record_snapshot_verified') is False)
        # A leaf without states is still an accounted unresolved definition.
        for state in states or [0]:
            linked = aliases.get((key, state), [])
            for ident, owner, item in linked or [(None, None, None)]:
                blockers = []
                if info.get('kind') != 'clothing' or not category:
                    blockers.append('Definition category is not a positively classified garment slot')
                if not state: blockers.append('Definition has no resolved garment state')
                if leaf.get('ancestry_complete') is not True:
                    blockers.append('Garment parent/state ancestry is incomplete')
                # Registered rows can be stably enumerated while an exact
                # qualifier payload is unavailable. Presence is not authority
                # to apply that item, even if a body label was supplied.
                if not qualifier_metadata_verified:
                    blockers.append('Garment qualifier metadata is unresolved or unverified')
                body = leaf.get('body')
                if body not in ('female', 'male', 'any'):
                    blockers.append('Definition has no proved supported player body assignment')
                name = qualifier = None; label_source = None;name_blockers=[];bundled_label=False
                if item is None:
                    # ItemId aliases establish inventory/name relationships;
                    # direct composition consumes the independently registered
                    # leaf key/state/category instead. Missing names still keep
                    # this row out of ordinary selectable browsing.
                    name_blockers.append('No exact garment display-name relationship is resolved')
                else:
                    used_aliases.add((ident, key, state, owner))
                    if owner != 0:
                        name_blockers.append('Alias belongs to another native appearance registry owner')
                    name_record = localized(item.get('primary_label_key')) if owner==0 else None
                    if name_record: name, label_source = name_record
                    else: name_blockers.append('Exact ItemId primary label is not resolved in the selected locale')
                    values = item.get('qualifier_labels', {}).get('0x73186832', [])
                    if values:
                        qualifier_record = localized(values[0])
                        if qualifier_record: qualifier = qualifier_record[0]
                        else: name_blockers.append('Exact ItemId qualifier label is not resolved in the selected locale')
                if name is None and (key,category)in bundled_names:
                    name=bundled_names[(key,category)];qualifier=None;name_blockers=[];bundled_label=True
                    label_source=dict(kind='bundled_mapping',origin='bundled_clothing_mapping',
                        scope='base_garment_key_category',key=key,category=category,
                        title_sha256=title_sha256,locale=locale)
                blockers.extend(name_blockers)
                label = name + (' — ' + qualifier if qualifier else '') if name else None
                if label and len(label.encode('utf-8')) > 240:
                    blockers.append('Resolved item label exceeds the display text bound')
                category_label = info.get('label')
                if not isinstance(category_label, str) or not category_label or category_label.startswith('0x'):
                    blockers.append('Actual garment category has no readable name')
                token = f'wardrobe:{hx(key)}:{hx(state)}' + (f':{hx(ident)}:{owner}' if ident else '')
                composition_mapped=bool(qualifier_metadata_verified and leaf.get('ancestry_complete')is True
                    and info.get('kind')=='clothing' and category and state and body in ('female','male','any'))
                row = dict(id=token, domain='wardrobe', native_key=hx(key), state=hx(state),
                    slot=hx(category), category=hx(category), category_label=category_label,
                    body=body, label=label, label_source=label_source,
                    definition_source=dict(kind='preparation_registry', native_key=hx(key)),
                    native_item_id=hx(ident) if ident else None,
                    application_route='appearance_leaf',application_mapped=composition_mapped,
                    disposition='non_player' if qualifier_metadata_verified and leaf.get('supported_body_excluded') is True and policy_rules.qualified(leaf.get('pedtype_policy')) and leaf.get('ancestry_complete') is True and info.get('kind') == 'clothing' else 'unresolved' if blockers else 'selectable', blockers=blockers,
                    pedtype_values=leaf.get('pedtype_values', []), qualifier_ancestry_keys=ancestry_keys,
                    metadata_errors=copy.deepcopy(leaf.get('metadata_errors', [])),
                    pedtype_policy_key=policy_key,
                    proof=dict(definition_link=True, category_link=info.get('kind') == 'clothing' and bool(category),
                        state_link=bool(state), body_link=qualifier_metadata_verified and body in ('female', 'male', 'any'),
                        composition_link=composition_mapped,
                        item_alias_link=item is not None and owner == 0,
                        family_link=False, variant_link=False, style_link=False))
                if qualifier: row['item_qualifier_label'] = qualifier
                if bundled_label:row.update(label_scope='base_garment_key_category',state_specific_label_verified=False,visual_color_verified=False)
                output.append(row)
                if len(output) > 262144: raise ValueError('Prepared garment expansion exceeds its item bound')
    unmatched = [dict(native_item_id=hx(ident), native_key=hx(key), state=hx(state), native_owner=owner)
        for (key, state), links in aliases.items() for ident, owner, _ in links
        if (ident, key, state, owner) not in used_aliases]
    return dict(items=output, out_of_scope=out_of_scope, unmatched_aliases=unmatched,qualifier_provenance=provenance.document(),
        counts=dict(discovered=len(output), resolved=sum(row['disposition'] == 'selectable' for row in output),
            unresolved=sum(row['disposition'] == 'unresolved' for row in output), non_player=sum(row['disposition'] == 'non_player' for row in output)),
        complete=not any(row['disposition'] == 'unresolved' for row in output))
