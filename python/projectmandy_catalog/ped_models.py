"""Installed ped definitions, reviewed display mappings and observed aliases."""
from __future__ import annotations
import re
import xml.etree.ElementTree as ET

PED_SCHEMA=0xeb66d086 # CPedModelInfo__InitData, field identifiers are interoperability constants.
KEY_FIELD='e91fa78e';NAME_FIELD='acec22be';MODEL_FIELD='fb5833a9'
SPECIES_FIELD='3295e70b'

def _species(value):
    if isinstance(value,str):value=int(value,16)if value.lower().startswith('0x')or re.fullmatch('[0-9a-fA-F]{8}',value)else int(value)
    if type(value)is not int or not 0<=value<1<<32:raise ValueError('Invalid species identity width')
    return value

def _schema(value):
    return int(value[-8:],16)if isinstance(value,str)and re.fullmatch('[0-9a-fA-F]{8}|[0-9a-fA-F]{16}',value)else None

def _integer(value,bits):
    if isinstance(value,str):
        if value.lower().startswith('0x'):value=int(value,16)
        elif re.fullmatch('[0-9a-fA-F]{16}',value):value=int(value,16)
        else:raise ValueError('Unsupported model identity encoding')
    if type(value)is not int or not 0<value<1<<bits:raise ValueError('Invalid model identity width')
    return value

def name_key(name):
    if not isinstance(name,str)or not re.fullmatch('[A-Za-z0-9_]{1,128}',name):raise ValueError('An exact installed model identifier is required')
    h=0
    for byte in name.lower().encode('ascii'):
        h=(h+byte)&0xffffffff;h=(h+(h<<10))&0xffffffff;h^=h>>6
    h=(h+(h<<3))&0xffffffff;h^=h>>11
    return(h+(h<<15))&0xffffffff

def species_references(data,source):
    """Exact installed species identifiers, never model/breed names."""
    if not isinstance(data,bytes)or len(data)>2<<20:raise ValueError('Species XML exceeds its bounded input')
    if b'<!DOCTYPE' in data.upper()or b'<!ENTITY' in data.upper():raise ValueError('External/entity declarations are not species metadata')
    root=ET.fromstring(data)
    if root.tag!='CAnimalAnimationContexts':return []
    out=[]
    for node in root.iter('SpeciesName'):
        name=(node.text or '').strip()
        if not re.fullmatch('[A-Za-z0-9_]{1,128}',name):raise ValueError('Invalid installed species identifier')
        out.append(dict(species_key=f'0x{name_key(name):08X}',internal_name=name,
            label=name.removeprefix('SPECIES_').replace('_',' ').title(),
            source=dict(source,root=root.tag,field='SpeciesName')))
        if len(out)>65536:raise ValueError('Species reference count exceeds its bound')
    return out

def collect(document,source):
    """Read only the reviewed ped schema, retaining exact field provenance."""
    root=document.get('root')
    if root is None:
        objects=document.get('objects',{})
        roots=[rows for key,rows in objects.items()if _schema(key)==PED_SCHEMA]
    else:roots=[root]
    stack=[(v,'')for v in roots];out=[];visited=0
    while stack:
        node,path=stack.pop();visited+=1
        if visited>1_000_000:raise ValueError('Ped definition graph exceeds its bound')
        if isinstance(node,list):stack.extend((v,path+'/'+str(i))for i,v in enumerate(node))
        elif isinstance(node,dict):
            if _schema(node.get('_struct'))==PED_SCHEMA:
                key=_integer(node.get(KEY_FIELD),64);name=_integer(node.get(NAME_FIELD),32);model=_integer(node.get(MODEL_FIELD),32)
                row=dict(model_key=f'0x{key:016X}',name32=f'0x{name:08X}',model_name32=f'0x{model:08X}',
                    source=dict(source,record=path,schema=f'{PED_SCHEMA:08x}',key_field=KEY_FIELD,name_field=NAME_FIELD,model_name_field=MODEL_FIELD))
                if SPECIES_FIELD in node:
                    row['species_key']=f'0x{_species(node[SPECIES_FIELD]):08X}';row['source']['species_field']=SPECIES_FIELD
                out.append(row)
            else:stack.extend((v,path+'/'+str(k))for k,v in node.items()if isinstance(v,(list,dict)))
    return out

