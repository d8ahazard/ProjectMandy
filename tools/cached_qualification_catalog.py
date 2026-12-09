"""Validate external frozen metadata for an explicitly disposable qualification.

This path never opens a process or game archive. It is not installation coverage,
an ownership claim, or reusable permission to change a current character.
"""
from __future__ import annotations
from contextlib import closing
import hashlib
import json
from pathlib import Path
import re
import shutil
import sqlite3
import sys
import uuid

from pm_runtime import REPO, private_path, read_json, sha256, write_json

SCHEMA = 'ProjectMandy.CachedQualificationCatalog'
FILES = {'wardrobe_browse':64 << 20, 'dispositions':128 << 20,
         'feature_catalogue':1 << 20, 'audit_weapon_ids':1 << 20}
AUTHORITY = {'pid','expected_pid','expected_creation','creation_filetime','runtime_mapping_pid',
             'runtime_mapping_creation','process_address','address','native_pointer','guid',
             'native_bindings','native_environment','scene_origin','identity'}
FALSE_FLAGS = {'compatible','owned','ownership_known','scene','binding_available','preparation_available'}


def _error(message):
    return ValueError('Cached qualification catalogs: '+message+'; repair the external manifest or select ordinary installation preparation')


def _plain(value):
    if isinstance(value,dict):
        if AUTHORITY.intersection(value):raise _error('process addresses/identity or mutation authority is forbidden')
        if any(key in value and value[key] is not False for key in FALSE_FLAGS):raise _error('cached compatibility/ownership flags must remain false')
        for child in value.values():_plain(child)
    elif isinstance(value,list):
        for child in value:_plain(child)


def _read(path, maximum, expected=None, size=None):
    path=Path(path)
    if not path.is_absolute() or path.is_symlink() or not path.is_file():raise _error('a required absolute private file is missing')
    if path.stat().st_size>maximum or (size is not None and path.stat().st_size!=size):raise _error('a private file exceeds its bound or declared size')
    raw=path.read_bytes()
    if len(raw)>maximum or (expected is not None and hashlib.sha256(raw).hexdigest()!=expected):raise _error('a private file checksum differs')
    try:value=json.loads(raw.decode('utf-8-sig'))
    except (UnicodeError,ValueError)as error:raise _error('a private file is not valid JSON')from error
    if not isinstance(value,dict):raise _error('a private metadata document must be an object')
    _plain(value)
    return value


def _external(path,profile):
    path=private_path(path)
    roots=[REPO.resolve()]
    if profile.get('package'):roots.append(Path(profile['package']).resolve())
    if profile.get('portable_root'):roots.append(Path(profile['portable_root']).resolve())
    for root in roots:
        if path==root or root in path.parents:raise _error('generated metadata must remain outside the source and application package')
    return path


