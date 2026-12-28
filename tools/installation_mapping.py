"""Join installed definitions, local text banks and preparation-only metadata.

This module writes a complete disposition ledger even when preparation fails.
The strict caller publishes a generation only after every domain is accounted
and every ordinary item has exact naming/category/application relationships.
"""
from __future__ import annotations
from collections import defaultdict
import json
import os
from pathlib import Path
import sys
import time
import uuid
from pm_runtime import REPO,read_json


def _write_catalog(path,value,limit=128 << 20):
    """Compact, bounded atomic publication without a giant encoded copy."""
    path=Path(path);pending=path.with_name(path.name+'.'+uuid.uuid4().hex+'.tmp')
    encoded=0
    try:
        with pending.open('xb')as stream:
            for chunk in json.JSONEncoder(ensure_ascii=False,allow_nan=False,separators=(',',':')).iterencode(value):
                raw=chunk.encode('utf-8');encoded+=len(raw)
                if encoded+1>limit:raise ValueError('Catalog output exceeds its128MiB publication bound')
                stream.write(raw)
            stream.write(b'\n');stream.flush();os.fsync(stream.fileno())
        for attempt in range(21):
            try:os.replace(pending,path);break
            except PermissionError:
                if attempt==20:raise
                time.sleep(.025)
    finally:pending.unlink(missing_ok=True)


def _private_child(base,name,limit):
    path=(base/name).resolve()
    if base.resolve()not in path.parents or path.is_symlink()or not path.is_file()or path.stat().st_size>limit:
        raise ValueError('Preparation metadata source escapes its bounded generation')
    return path


def select_locale(pools,controls):
    """Select a bank family by exact, prelaunch typed TextStore controls.

    Never choose the first readable language or merge competing translations.
    Four agreeing controls are required; a contradictory occupied label rejects
    a family. Ambiguous families remain an explicit preparation blocker.
    """
    controls={int(row['key'],0):row['text']for row in controls}
    if len(controls)<4:return {},dict(ready=False,reason='Fewer than four qualified cached text controls are registered before gameplay')
    candidates=[]
    for ident,bank in pools.items():
        agree=0;conflict=False
        for key,text in controls.items():
            values={row['text']for row in bank.get(key,[])}
            if values and values!={text}:conflict=True;break
            agree+=values=={text}
        if agree>=4 and not conflict:candidates.append(ident)
    if len(candidates)!=1:
        return {},dict(ready=False,reason='Local language archive family is absent or ambiguous under exact TextStore controls',candidate_count=len(candidates))
    ident=candidates[0];labels={};conflicts=[]
    for key,rows in pools[ident].items():
        if len({row['text']for row in rows})!=1:conflicts.append(f'0x{key:08x}');continue
        labels[key]=dict(text=rows[0]['text'],source=dict(rows[0]['source'],kind='localized',key=key),
            sources=[row['source']for row in rows])
    return labels,dict(ready=True,source_family=ident,controls=len(controls),labels=len(labels),conflicting_keys=conflicts)