def resolve(records,registered,references=(),*,species_names=()):
    """Account every registered/installed identity, never label a hash as a name.

    Registry input is a separately qualified, address-free ped snapshot. A string
    needs both the full model identity and the exact Name alias; name similarity
    or a model-kind observation cannot establish human/animal/player eligibility.
    """
    from .model_names import model_key
    definitions={};observed={};candidates={};species_candidates={}
    for row in species_names:
        name=row.get('internal_name');key=_species(row.get('species_key'))
        if not isinstance(name,str)or name_key(name)!=key or row.get('source',{}).get('field')!='SpeciesName':raise ValueError('Species name lacks its exact installed relationship')
        species_candidates.setdefault(key,[]).append(row)
    for row in records:definitions.setdefault(_integer(row['model_key'],64),[]).append(row)
    for row in registered:
        key=_integer(row['key'],64)
        if row.get('model_type')!=6 or key in observed:raise ValueError('Ped census contains a duplicate or unqualified kind')
        observed[key]=row
    for row in references:
        name=row['internal_name'];key=_integer(row['model_key'],64)
        if key!=model_key(name):raise ValueError('Installed name reference has a false full64 relationship')
        if row.get('source',{}).get('field')not in ('ModelName','modelName','vehicleModelName'):continue
        candidates.setdefault(key,[]).append(row)
    items=[]
    for key in sorted(set(definitions)|set(observed)):
        rows=definitions.get(key,[]);seen=observed.get(key);blockers=[];aliases={(r['name32'],r['model_name32'])for r in rows}
        if not rows:blockers.append('No decoded installed ped definition')
        if not seen:blockers.append('Model is not present in the qualified registered ped snapshot')
        if len(aliases)>1:blockers.append('Installed ped definitions disagree about Name or ModelName')
        alias=next(iter(aliases))if len(aliases)==1 else None
        if alias and alias[0]!=alias[1]:blockers.append('Installed Name and ModelName require a separate alias resolver')
        if seen and alias and _integer(seen['name32'],32)!=_integer(alias[0],32):blockers.append('Registered model alias differs from its installed definition')
        # The installed Name field is proven to be an alias, but its original
        # string-hash serializer is not yet qualified. Retain candidates as
        # diagnostics rather than advertising them as usable names.
        names=set()
        if candidates.get(key):blockers.append('Original ped Name string-hash contract is not qualified')
        if len(names)!=1:blockers.append('No exact installed ModelName string'if not names else'Conflicting exact installed ModelName strings')
        item=dict(model_key=f'0x{key:016X}',model_type=6,name32=alias[0]if alias else None,
            disposition='resolved'if not blockers else'unresolved',blockers=blockers,
            definition_sources=[r['source']for r in rows],registered=seen is not None,
            eligibility='Observed ped kind only; human/animal/player-substitution compatibility is not established')
        if candidates.get(key):item['name_candidates']=[dict(internal_name=r['internal_name'],source=r['source'])for r in candidates[key]]
        species_keys={_species(r['species_key'])for r in rows if 'species_key'in r}
        if len(species_keys)==1 and len([r for r in rows if 'species_key'in r])==len(rows):
            species=next(iter(species_keys));item['species_key']=f'0x{species:08X}'
            # The source initializer normalizes zero/the sentinel to zero.
            normalized=0 if species in (0,0x3ADB3357)else species
            verified=bool(seen and seen.get('species_predicate_verified')is True and 'species_key'in seen and _species(seen['species_key'])==normalized)
            item['species_verified']=verified
            if verified:item['species_kind']='animal'if normalized not in (0,0xF6A70676)else'human_predicate'
            actual=species_candidates.get(species,[]);names={r['internal_name']for r in actual}
            if len(names)==1:
                item['species_name']=next(iter(names));item['species_label']=next(iter(names)).removeprefix('SPECIES_').replace('_',' ').title()
                item['species_sources']=[r['source']for r in actual]
        elif species_keys:item['species_blocker']='Installed definitions disagree or omit species metadata'
        items.append(item)
    resolved=sum(r['disposition']=='resolved'for r in items)
    return dict(schema='ProjectMandy.PedModelLedger',version=1,items=items,counts=dict(discovered=len(items),resolved=resolved,unresolved=len(items)-resolved),
        registered_count=len(observed),installation_complete=False,mutation_authority=False)