def _rows(snapshot,title,generation):
    if (snapshot.get('schema')!='ProjectMandy.PreparedWardrobe' or snapshot.get('version')!=1
        or snapshot.get('title_sha256')!=title or snapshot.get('catalog_id')!=generation
        or snapshot.get('status')!='available' or snapshot.get('offset')!=0 or snapshot.get('has_more')is not False
        or snapshot.get('coverage_complete')is not False or snapshot.get('trainer_ready')is not False):raise _error('wardrobe generation/readiness differs')
    rows=snapshot.get('items');categories=snapshot.get('categories')
    if (not isinstance(rows,list)or len(rows)>131072 or type(snapshot.get('total_items'))is not int
        or snapshot['total_items']!=len(rows)or not isinstance(categories,list)or len(categories)>1024):raise _error('wardrobe counts exceed their bounds')
    sys.path.insert(0,str(REPO/'python'))
    from projectmandy_wardrobe.installation import wardrobe_item,text,token
    from projectmandy_catalog import pedtype
    policy=snapshot.get('body_policy')
    if not pedtype.qualified(policy):raise _error('captured qualifier policy is missing or unqualified')
    category_map={}
    for row in categories:
        ident,label=token(row.get('id')),text(row.get('label'))
        if row.get('kind')!='clothing'or ident in category_map:raise _error('a wardrobe category is duplicated or unclassified')
        category_map[ident]=label
    result=[];seen=set()
    for row in rows:
        if not isinstance(row,dict)or row.get('application_mapped')is not True or row.get('category')not in category_map:raise _error('an ordinary row lacks an application/category mapping')
        # Reuse the exact static item validator. This does not qualify a live actor.
        mapped=wardrobe_item(dict(row,native_key=row.get('key'),slot=row.get('category'),
            category_label=category_map[row['category']]))
        if mapped['id']in seen:raise _error('duplicate ordinary wardrobe identity')
        if row.get('item_name_verified')is not True:raise _error('an ordinary wardrobe name is unresolved')
        source=row.get('label_source',{});definition=row.get('definition_source',{})
        if (not isinstance(source,dict)or not re.fullmatch('[0-9a-f]{64}',str(source.get('source_sha256','')))
            or not source.get('origin')or not definition.get('archive')or not definition.get('entry')):raise _error('wardrobe name/definition provenance is missing')
        values=row.get('pedtype_values')
        if not isinstance(values,list)or not 0<len(values)<=256:raise _error('raw body requirements are missing')
        try:
            values={int(value,0)if isinstance(value,str)else value for value in values}
            same_definition=int(definition.get('key','0'),0)==int(mapped['key'],0)
        except (ValueError,TypeError):raise _error('body/definition identity is invalid')from None
        if (not same_definition or any(type(value)is not int or not 0<value<=0xffffffff for value in values)
            or pedtype.body(values,policy,row.get('ancestry_complete')is True)!=mapped['body']):raise _error('body does not follow the qualified explicit requirements')
        seen.add(mapped['id']);result.append(mapped)
    return result,categories,seen


