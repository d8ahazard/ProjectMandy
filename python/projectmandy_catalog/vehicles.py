"""Resolve vehicle metadata through explicit installation/preparation links.

Only reviewed structure/field identities are constants. No vehicle names,
models, class enum order, recovered dictionaries or item tables are shipped.
Full64 model references are not converted from32-bit names. Preparation may
provide read-only model-info relationships; those are metadata, never reusable
process addresses or permission to invoke a gameplay mutation.
"""
from __future__ import annotations

from collections import defaultdict
from hashlib import sha256
import json

DEFINITION = 'e59aa857'
MODEL_REFERENCE = 'd9660a3b'
MODEL_NAME = '0b939623'
GAME_NAME = '120e5836'
VEHICLE_CLASS = '886c418d'
CLASS_ENUM = '320e22c4'
MAX_NODES = 2_000_000
MAX_RECORDS = 100_000


def _integer(value, bits, *, zero=False):
    if type(value) is str:
        if value.startswith('0x'):
            value = int(value, 16)
        elif len(value) == bits // 4 and all(c in '0123456789abcdefABCDEF' for c in value):
            value = int(value, 16)
        else:
            raise ValueError('Metadata identity is not an exact hexadecimal value')
    if type(value) is not int or not (0 if zero else 1) <= value < 1 << bits:
        raise ValueError(f'Metadata identity is not unsigned{bits}')
    return value


def _source(value, *, path=None):
    if not isinstance(value, dict): raise ValueError('Vehicle metadata requires source provenance')
    # Addresses/process identities and arbitrary nested records never become
    # persistent source metadata, even if a caller's export also contains them.
    result = {k: v for k, v in value.items() if k in (
        'archive', 'entry', 'object_path', 'kind', 'path', 'record', 'reader', 'schema'
    ) and isinstance(v, str) and 0 < len(v) <= 4096}
    if not (('archive' in result and 'entry' in result) or ('path' in result and 'record' in result)):
        raise ValueError('Vehicle metadata source needs archive/entry or export path/record')
    if path is not None: result['object_path'] = path
    return result


def _record_id(record):
    key = record.get('model_key')
    if key is not None:
        try: return f'vehicle:{_integer(key, 64):016x}'
        except (ValueError, TypeError): pass
    identity = dict(schema=record.get('schema'), source=record.get('source'),
                    model_name=record.get('model_name'))
    return 'vehicle-definition:' + sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()[:24]


def collect(document, source):
    """Collect confirmed definition and full64 model-reference structures.

    New-format PSO files can have no decoded root yet still expose their typed
    object blocks. Inspect each block once, rather than counting repeated root
    projections as additional definitions. Generic ModelName predicates and
    VehicleClass condition expressions are deliberately not vehicle records.
    """
    source = _source(source)
    objects = document.get('objects')
    def object_schema(key):
        if not isinstance(key,str):return None
        text=key.lower().removeprefix('0x')
        if len(text)not in (8,16)or any(c not in '0123456789abcdef'for c in text):return None
        return f'{int(text,16)&0xffffffff:08x}'
    initial = {key:value for key,value in objects.items()if object_schema(key)in(DEFINITION,MODEL_REFERENCE)} if isinstance(objects, dict) else document.get('root')
    stack = [('', initial)]; rows = []; visited = 0
    while stack:
        path, node = stack.pop(); visited += 1
        if visited > MAX_NODES: raise ValueError('Vehicle metadata exceeds the node bound')
        if isinstance(node, dict):
            schema = node.get('_struct')
            if schema in (DEFINITION, MODEL_REFERENCE):
                record = dict(schema=schema, source=_source(source, path=path))
                if schema == DEFINITION:
                    record.update(model_name=node.get(MODEL_NAME), game_name_key=node.get(GAME_NAME),
                                  class_value=node.get(VEHICLE_CLASS), class_enum=CLASS_ENUM,
                                  kind='definition')
                else:
                    record.update(model_key=node.get(MODEL_NAME), kind='model_reference')
                rows.append(record)
                if len(rows) > MAX_RECORDS: raise ValueError('Vehicle metadata exceeds the record bound')
            for key, value in node.items():
                if isinstance(value, (dict, list)): stack.append((path + '/' + key, value))
        elif isinstance(node, list):
            stack.extend((path + '/' + str(i), value) for i, value in enumerate(node) if isinstance(value, (dict, list)))
    return rows