def browser_projection(ledger, name_references=()):
    """Display exact full64 candidates without asserting a Name32 serializer.

    Player transformation consumes the registered full64 model identity, not
    the display-name alias. Verified installed species can label an otherwise
    unnamed animal model. Neither route changes the strict definition ledger,
    native qualification, compatibility checks or explicit rejection metadata.
    """
    from .model_names import model_key
    from .ped_names import animal_display
    if (not isinstance(ledger,dict) or ledger.get('schema')!='ProjectMandy.PedModelLedger'
            or ledger.get('version')!=1 or not isinstance(ledger.get('items'),list)
            or len(ledger['items'])>4096):
        raise ValueError('A bounded ped definition ledger is required')
    models=[];accounted=[];seen=set();species_groups={};bundled={}
    if not isinstance(name_references,(list,tuple))or len(name_references)>4096:
        raise ValueError('Bundled model name references exceed their bound')
    for reference in name_references:
        if not isinstance(reference,dict)or reference.get('kind')!='ped':
            raise ValueError('Bundled ped reference kind differs')
        name=reference.get('internal_name');key=_integer(reference.get('model_key'),64)
        alias=_integer(reference.get('name32'),32)
        if model_key(name)!=key or name_key(name)!=alias:
            raise ValueError('Bundled model identifier does not match both factual hashes')
        if key in bundled:raise ValueError('Bundled model references repeat an identity')
        reason=reference.get('spawn_blocked_reason')
        if reason is not None and (not isinstance(reason,str)or len(reason.encode('utf8'))>384
                or any(ord(ch)<32 or ord(ch)==127 for ch in reason)):
            raise ValueError('Bundled model rejection metadata is invalid')
        bundled[key]=reference
    display_only={
        'No exact installed ModelName string',
        'Conflicting exact installed ModelName strings',
        'Original ped Name string-hash contract is not qualified',
    }
    for item in ledger['items']:
        key=_integer(item.get('model_key'),64)
        if key in seen:raise ValueError('Prepared ped ledger repeats a model identity')
        seen.add(key)
        audit=dict(model_key=f'0x{key:016X}',display_resolved=False,model_name_resolved=False,
            mutation_authority=False,name32_contract_verified=False)
        accounted.append(audit)
        definitions=item.get('definition_sources')
        if (item.get('registered')is not True or type(item.get('model_type'))is not int or item['model_type']!=6
                or not isinstance(definitions,list)or not definitions):
            audit['reason']='An installed definition and independently registered ped kind are required'
            continue
        if len(definitions)>65536 or not all(isinstance(source,dict)and source.get('archive')
            and source.get('entry')is not None for source in definitions):
            raise ValueError('Prepared model definition provenance is invalid')
        candidates={};sources=[]
        references=item.get('name_candidates',[])
        if not isinstance(references,list)or len(references)>65536:
            raise ValueError('Prepared model name references exceed their bound')
        for ref in references:
            name=ref.get('internal_name');source=ref.get('source')
            if (not isinstance(name,str)or not re.fullmatch('[A-Za-z0-9_]{1,128}',name)
                    or model_key(name)!=key or not isinstance(source,dict)
                    or not source.get('archive')or source.get('entry')is None):
                raise ValueError('Model display name lacks its exact installed full64 relationship')
            candidates.setdefault(name.lower(),name);sources.append(source)
        supplied=bundled.get(key)
        if supplied:
            name=supplied['internal_name'];candidates.setdefault(name.lower(),name)
            sources.append(dict(kind='bundled_factual_metadata',file='data/catalogs/models.json',
                field='internal_name',name32=supplied['name32'],model_key=supplied['model_key']))
            audit['bundled_name32_alias_agrees']=bool(item.get('name32')and
                _integer(item['name32'],32)==_integer(supplied['name32'],32))
        species=None
        if (item.get('species_verified')is True and item.get('species_kind')=='animal'
                and isinstance(item.get('species_name'),str)and item.get('species_sources')):
            name=item['species_name'];value=_species(item.get('species_key'))
            if name_key(name)!=value:
                raise ValueError('Installed species text does not match its exact species identity')
            if not all(isinstance(source,dict)and source.get('field')=='SpeciesName'
                and source.get('archive')and source.get('entry')is not None for source in item['species_sources']):
                raise ValueError('Installed species name source is not qualified')
            label=name.removeprefix('SPECIES_').replace('_',' ').title()
            if not label or len(label.encode('utf8'))>76:raise ValueError('Installed species label exceeds its display bound')
            species=(value,name,label)
        row=dict(kind='ped',key=f'0x{key:016X}')
        if len(candidates)==1:
            name=next(iter(candidates.values()));display=animal_display(name,species[1]if species else None)
            row.update(label=display['label'],category=display['category'])
            row.update({field:display[field]for field in('family_id','family_label','variant_label')if display.get(field)})
            audit.update(display_resolved=True,model_name_resolved=True,internal_name=name,
                label_basis='Exact factual name/full64 identity and registered ped kind; Name32 serializer contract remains unresolved',
                name_sources=sources)
        elif species:
            value,name,label=species
            display=animal_display(label.replace(' ','_'),name)
            category=display['category'].replace('Animals / ','Animals / Species models (experimental) / ',1)
            row.update(label=label,category=category,family_id=f'species_{value:08x}',
                family_label=label,variant_label='Model variant')
            species_groups.setdefault(value,[]).append(row)
            audit.update(display_resolved=True,species_label_resolved=True,
                label_basis='Exact installed SpeciesName and verified registered species predicate; original model name unresolved',
                species_name=name,species_sources=item['species_sources'])
        else:
            audit['reason']='No exact installed model name or qualified installed species label'
            continue
        blockers=item.get('blockers',[])
        if not isinstance(blockers,list)or len(blockers)>256 or not all(isinstance(value,str)for value in blockers):
            raise ValueError('Prepared ped blocker list is invalid')
        reasons=[value for value in blockers if value not in display_only]
        if item.get('disposition')!='resolved'and not blockers:
            reasons.append('Installed model definition remains unresolved')
        if item.get('spawn_blocked_reason'):reasons.append(item['spawn_blocked_reason'])
        if supplied and supplied.get('spawn_blocked_reason'):reasons.append(supplied['spawn_blocked_reason'])
        if item.get('player_substitution_verified')is False:
            reasons.append('Player substitution was explicitly rejected for this model')
        if reasons:
            row['spawn_blocked_reason']='; '.join(str(value)for value in reasons).encode('utf8')[:384].decode('utf8',errors='ignore')
            audit['blocked_reason']=row['spawn_blocked_reason']
        audit['experimental_candidate']=True
        models.append(row)
    for rows in species_groups.values():
        rows.sort(key=lambda row:row['key'])
        for index,row in enumerate(rows,1):
            row['variant_label']=f'Model variant {index}'
            if len(rows)>1:row['label']+=f' (model {index})'
    models.sort(key=lambda row:(row['category'],row['label'],row['key']))
    exact=sum(row['model_name_resolved']for row in accounted)
    labelled=sum(row['display_resolved']for row in accounted)
    return dict(schema='ProjectMandy.UserModels',version=1,models=models),dict(
        schema='ProjectMandy.PedNameCoverage',version=1,discovered=len(accounted),named=exact,
        species_labelled=sum(row.get('species_label_resolved')is True for row in accounted),
        display_resolved=labelled,unresolved=len(accounted)-exact,
        selectable_candidates=sum(not row.get('spawn_blocked_reason')for row in models),
        items=accounted,mutation_authority=False,playability_verified=False,
        taxonomy_basis='Exact installed model tokens or verified installed SpeciesName; unknown model variants remain explicit')