def _metadata(directory, *, emit=None, byte_limit=2 << 30):
    """Read local files before starting a runtime; the result is launch-local.

    Aggregate encoded input is bounded independently of each file's existing
    bound. This is not a claim that decoded Python objects occupy that size.
    """
    directory=Path(directory)
    # Localized text tables for every language alone are ~0.9GiB per installation.
    if type(byte_limit)is not int or not 0<byte_limit<=2 << 30:raise ValueError('Offline metadata byte budget exceeds 2GiB')
    sys.path.insert(0,str(REPO/'python'))
    from projectmandy_catalog.text_table import parse
    rows=read_json(_private_child(directory,'archive-inventory.private.json',128 << 20))
    if not isinstance(rows,list)or len(rows)>2_000_000:raise ValueError('Archive inventory exceeds its preparation bound')
    pools=defaultdict(lambda:defaultdict(list));documents=[];errors=[];encoded_bytes=0;label_count=0
    started=time.monotonic();last_progress=started-1
    def progress(completed,force=False):
        nonlocal last_progress
        now=time.monotonic()
        if emit and (force or now-last_progress>=1):
            message=f'Resolving installed metadata: {completed:,}/{len(rows):,} entries; {len(documents):,} documents; {label_count:,} labels; {encoded_bytes//(1<<20):,}MiB; {now-started:.0f}s elapsed'
            emit('LARP_STAGE '+json.dumps(dict(stage='files',state='running',message=message,
                completed=completed,total=len(rows)),separators=(',',':')),flush=True)
            last_progress=now
    def source_file(base,name,limit):
        nonlocal encoded_bytes
        path=_private_child(base,name,limit)
        encoded_bytes+=path.stat().st_size
        if encoded_bytes>byte_limit:raise ValueError('Offline metadata exceeds its aggregate input byte budget')
        return path
    progress(0,True)
    for ordinal,row in enumerate(rows,1):
        progress(ordinal-1)
        if not isinstance(row,dict) or not isinstance(row.get('archive'),str) or not row['archive']:
            raise ValueError('Archive inventory row has no valid archive identity')
        if row.get('kind')=='deferred_archive':
            # This is a directory coverage record, not an archive item. The
            # reader deliberately does not invent an entry ID for an unopened
            # table. Retain its dependency in the ledger without parsing it as
            # a payload or claiming those entries were enumerated.
            count=row.get('entries')
            if type(count)is not int or not 0<=count<=2_000_000 or any(row.get(k)for k in ('payload','typed')):
                raise ValueError('Deferred archive coverage record exceeds its schema')
            errors.append(dict(source=dict(archive=row['archive']),kind='deferred_archive',entries=count,
                error=row.get('reason')or'Directory and payload traversal deferred to local preparation'))
            continue
        if type(row.get('entry'))not in (str,int) or row['entry']=='':
            raise ValueError('Archive item has no valid entry identity')
        source={key:row[key]for key in ('archive','entry')}
        if row.get('error'):errors.append(dict(source,error=row['error']))
        payload=row.get('payload')
        if payload and row.get('kind')=='meta7a':
            raw=source_file(directory/'metadata',payload,64 << 20).read_bytes()
            try:text=parse(raw)
            except ValueError:pass # Non-text self-describing resources are handled by their typed decoder.
            else:
                family=row['archive']+':'+row['entry'].split('/')[0]
                for key,value in text['labels'].items():pools[family][key].append(dict(text=value,source=source))
                label_count+=len(text['labels'])
        if payload and row.get('kind')=='xml':
            raw=source_file(directory/'metadata',payload,64 << 20).read_bytes()
            documents.append(({'_projectmandy_model_xml':raw},source))
        typed=row.get('typed')
        if typed:
            doc=read_json(source_file(directory/'metadata',typed,256 << 20))
            documents.append((doc,source))
    progress(len(rows),True)
    return documents,pools,errors


def _runtime_report(runtime,key,schema,title):
    value=read_json(runtime[key])
    if value.get('schema')!=schema or value.get('version')!=1 or value.get('title_sha256')!=title or value.get('read_only')is not True:
        raise ValueError('Preparation-only metadata has a mismatched schema/title: '+key)
    return value


def reconcile_garments(offline,registered):
    """Account every installed definition, including not-yet-registered leaves."""
    def key(value):return int(value,0)if isinstance(value,str)else value
    live={key(row['key']):dict(row)for row in registered}
    if len(live)!=len(registered):raise ValueError('Duplicate registered garment definition')
    conflicts={};missing=[]
    for row in offline:
        ident=key(row['key']);seen=live.get(ident)
        if seen is None:
            missing.append(ident)
            live[ident]=dict(key=f'0x{ident:08x}',category=f'0x{row["category"]:08x}',
                parent=f'0x{row["parent"]:08x}',state_keys=[f'0x{state:08x}'for state in row['state_keys']],
                pedtype_values=[f'0x{value:08x}'for value in row['pedtype_values']],body=row['body'],
                ancestry_complete=row['ancestry_complete'],source_asset=row['source_asset'],
                pedtype_policy=row.get('pedtype_policy'),qualifier_ancestry=row.get('qualifier_ancestry',[]),
                supported_body_excluded=row.get('supported_body_excluded',False))
            conflicts[ident]=['Installed garment definition is absent from preparation registry; registration coverage is incomplete']
        else:
            why=[]
            if key(seen['category'])!=row['category']:why.append('Installed/prepared garment categories disagree')
            if {key(value)for value in seen['state_keys']}!=set(row['state_keys']):why.append('Installed/prepared garment states disagree')
            if {key(value)for value in seen.get('pedtype_values',[])}!=set(row['pedtype_values']):why.append('Installed/prepared garment body qualifiers disagree')
            if why:conflicts[ident]=why
    return list(live.values()),conflicts,dict(installed_definitions=len(offline),registered_definitions=len(registered),
        union_definitions=len(live),installed_not_registered=[f'0x{x:08x}'for x in missing],
        routing_conflicts=[dict(native_key=f'0x{k:08x}',blockers=v)for k,v in conflicts.items()if k not in missing])