def _label(key, labels):
    candidate = labels.get(key)
    if not isinstance(candidate, dict) or not isinstance(candidate.get('text'), str): return None
    text = candidate['text'].strip()
    if not text or len(text) > 512 or any(ord(c) < 32 for c in text): return None
    if not isinstance(candidate.get('source'), dict) or not candidate['source']: return None
    return text, dict(candidate['source'])


def resolve(records, labels, *, model_registry=None, model_bindings=(), class_names=None):
    """Resolve preparation-owned model-info links and verified class labels.

    `model_bindings` is a sequence of read-only relationships exported by a
    qualified preparation reader: {model_key:u64, model_name:str, model_type:5,
    game_name_key:u32, class_value:int, class_enum:'320e22c4', source:{...}}.
    A bare registry key census is insufficient to invent its other fields.

    `class_names` maps actual enum values to {enum:'320e22c4', text, source}.
    Neither class numbers nor model-name hashes imply a readable category.
    Missing relationships remain explicit blockers. No mutation authority is
    returned; the next gameplay process must qualify the selected model again.
    """
    records = list(records); bindings = list(model_bindings); class_names = class_names or {}
    if model_registry is not None:
        if (not isinstance(model_registry, dict) or model_registry.get('status') != 'registered_vehicle_census'
            or model_registry.get('registered_complete') is not True or not isinstance(model_registry.get('rows'), list)):
            raise ValueError('A complete read-only registered vehicle census is required')
        for row in model_registry['rows']:
            if not isinstance(row, dict) or row.get('model_type') != 5:
                raise ValueError('Vehicle census contains an unclassified model')
            key = _integer(row.get('key'), 64)
            bindings.append(dict(model_key=key, model_type=5,
                                 source=dict(kind='preparation-model-registry', path='model_registry', record=f'{key:016x}')))
    if len(records) > MAX_RECORDS or len(bindings) > MAX_RECORDS:
        raise ValueError('Vehicle resolver record bound exceeded')
    by_name = defaultdict(list); by_key = defaultdict(list)
    for binding in bindings:
        if not isinstance(binding, dict): raise ValueError('Invalid prepared model-info relationship')
        key = _integer(binding.get('model_key'), 64)
        source = _source(binding.get('source'))
        row = dict(binding, model_key=key, source=source)
        by_key[key].append(row)
        name = row.get('model_name')
        if isinstance(name, str) and name and len(name) <= 256: by_name[name].append(row)

    from .model_names import model_key as name_key
    groups = defaultdict(list)
    for raw in records:
        record = dict(raw); record['source'] = _source(record.get('source'))
        if record.get('kind') == 'definition' and isinstance(record.get('model_name'), str):
            candidates = by_name.get(record['model_name'], ())
            keys = {row['model_key'] for row in candidates if row.get('model_type') == 5}
            if len(keys) == 1: record['model_key'] = next(iter(keys))
            else:
                # The installed name's full64 hash must itself be a registered vehicle.
                try: hashed = name_key(record['model_name'])
                except ValueError: hashed = None
                if hashed is not None and {row.get('model_type') for row in by_key.get(hashed, ())} == {5}:
                    record['model_key'] = hashed
        groups[_record_id(record)].append(record)
    # Registered exported definitions are also discovered records; retaining
    # them avoids dropping a vehicle just because an offline reference is absent.
    for key, rows in by_key.items():
        for row in rows:
            definition = all(name in row for name in ('model_name', 'game_name_key', 'class_value', 'class_enum'))
            groups[f'vehicle:{key:016x}'].append(dict(row, kind='prepared_definition' if definition else 'model_reference',
                                                    schema='prepared-model-info' if definition else 'prepared-model-registry'))

    output = []
    for identity, candidates in sorted(groups.items()):
        blockers = []; sources = []; seen_sources = set()
        item = dict(id=identity, domain='vehicles', application_mapped=False,
                    proof=dict(definition_link=False, category_link=False, model_link=False))
        for row in candidates:
            source = row['source']; token = json.dumps(source, sort_keys=True)
            if token not in seen_sources: sources.append(source); seen_sources.add(token)
        item['sources'] = sources; item['discovered_records'] = len(candidates)
        # These are reference slots, not usable item definitions. A null slot
        # cannot be submitted to the nonzero full64 model API.
        if all(row.get('kind') == 'model_reference' and row.get('schema') == MODEL_REFERENCE
               and row.get('model_key') in (0, '0000000000000000', '0x0000000000000000') for row in candidates):
            item.update(disposition='non_player', blockers=['Null model-reference slot is not a spawnable item'])
            output.append(item); continue
        model_keys = set()
        for row in candidates:
            if row.get('model_key') is not None:
                try: model_keys.add(_integer(row['model_key'], 64))
                except (ValueError, TypeError): blockers.append('Invalid full64 model reference')
        bound = by_key.get(next(iter(model_keys)), ()) if len(model_keys) == 1 else ()
        if len(model_keys) != 1:
            blockers.append('Exact full64 model-info relationship is absent or ambiguous')
        else:
            key = next(iter(model_keys)); item['model_key'] = key
            kinds = {row.get('model_type') for row in bound}
            if kinds == {5}: item['proof']['model_link'] = True
            elif bound and len(kinds) == 1 and all(type(kind) is int for kind in kinds):
                if any(row.get('kind') == 'definition' for row in candidates):
                    blockers.append('Vehicle definition conflicts with the prepared non-vehicle model type')
                else:
                    item.update(disposition='non_player', blockers=['Prepared model-info identifies a non-vehicle model'])
                    output.append(item); continue
            else: blockers.append('Registered vehicle model-type relationship is unresolved')

        definitions = [r for r in candidates if r.get('kind') in ('definition', 'prepared_definition')]
        values = set()
        for row in definitions:
            try:
                name = row.get('model_name')
                if not isinstance(name, str) or not name or len(name) > 256 or any(ord(c) < 32 for c in name):
                    raise ValueError('Invalid internal model name')
                label_key = _integer(row.get('game_name_key'), 32, zero=True)
                category = row.get('class_value')
                if type(category) is not int or not 0 <= category <= 0xffffffff or row.get('class_enum') != CLASS_ENUM:
                    raise ValueError('Invalid vehicle-class relationship')
                values.add((name, label_key, category))
            except (ValueError, TypeError): blockers.append('Vehicle definition naming/category fields are incomplete')
        if len(values) != 1:
            blockers.append('Vehicle definition/name/class relationship is absent or conflicting')
        else:
            name, label_key, category = next(iter(values)); item.update(internal_name=name, game_name_key=label_key,
                                                                       vehicle_class=category, vehicle_class_enum=CLASS_ENUM)
            item['proof']['definition_link'] = True
            if label_key:
                label = _label(label_key, labels)
                if label: item.update(label=label[0], label_source=dict(label[1], kind='localized', key=label_key))
                else: blockers.append('Vehicle display-name localization relationship is unresolved')
            else:
                item.update(label=name.replace('_', ' '), label_source=dict(kind='exact_internal', sources=sources))
            category_name = class_names.get(category)
            if isinstance(category_name, dict) and category_name.get('enum') == CLASS_ENUM:
                label = _label(category, {category: category_name})
                if label:
                    item.update(category=label[0], category_source=label[1]); item['proof']['category_link'] = True
            if not item['proof']['category_link']:
                blockers.append('Actual vehicle-class enum has no verified display category')
        item['application_mapped'] = all(item['proof'].values())
        item.update(disposition='unresolved' if blockers else 'selectable', blockers=list(dict.fromkeys(blockers)))
        output.append(item)
    return output