def load(profile):
    """Validate all four static files before considering reuse of a generation."""
    normal=profile.get('catalog_mode')=='prepared'
    if not normal and (profile.get('catalog_mode')!='qualification' or profile.get('qualification_session')is not True
        or profile.get('disposable_data')is not True):raise _error('an explicit disposable qualification profile is required outside normal prepared metadata mode')
    if profile.get('prepared_catalog_manifest') is not None and profile.get('qualification_catalog_manifest') is not None:raise _error('select one external metadata manifest')
    supplied=profile.get('prepared_catalog_manifest')if normal else profile.get('qualification_catalog_manifest')
    if not isinstance(supplied,dict)or not re.fullmatch('[0-9a-f]{64}',str(supplied.get('sha256',''))):raise _error('manifest path and SHA256 are required')
    path=_external(supplied.get('path',''),profile);manifest=_read(path,65536,supplied['sha256'])
    title=sha256(Path(profile['game'])/'game_scarlett_master.exe')
    if (manifest.get('schema')!=SCHEMA or manifest.get('version')!=1 or manifest.get('title_sha256')!=title
        or manifest.get('catalog_mode')!='qualification' or manifest.get('qualification_session')is not True
        or manifest.get('disposable_data')is not True or manifest.get('coverage_complete')is not False
        or manifest.get('trainer_ready')is not False):raise _error('manifest installation or qualification scope differs')
    generation=manifest.get('generation')
    if not re.fullmatch('[0-9a-f]{64}',str(generation))or not isinstance(manifest.get('input_scope'),str)or not manifest['input_scope'].strip():raise _error('generation and honest input scope are required')
    files=manifest.get('files')
    if not isinstance(files,dict)or set(files)!=set(FILES):raise _error('wardrobe, full dispositions, features and audit identities must be supplied together')
    documents={};paths={}
    for key,bound in FILES.items():
        row=files[key]
        if (not isinstance(row,dict)or type(row.get('bytes'))is not int or not 0<row['bytes']<=bound
            or not re.fullmatch('[0-9a-f]{64}',str(row.get('sha256','')))):raise _error('invalid bounded file receipt: '+key)
        paths[key]=_external(row.get('path',''),profile)
        documents[key]=_read(paths[key],bound,row['sha256'],row['bytes'])
    items,categories,selected=_rows(documents['wardrobe_browse'],title,generation)
    ledger=documents['dispositions'];rows=ledger.get('items');accounted=set();resolved=set()
    if (ledger.get('schema')!='ProjectMandy.CachedWardrobeQualificationLedger'or ledger.get('version')!=1
        or ledger.get('title_sha256')!=title or ledger.get('generation')!=generation
        or ledger.get('coverage_complete')is not False or ledger.get('trainer_ready')is not False
        or not isinstance(rows,list)or len(rows)>1000000):raise _error('full disposition ledger is absent or belongs to another generation')
    for row in rows:
        ident=row.get('id');kind=row.get('disposition')
        if not isinstance(ident,str)or not ident or ident in accounted:raise _error('ledger identities are missing or duplicated')
        accounted.add(ident)
        if kind=='qualified_metadata':resolved.add(ident)
        elif kind!='unresolved'or not isinstance(row.get('blockers'),list)or not row['blockers']:raise _error('every excluded/unresolved row needs an explanation')
    if (resolved!=selected or any(type(ledger.get(key))is not int or ledger[key]!=value for key,value in
        dict(discovered=len(rows),resolved=len(selected),unresolved=len(rows)-len(selected)).items())):raise _error('ledger and ordinary selection counts differ')
    features=documents['feature_catalogue']
    if (features.get('version')!=1 or features.get('build')!=1794606036 or features.get('installation_generation')!=generation
        or features.get('catalog_complete')is not False or features.get('catalog_mode')!='qualification'
        or not isinstance(features.get('entries'),list)or len(features['entries'])>16384):raise _error('feature generation/scope differs')
    feature_ids=set()
    for row in features['entries']:
        kind,key,label=row.get('kind'),row.get('key'),row.get('label')
        if (kind not in ('weapon','vehicle')or not isinstance(key,str)or not re.fullmatch('0x[0-9a-fA-F]{8}'if kind=='weapon'else'0x[0-9a-fA-F]{16}',key)
            or int(key,16)==0 or not isinstance(label,str)or not label.strip()or not label.isprintable()or len(label.encode())>240
            or label.lower().startswith(('unknown ','unidentified ','unlabeled '))or not row.get('category')or not row.get('source')or not row.get('label_basis')):raise _error('ordinary feature name/category/model provenance is unresolved')
        identity=kind,int(key,16)
        if identity in feature_ids:raise _error('duplicate feature identity')
        feature_ids.add(identity)
    audit=documents['audit_weapon_ids'];audit_ids=set()
    if (audit.get('schema')!='ProjectMandy.PreparedWeaponAudit'or audit.get('version')!=1 or audit.get('catalog_id')!=generation
        or audit.get('title_sha256')!=title or audit.get('catalog_mode')!='qualification'or audit.get('qualification_session')is not True
        or audit.get('disposable_data')is not True or audit.get('read_only')is not True or audit.get('no_mutation_authority')is not True
        or not isinstance(audit.get('items'),list)or len(audit['items'])>512):raise _error('audit identity generation/scope differs')
    for row in audit['items']:
        key=row.get('key')
        if not isinstance(key,str)or not re.fullmatch('0x[0-9a-fA-F]{8}',key)or not int(key,16)or int(key,16)in audit_ids:raise _error('invalid/duplicate audit weapon identity')
        audit_ids.add(int(key,16))
    if not {key for kind,key in feature_ids if kind=='weapon'}.issubset(audit_ids):raise _error('visible weapon is missing from the discovered audit identities')
    manifest=dict(manifest,validated_counts=dict(discovered=len(rows),resolved=len(selected),unresolved=len(rows)-len(selected)))
    return manifest,paths,items,categories,dict(path=str(path),sha256=supplied['sha256'],title_sha256=title)