def finalize(request,directory,runtime,*,preparsed=None):
    """Generate the actual mapping ledger; unresolved definitions never vanish."""
    sys.path.insert(0,str(REPO/'python'))
    from projectmandy_catalog import garments,weapons,vehicles,pedtype,ped_models
    from projectmandy_wardrobe.service import category_info
    directory=Path(directory);scanned=read_json(directory/'catalog.private.json')
    title=request['installation']['title_sha256']
    for name,expected in (('title_sha256',title),('locale',request['locale']),('generation',request['generation'])):
        if scanned.get(name)!=expected:raise ValueError('Installed metadata report identity differs from preparation request: '+name)
    from installation_catalog import ARCHIVE_PREPARATION_FIELDS
    archive_preparation={name:scanned[name]for name in ARCHIVE_PREPARATION_FIELDS if name in scanned}
    if runtime.get('title_sha256')!=title:raise ValueError('Preparation runtime belongs to a different installation')
    itemdb=_runtime_report(runtime,'item_definitions','ProjectMandy.ItemDefinitions',title)
    leaves=_runtime_report(runtime,'registered_leaves','ProjectMandy.RegisteredLeaves',title)
    text=_runtime_report(runtime,'text_controls','ProjectMandy.TextControls',title)
    registered=_runtime_report(runtime,'registered_weapons','ProjectMandy.RegisteredWeapons',title)
    model_registry=_runtime_report(runtime,'registered_vehicles','ProjectMandy.RegisteredVehicles',title)
    policy=_runtime_report(runtime,'pedtype_policy','ProjectMandy.PedtypePolicy',title)
    if not pedtype.qualified(policy):raise ValueError('Qualified prepared pedtype inheritance policy is required')
    for leaf in leaves['items']:
        if leaf.get('pedtype_policy') != policy:
            raise ValueError('Prepared leaf body mapping does not carry the matching qualified pedtype policy')
    documents,pools,parse_errors=_metadata(directory) if preparsed is None else preparsed
    # Derived join errors belong to this attempt, not the reusable parse input.
    errors=list(parse_errors)
    labels,locale=select_locale(pools,text.get('controls',[]))
    wardrobe_display=None
    if runtime.get('wardrobe_display_names'):
        from projectmandy_catalog.prepared_garment_names import labels_from_snapshot
        wardrobe_display=_runtime_report(runtime,'wardrobe_display_names','ProjectMandy.PreparedGarmentNames',title)
        prepared_labels=labels_from_snapshot(wardrobe_display,itemdb,locale=request['locale'],title_sha256=title)
        for key,named in prepared_labels.items():
            if key in labels and labels[key]['text']!=named['text']:
                raise ValueError('Prepared wardrobe text contradicts an exact installed label')
            labels[key]=named
    weapon_records=[];vehicle_records=[];offline_garments=[];model_references=[];ped_records=[];species_names=[]
    for document,source in documents:
        if '_projectmandy_model_xml'in document:
            from projectmandy_catalog import model_names
            try:model_references.extend(model_names.xml_references(document['_projectmandy_model_xml'],source))
            except ValueError as error:errors.append(dict(source,error='Model reference XML: '+str(error)))
            try:species_names.extend(ped_models.species_references(document['_projectmandy_model_xml'],source))
            except ValueError as error:errors.append(dict(source,error='Species reference XML: '+str(error)))
        ped_records.extend(ped_models.collect(document,source))
        weapon_records.extend(weapons.collect(document,source))
        vehicle_records.extend(vehicles.collect(document,source))
        offline_garments.extend(garments.collect(document,source))
    installed_garments=garments.resolve(offline_garments,pedtype_policy=policy)
    leaf_union,conflicts,garment_coverage=reconcile_garments(installed_garments,leaves['items'])
    garment=garments.finalize(leaf_union,itemdb,labels,category_info,title_sha256=title,locale=request['locale'])
    for row in garment['items']:
        for name in ('native_key','state','slot'):
            if isinstance(row[name],str):row[name]=int(row[name],0)
        if row['native_key']in conflicts:
            row['blockers'].extend(conflicts[row['native_key']]);row['disposition']='unresolved'
        # Composition is a leaf-key/state operation, not an inventory ItemId
        # transaction. Selectability still independently requires exact names.
        row['application_mapped']=row['native_key']not in conflicts and row.get('application_route')=='appearance_leaf'and all(row['proof'].get(name)is True
            for name in ('definition_link','category_link','state_link','body_link','composition_link'))
    ped_ledger=None
    if runtime.get('registered_ped_models'):
        registered_peds=_runtime_report(runtime,'registered_ped_models','ProjectMandy.RegisteredPedModels',title)
        if registered_peds.get('model_kind_predicate_verified')is not True or registered_peds.get('name_alias_layout_verified')is not True:raise ValueError('Prepared ped aliases lack their original predicate/layout proof')
        ped_ledger=ped_models.resolve(ped_records,registered_peds['items'],model_references,species_names=species_names)
    weapon_labels=dict(labels)
    for row in registered['items']:
        key=int(row['key'],0);primary=int(row['primary_label_key'],0)
        if primary in labels:weapon_labels[key]=labels[primary]
        else:weapon_labels.pop(key,None)
    display=registered.get('display_names')
    if display is not None:
        from projectmandy_catalog.prepared_names import runtime_name_source
        if display.get('schema')!='ProjectMandy.PreparedWeaponNames' or display.get('title_sha256')!=title or display.get('locale')!=request['locale']:
            raise ValueError('Prepared weapon display names have a mismatched title or locale')
        for row in display['rows']:
            ident=int(row['key'],0)
            if ident not in {int(value['key'],0)for value in registered['items']}:raise ValueError('Prepared weapon name invents an unregistered identity')
            weapon_labels[ident]=dict(text=row['display_name'],source=runtime_name_source(display,row))
    from installed_weapon_names import collect as collect_internal_weapon_names
    xml_documents=[]
    for document,source in documents:
        raw=document.get('_projectmandy_model_xml')
        if raw is not None:
            try:text_value=raw.decode('utf-16'if raw.startswith((b'\xff\xfe',b'\xfe\xff'))else'utf-8-sig')
            except UnicodeError as error:errors.append(dict(source,error='XML encoding: '+str(error)));continue
            xml_documents.append((text_value,source))
    wanted_weapons={int(row['key'],0)for row in registered['items']}
    internal_names=collect_internal_weapon_names(xml_documents,wanted_weapons,title_sha256=title)if xml_documents else dict(rows=[],unresolved_keys=[f'0x{k:08x}'for k in sorted(wanted_weapons)],ambiguous_keys=[],status='no_installed_XML_sources')
    for row in internal_names['rows']:
        ident=int(row['key'],0)
        if ident not in weapon_labels:
            weapon_labels[ident]=dict(text=row['name'],source=dict(row['sources'][0],kind='internal_name'))
    weapon_items=weapons.resolve(weapon_records,weapon_labels)
    origins={int(row['key'],0):row for row in internal_names['rows']}
    for item in weapon_items:
        if item.get('label_source',{}).get('kind')=='internal_name':item['internal_name']=item['label']
        if item['weapon_key']in origins:item['installed_name_origin']=origins[item['weapon_key']]

    resolved_keys={row['weapon_key']for row in weapon_items}
    for row in registered['items']:
        key=int(row['key'],0)
        if key not in resolved_keys:
            item=dict(id=f'weapon:{key:08x}',domain='weapons',weapon_key=key,
                weapon_group=int(row['group_key'],0),disposition='unresolved',application_mapped=False,
                blockers=['Registered weapon has no decoded installed weapon-info definition relationship'])
            named=weapon_labels.get(key)
            if named:item.update(label=named['text'],label_source=named['source'])
            if named and named['source'].get('kind')=='internal_name':item['internal_name']=named['text']
            if key in origins:item['installed_name_origin']=origins[key]
            weapon_items.append(item)
    # The vehicle mapper keeps full64 model references separate from names and
    # numeric class enums; registered type5 alone does not invent either.
    vehicle_census=dict(status='registered_vehicle_census',registered_complete=model_registry.get('registered_complete')is True,
        rows=[dict(key=row['model_key'],model_type=row['model_type'])for row in model_registry['items']])
    vehicle_items=vehicles.resolve(vehicle_records,labels,model_registry=vehicle_census,class_names=vehicles.class_labels(labels))
    model_name_report=None
    if model_references:
        model_name_report=model_names.resolve_registered(model_references,vehicle_census['rows'])
        names={int(row['key'],0):row for row in model_name_report['rows']}
        for item in vehicle_items:
            row=names.get(item.get('model_key'))
            if not row or item.get('label'):continue
            item.update(label=row['internal_name'],internal_name=row['internal_name'],
                label_source=dict(row['sources'][0],kind='internal_name'),model_name_basis=row['label_basis'])
            # Naming alone does not manufacture class/definition/application proof.

    items=garment['items']+weapon_items+vehicle_items
    domains={}
    for domain in ('wardrobe','weapons','vehicles'):
        counts=defaultdict(int)
        for row in items:
            if row['domain']==domain:counts[row['disposition']]+=1
        domains[domain]=dict(discovered=sum(counts.values()),resolved=counts['selectable'],
            non_player=counts['non_player'],unresolved=counts['unresolved'])
    blockers=[]
    if not locale['ready']:blockers.append(locale['reason'])
    if errors:blockers.append('Some installed archive/metadata records failed decoding')
    if scanned.get('archive_inventory_complete')is not True:blockers.append('Archive directory traversal is incomplete')
    if itemdb.get('complete')is not True or leaves.get('complete')is not True:blockers.append('Preparation metadata registration is incomplete')
    for name,count in domains.items():
        if not count['discovered']:blockers.append('No authoritative '+name+' definitions were decoded')
        if count['unresolved']:blockers.append(str(count['unresolved'])+' '+name+' definitions have unresolved names or application mappings')
    protected={row['native_key']for row in garment.get('out_of_scope',[])}
    protected_aliases=[row for row in garment.get('unmatched_aliases',[])if row['native_key']in protected]
    unmatched=[row for row in garment.get('unmatched_aliases',[])if row['native_key']not in protected]
    if unmatched:blockers.append('Appearance aliases exist outside the fully accounted clothing/identity definitions')
    coverage=not blockers
    report=dict(schema='ProjectMandy.InstallationCatalog',version=1,status='ready'if coverage else'blocked',
        title_sha256=title,locale=request['locale'],generation=request['generation'],coverage_complete=coverage,
        archive_inventory_complete=scanned.get('archive_inventory_complete',False),archive_preparation=archive_preparation,
        domains=domains,items=items,blockers=blockers,
        language_resolution=locale,source_reader=scanned.get('source_reader'),pedtype_policy=policy,
        qualifier_provenance=garment['qualifier_provenance'],
        coverage_report=dict(archive_entries=scanned.get('archive_entries'),metadata_decode_errors=errors,
            typed_resources=sum('_projectmandy_model_xml'not in document for document,_ in documents),
            xml_model_reference_resources=sum('_projectmandy_model_xml'in document for document,_ in documents),offline_garment_definitions=len(offline_garments),garment_definition_coverage=garment_coverage,
            protected_identity_definitions=garment.get('out_of_scope',[]),protected_identity_aliases=protected_aliases,
            unmatched_appearance_aliases=unmatched,registered_vehicle_metadata=model_registry,installed_model_names=model_name_report,
            prepared_weapon_display_names=display,prepared_wardrobe_display_names=wardrobe_display,
            installed_weapon_internal_names=internal_names,ped_model_ledger=ped_ledger,
            registration_finished_proven=False,
            registration_scope='Stable preparation snapshots plus every decoded installed definition. Pipeline completion alone does not prove finished metadata registration.'))
    _write_catalog(directory/'catalog.private.json',report)
    return report