def class_labels(labels, *, limit=64):
    """Localized class names from the installation's own VEH_CLASS_<n> text entries."""
    from .weapons import joaat
    result = {}
    for value in range(limit):
        label = _label(joaat(f'veh_class_{value}'), labels)
        if label: result[value] = dict(enum=CLASS_ENUM, text=label[0], source=dict(label[1], key=f'VEH_CLASS_{value}'))
    return result


def browser_candidates(registry, names, *, title_sha256):
    """Named streaming candidates, independent of strict definition coverage.

    Full64 installed-name hashing plus a measured registered type5 predicate
    establish display identity only. The existing native streaming/creation
    qualification remains mandatory for every selected candidate. Missing class
    metadata uses a presentation bucket; it never invents a game class value.
    """
    from .model_names import model_key
    if registry is None:return []
    if names is None:names=dict(rows=[],unresolved=[])
    if (not isinstance(registry,dict) or registry.get('schema')!='ProjectMandy.RegisteredVehicles'
            or registry.get('version')!=1 or registry.get('title_sha256')!=title_sha256
            or registry.get('registered_complete')is not True or registry.get('read_only')is not True
            or registry.get('no_native_calls')is not True or not isinstance(registry.get('items'),list)
            or len(registry['items'])>MAX_RECORDS or not isinstance(names,dict)
            or not isinstance(names.get('rows'),list) or len(names['rows'])>MAX_RECORDS):
        raise ValueError('Vehicle browser requires bounded, matching read-only registered metadata')
    registered=set()
    for row in registry['items']:
        if not isinstance(row,dict) or type(row.get('model_type'))is not int or row['model_type']!=5:
            raise ValueError('Vehicle browser registry contains an unqualified model kind')
        key=_integer(row.get('model_key'),64)
        if key in registered:raise ValueError('Vehicle browser registry repeats a full64 model identity')
        registered.add(key)
    unresolved=names.get('unresolved',[])
    if not isinstance(unresolved,list) or len(unresolved)>MAX_RECORDS:
        raise ValueError('Vehicle browser unresolved names exceed their bound')
    blocked=set()
    for row in unresolved:
        if not isinstance(row,dict):raise ValueError('Vehicle browser unresolved name is invalid')
        # Missing local XML naming can use reviewed bundled facts. Conflicting
        # or otherwise rejected local naming cannot be repaired by a fallback.
        if row.get('reason')!='No exact installed model reference':
            blocked.add(_integer(row.get('key'),64))
    candidates=defaultdict(list)
    for row in names['rows']:
        if not isinstance(row,dict):raise ValueError('Vehicle browser contains an invalid installed name')
        key=_integer(row.get('key'),64);name=row.get('internal_name')
        if key not in registered or key in blocked:continue
        if not isinstance(name,str) or model_key(name)!=key:
            raise ValueError('Vehicle browser name does not match its registered full64 identity')
        sources=row.get('sources')
        if not isinstance(sources,list) or not sources or len(sources)>4096:
            raise ValueError('Vehicle browser name lacks bounded installed provenance')
        # Keep the source proof, without copying arbitrary process fields.
        source=[_source(value)for value in sources]
        candidates[key].append((name.lower(),source,'installation'))
    from .bundled import load as bundled_mappings
    categories={}
    for row in bundled_mappings('vehicles',title_sha256=title_sha256):
        key=_integer(row.get('key'),64);name=row.get('name')
        # The reviewed table supplies broad model-kind grouping only. It is
        # independent of both local naming and strict localized class coverage.
        if key in registered and isinstance(name,str) and model_key(name)==key:
            if row.get('category') is not None:
                category=row.get('category');basis=row.get('category_basis');kind=row.get('model_kind')
                if (not isinstance(category,str) or not category or len(category)>64
                    or not isinstance(basis,str) or not basis or len(basis)>256
                    or type(kind)is not int or not 0<=kind<=65535):
                    raise ValueError('Bundled vehicle grouping lacks measured model-kind provenance')
                categories[key]=(name.lower(),category,basis,kind)
        if key not in registered or key in blocked or key in candidates:continue
        if not isinstance(name,str) or model_key(name)!=key:
            raise ValueError('Bundled vehicle name does not match its registered full64 identity')
        candidates[key].append((name.lower(),[],'bundled'))
    result=[]
    for key,rows in sorted(candidates.items()):
        if len({name for name,_,_ in rows})!=1:continue
        name=rows[0][0];label=name.replace('_',' ')
        if len(label)>120:label=label[:117]+'...'
        grouping=categories.get(key)
        if grouping is not None and grouping[0]!=name:grouping=None
        result.append(dict(kind='vehicle',key=f'0x{key:016X}',label=label,
            category=grouping[1]if grouping else'Unclassified vehicles',source='Reviewed model-name mapping and measured registered vehicle identity',
            label_basis='Exact model-name/full64 relationship; current-session streaming and creation checks required',
            category_basis=grouping[2]if grouping else'Presentation bucket only; actual vehicle class is unresolved',
            model_kind=grouping[3]if grouping else None,category_scope='model-kind'if grouping else'unclassified',
            internal_name=name,name_origin=rows[0][2],model_type_verified=True,category_verified=grouping is not None,
            spawn_candidate=True,requires_runtime_qualification=True))
    return result