def prepare(profile,root,*,emit=None):
    """Build one immutable query DB from already-validated external metadata."""
    sys.path.insert(0,str(REPO/'python'))
    from projectmandy_wardrobe.index import index_lock,inspect
    manifest,paths,items,categories,origin=load(profile)
    normal=profile.get('catalog_mode')=='prepared';mode='prepared'if normal else'qualification'
    generation=manifest['generation'];digest=hashlib.sha256((origin['sha256']+':cached-'+mode+'-v1').encode()).hexdigest()
    folder=private_path(root)/('cached-'+mode)/digest;folder.mkdir(parents=True,exist_ok=True)
    destination=folder/'wardrobe.sqlite3';published=folder/'index-receipt.private.json'
    response=dict(status='partial',source='full_compatible_catalog',body='current',catalog_id=generation,
        categories=categories,summary=[f'{len(items)} cached qualification choices; incomplete installation coverage.',manifest['input_scope']],
        caps={'browse':bool(items)},provenance=[origin],catalog_complete=False,trainer_ready=False,qualification=True)
    reused=False
    with index_lock(destination):
        immutable={}
        for key,source in paths.items():
            expected=manifest['files'][key]['sha256'];target=folder/(key+'.private.json')
            if sha256(source)!=expected:raise _error('external generation changed during preparation')
            if not target.exists():
                pending=target.with_name(target.name+'.'+uuid.uuid4().hex+'.tmp')
                try:
                    shutil.copy2(source,pending)
                    if sha256(pending)!=expected or sha256(source)!=expected:raise _error('external generation changed while caching')
                    pending.replace(target)
                finally:
                    if pending.exists():pending.unlink()
            if sha256(target)!=expected:raise _error('an immutable private file changed')
            immutable[key]=target
        if destination.exists():
            try:
                expected=read_json(published)
                reused=(expected.get('manifest_sha256')==origin['sha256'] and expected.get('fingerprint')==digest
                    and expected.get('item_count')==len(items) and sha256(destination)==expected.get('sqlite_sha256')
                    and inspect(destination,digest)==len(items))
            except (ValueError,sqlite3.Error,KeyError,TypeError):reused=False
            except OSError:reused=False
            if not reused:raise _error('existing immutable query index changed; preserve it and choose a fresh cache directory')
        else:
            temporary=destination.with_name(destination.name+'.'+uuid.uuid4().hex+'.tmp')
            try:
                with closing(sqlite3.connect(temporary))as db:
                    db.executescript('CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT NOT NULL);CREATE TABLE item(seq INTEGER PRIMARY KEY,id TEXT UNIQUE NOT NULL,category TEXT NOT NULL,body TEXT NOT NULL,native_key TEXT,state TEXT,value TEXT NOT NULL);CREATE INDEX by_category ON item(category,seq);CREATE INDEX by_body ON item(body,seq);CREATE INDEX by_variant ON item(native_key,state);')
                    db.executemany('INSERT INTO meta VALUES(?,?)',[('receipt',json.dumps(dict(origin,fingerprint=digest))),('response',json.dumps(response))])
                    db.executemany('INSERT INTO item VALUES(?,?,?,?,?,?,?)',[(n,row['id'],row['category'],row['body'],row['key'],row['state'],json.dumps(row,separators=(',',':')))for n,row in enumerate(items)])
                    db.commit()
                inspect(temporary,digest);temporary.replace(destination)
                write_json(published,dict(manifest_sha256=origin['sha256'],fingerprint=digest,item_count=len(items),sqlite_sha256=sha256(destination)))
            finally:
                if temporary.exists():temporary.unlink()
    context=dict(catalog_inputs=[],catalog_mode=mode,
        game_identity={'title_sha256':origin['title_sha256']},catalog_index=str(destination),catalog_index_fingerprint=digest,
        catalog_item_count=len(items),qualification_summary=f'{"Prepared metadata"if normal else"Qualification"}: {len(items)} ready / {manifest["validated_counts"]["unresolved"]} unresolved')
    if not normal:context.update(qualification_session=True,disposable_data=True)
    context_path=folder/'context.private.json';write_json(context_path,context)
    result=dict(version=1,mode=mode,state=mode,context_file=str(context_path),directory=str(root),
        available=True,catalog_complete=False,coverage_complete=False,trainer_ready=False,
        qualification_summary=context['qualification_summary'],source=manifest['input_scope'],external_manifest=origin,
        index=dict(path=str(destination),sha256=sha256(destination),fingerprint=digest,item_count=len(items),reused=reused),
        disposition_ledger=str(immutable['dispositions']),dispositions=manifest['validated_counts'],
        installation=dict(state=mode,projection_ready=True,coverage_complete=False,generation=generation),
        **{key:str(immutable[key])for key in ('wardrobe_browse','feature_catalogue','audit_weapon_ids')})
    if normal:result.update(prepared_metadata_only=True)
    else:result.update(qualification_session=True,disposable_data=True)
    write_json(folder/'preparation.private.json',result)
    if emit:emit('LARP_PROGRESS '+context['qualification_summary']+'; no game metadata scan or preparation process started.',flush=True)
    return result
