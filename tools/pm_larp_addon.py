"""Strict play-only staged-addon boundary; no renderer environment passthrough."""
from pathlib import Path
import re,shutil
from pm_runtime import private_path, read_json, sha256,write_json
from larp_launch_settings import validate as validate_settings

PAYLOADS={'core':'addon/shvi_core.dll','host_dll':'addon/ProjectMandyHost.dll',
          'trainer':'shvi/plugins/project_mandy.asi','native_bindings':'shvi/natives/1794606036.json'}
VALUES={
 'PROJECTMANDY_PUBLIC_RELEASE':{'1'},
 'PROJECT_MANDY_NPC_WARDROBE_LAB':{'0'},'PROJECT_MANDY_MODEL_REBUILD_LAB':{'0'},
 'PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE':{'0','1'},
 'SHVI_MODEL_LOOKUP_TRACE':{'0'},'SHVI_MODEL_IDENTITY_PROBE':{'0'},
 'PROJECT_MANDY_APPEARANCE':{'observe'},'PROJECT_MANDY_EXPERIMENTAL':{'0','1'},
 'PROJECT_MANDY_AUTO_FULL_OUTFIT':{'0'},'PROJECT_MANDY_SCENE_CENSUS':{'0'},
 'PROJECT_MANDY_REPLACEMENT_AUTOSTART':{'0'},'PROJECT_MANDY_REPLACEMENT_REDIRECT':{'0'},
 'PROJECT_MANDY_ITEM_VM_THUNK':{'0','1'},'PROJECT_MANDY_ITEM_VM_ZERO_TAIL':{'1'},
 'SHVI_EXPERIMENTAL_VEHICLE':{'0','1'},
 'PROJECTMANDY_NATIVE_TRAINER':{'0','1'},'PROJECTMANDY_CATALOG_MODE':{'installation','qualification','prepared','legacy'},
}
PATH_KEYS={'PROJECTMANDY_HOST_DLLS','SHVI_HOME','PROJECT_MANDY_HOST_LOG','PROJECT_MANDY_REPLACEMENT_PROFILE','LARP_NO_MODS','PROJECTMANDY_USER_SETTINGS_DIR'}

def path_value(value):
    if not isinstance(value,str) or not value or '\0' in value or ';' in value or not Path(value).is_absolute():
        raise ValueError('Addon paths must be explicit absolute paths without NUL/semicolon')
    return private_path(value)

def contained(path,root):
    if root not in path.parents:raise ValueError('Addon path escapes private session: '+str(path))
    return path


def metadata_files(mode):
    rows=(('wardrobe_browse','wardrobe-prepared.json',64<<20),('feature_catalogue','feature_catalogue.json',1<<20))
    return rows+(('audit_weapon_ids','weapon-audit-input.json',1<<20),) if mode=='qualification' else rows


def prepared_user_models(prepared, *, title, generation):
    """Project display-only model metadata; never infer playable authority.

    The existing browser checks full model identity and the observed Name alias.
    Unresolved rows remain accounted; only exact named joins become menu rows.
    Categories here use installed verified species metadata, not token guesses.
    """
    source=prepared.get('disposition_ledger') or (prepared.get('installation') or {}).get('index_file')
    if not source:return None,None
    source=path_value(source)
    if not source.is_file() or not 0<source.stat().st_size<=128<<20:
        raise ValueError('Prepared model ledger is missing or exceeds its bound')
    identity=sha256(source);document=read_json(source)
    if document.get('schema')!='ProjectMandy.InstallationCatalog' or document.get('version')!=1 or document.get('title_sha256')!=title or document.get('generation')!=generation:
        raise ValueError('Prepared model ledger identity differs')
    ledger=(document.get('coverage_report') or {}).get('ped_model_ledger')
    if ledger is None:return None,None
    if not isinstance(ledger,dict) or not isinstance(ledger.get('items'),list) or len(ledger['items'])>4096:
        raise ValueError('Prepared ped model ledger exceeds its bound')
    from projectmandy_catalog.ped_names import browser
    from projectmandy_catalog.ped_models import name_key
    references=[]
    for item in ledger['items']:
        for candidate in item.get('name_candidates',[]):
            name=candidate.get('internal_name')
            if not isinstance(name,str) or not re.fullmatch('[A-Za-z0-9_]{1,128}',name):
                raise ValueError('Prepared model name candidate is malformed')
            references.append(dict(model_key=item['model_key'],name32=hex(name_key(name)),
                internal_name=name,source=candidate.get('source',{})))
        if len(references)>65536:raise ValueError('Prepared model name references exceed their bound')
    projection,coverage=browser(ledger,references,include_unresolved=False)
    originals={int(item['model_key'],0):item for item in ledger['items']}
    if len(originals)!=len(ledger['items']):raise ValueError('Prepared ped ledger repeats a model identity')
    names={int(item['model_key'],0):item for item in coverage['items'] if item.get('display_resolved')}
    for row in projection['models']:
        key=int(row['key'],0);item=originals[key]
        # Exact installed identifier is readable without inventing breed names.
        row['label']=names[key]['internal_name'].replace('_',' ')
        for field in ('family_id','family_label','variant_label'):row.pop(field,None)
        row['category']='Other models'
        if item.get('species_verified')is True and item.get('species_kind')=='animal':
            species=item.get('species_label')
            if isinstance(species,str) and 0<len(species.encode('utf-8'))<=76 and not any(ord(c)<32 for c in species):
                row['category']='Animals / '+species
        reasons=[]
        if item.get('disposition')!='resolved':reasons.extend(item.get('blockers') or ['Installed model definition remains unresolved'])
        if item.get('spawn_blocked_reason'):reasons.append(item['spawn_blocked_reason'])
        if item.get('player_substitution_verified') is False:reasons.append('Player substitution was explicitly rejected for this model')
        if reasons:row['spawn_blocked_reason']='; '.join(str(reason) for reason in reasons).encode('utf-8')[:384].decode('utf-8',errors='ignore')
    if sha256(source)!=identity:raise ValueError('Prepared model ledger changed during projection')
    coverage.update(source_sha256=identity,generation=generation,title_sha256=title,
        taxonomy_basis='Verified installed species only; otherwise Other models')
    return projection,coverage


def stage_prepared_metadata(profile,prepared):
    """Stage one immutable display generation before process creation, not in plan()."""
    block=profile.get('projectmandy_addon')
    if not isinstance(block,dict) or block.get('enabled') is not True:return profile
    if not isinstance(prepared,dict):raise ValueError('Catalog preparation must precede addon launch')
    mode=prepared.get('mode','legacy')
    if mode not in ('installation','qualification','prepared','legacy'):raise ValueError('Unknown prepared catalog mode')
    qualification=mode=='qualification';partial=mode in ('qualification','prepared')
    if mode!='legacy' and profile.get('catalog_mode','installation')!=mode:raise ValueError('Prepared catalog mode differs from the selected profile')
    if qualification and (profile.get('catalog_mode')!='qualification' or profile.get('qualification_session') is not True or profile.get('disposable_data') is not True
        or prepared.get('qualification_session') is not True or prepared.get('disposable_data') is not True):
        raise ValueError('Qualification staging requires an explicit disposable qualification profile')
    # Native Settings injection has been retired. Migrate old saved profiles
    # while keeping the exact same prepared-catalog validation boundary.
    environment=dict(block.get('environment',{}),PROJECTMANDY_CATALOG_MODE=mode,PROJECTMANDY_NATIVE_TRAINER='0')
    if mode=='legacy':return dict(profile,native_trainer=False,projectmandy_addon=dict(block,environment=environment))
    installation=prepared.get('installation') or {}
    if partial:
        if installation.get('state')!=mode or installation.get('projection_ready') is not True or installation.get('coverage_complete') is not False or prepared.get('trainer_ready') is not False:
            raise ValueError('Qualification projection is absent or falsely claims trainer readiness')
    elif installation.get('state')!='ready' or installation.get('coverage_complete') is not True:
        raise ValueError('Installation catalogs are incomplete; playable launch refused')
    home=path_value(block.get('home'));session=path_value(block.get('session'))
    if home!=(session/'shvi').resolve():raise ValueError('Prepared metadata must use the fresh addon session')
    generation=installation.get('generation');metadata={}
    if not isinstance(generation,str) or not 0<len(generation.encode('utf-8'))<=128 or any(ord(c)<32 for c in generation):
        raise ValueError('Prepared catalog generation is invalid')
    title=sha256(Path(profile['game'])/'game_scarlett_master.exe')
    for key,name,bound in metadata_files(mode):
        source=path_value(prepared.get(key))
        if not source.is_file() or source.stat().st_size>bound:raise ValueError('Prepared metadata missing or exceeds bound: '+key)
        expected=sha256(source);document=read_json(source)
        if key=='wardrobe_browse':
            if document.get('schema')!='ProjectMandy.PreparedWardrobe' or document.get('version')!=1 or document.get('title_sha256')!=title or document.get('catalog_id')!=generation or document.get('status')!='available':
                raise ValueError('Prepared wardrobe identity or readiness differs')
            if partial and (document.get('coverage_complete')is not False or document.get('trainer_ready')is not False):
                raise ValueError('Partial prepared wardrobe cannot claim complete coverage or trainer readiness')
        elif key=='audit_weapon_ids':
            if document.get('schema')!='ProjectMandy.PreparedWeaponAudit' or document.get('catalog_mode')!='qualification' or document.get('title_sha256')!=title or document.get('catalog_id')!=generation:
                raise ValueError('Prepared audit identity differs')
        else:
            if document.get('version')!=1 or document.get('build')!=1794606036 or not isinstance(document.get('entries'),list):raise ValueError('Prepared feature catalog format differs')
            if partial and document.get('catalog_complete')is not False:raise ValueError('Partial prepared features cannot claim complete coverage')
        destination=home/name
        if destination.exists():
            if sha256(destination)!=expected:raise ValueError('Session contains another metadata generation; start a fresh launcher session')
        else:shutil.copy2(source,destination)
        if sha256(source)!=expected or sha256(destination)!=expected:raise ValueError('Prepared metadata changed during staging')
        metadata[key]={'path':str(destination),'sha256':expected,'bytes':destination.stat().st_size}
    manifest_path=session/'staging-manifest.private.json';manifest=read_json(manifest_path)
    destination=home/'user_models.json'
    prior=(manifest.get('prepared_metadata') or {}).get('files',{}).get('user_models')
    # A deliberately supplied user list wins; do not overwrite or relabel it.
    if not destination.exists() or prior is not None:
        models,coverage=prepared_user_models(prepared,title=title,generation=generation)
        if prior is not None and (models is None or not models['models']):
            raise ValueError('Session generated model projection no longer matches this generation')
        if coverage is not None:
            coverage_path=home/'model-name-coverage.private.json';write_json(coverage_path,coverage)
            if models['models']:
                import json
                raw=(json.dumps(models,indent=2,ensure_ascii=False)+'\n').encode('utf-8')
                if len(raw)>1<<20:raise ValueError('Prepared user model projection exceeds its bound')
                if destination.exists() and (read_json(destination)!=models or (prior is not None and sha256(destination)!=prior.get('sha256'))):
                    raise ValueError('Session contains another generated model projection')
                if not destination.exists():write_json(destination,models)
                if destination.stat().st_size>1<<20:raise ValueError('Prepared user model file exceeds its bound')
                metadata['user_models']={'path':str(destination),'sha256':sha256(destination),'bytes':destination.stat().st_size}
    manifest['prepared_metadata']={'generation':generation,'mode':mode,'title_sha256':title,'coverage_complete':not partial,'trainer_ready':not partial,'files':metadata}
    if qualification:manifest['prepared_metadata'].update(qualification_session=True,disposable_data=True)
    write_json(manifest_path,manifest)
    return dict(profile,native_trainer=False,projectmandy_addon=dict(block,environment=environment))

def validate_prepared_metadata(profile,home,manifest):
    """Read-only launch recheck of the immutable display generation and its files."""
    metadata=manifest.get('prepared_metadata')
    mode=metadata.get('mode')if isinstance(metadata,dict)else None
    qualification=mode=='qualification';partial=mode in ('qualification','prepared')
    if qualification:
        if profile.get('catalog_mode')!='qualification' or profile.get('qualification_session') is not True or profile.get('disposable_data') is not True or metadata.get('qualification_session') is not True or metadata.get('disposable_data') is not True or metadata.get('coverage_complete') is not False or metadata.get('trainer_ready') is not False:
            raise ValueError('Qualification metadata cannot be reused by an ordinary launch')
    elif mode=='prepared':
        if profile.get('catalog_mode')!='prepared' or metadata.get('coverage_complete')is not False or metadata.get('trainer_ready')is not False:
            raise ValueError('Prepared metadata must keep explicit partial coverage and fresh session qualification')
    elif not isinstance(metadata,dict) or mode!='installation' or metadata.get('coverage_complete') is not True:
        raise ValueError('Installation metadata must be prepared before playable launch')
    generation=metadata.get('generation')
    if not isinstance(generation,str) or not 0<len(generation.encode('utf-8'))<=128 or any(ord(c)<32 for c in generation):
        raise ValueError('Prepared catalog generation is invalid')
    if metadata.get('title_sha256')!=sha256(Path(profile['game'])/'game_scarlett_master.exe'):
        raise ValueError('Prepared metadata belongs to another installed executable')
    files=metadata.get('files')
    expected_files={row[0]for row in metadata_files(mode)}
    if isinstance(files,dict) and 'user_models'in files:expected_files.add('user_models')
    if not isinstance(files,dict) or set(files)!=expected_files:
        raise ValueError('Prepared metadata must include both display indexes')
    optional=(('user_models','user_models.json',1<<20),)if'user_models'in files else()
    for key,name,bound in metadata_files(mode)+optional:
        row=files[key]
        if not isinstance(row,dict):raise ValueError('Invalid prepared metadata receipt')
        path=path_value(row.get('path'));size=row.get('bytes');digest=row.get('sha256')
        if path!=(home/name).resolve() or type(size)is not int or not 0<size<=bound or not re.fullmatch('[0-9a-f]{64}',str(digest)):
            raise ValueError('Invalid prepared metadata file identity: '+key)
        if not path.is_file() or path.stat().st_size!=size or sha256(path)!=digest:
            raise ValueError('Prepared metadata changed: '+key)
    return {'mode':mode,'generation':generation,'files':files,'coverage_complete':not partial,'trainer_ready':not partial}


def addon_environment(profile,mode,*,catalog_pending=False):
    block=profile.get('projectmandy_addon')
    # Preload never validates/loads native addon payloads or restores its env.
    if mode!='play':return {},{'enabled':False,'reason':'preload never loads addons'}
    character=validate_settings(profile.get('launcher_settings',{})).get('character')
    if block is None:
        if character in ('mandy','vicki'):raise ValueError('Character replacement requires a configured ProjectMandy addon')
        return {},{'enabled':False,'reason':'no explicit addon profile'}
    if not isinstance(block,dict) or (block.get('enabled') is not None and type(block.get('enabled'))is not bool):raise ValueError('Invalid optional addon block')
    if block.get('enabled') is not True:
        if character in ('mandy','vicki'):raise ValueError('Character replacement requires the ProjectMandy addon enabled')
        return {},{'enabled':False,'reason':'addon explicitly disabled'}
    if block.get('version')!=1:raise ValueError('Unsupported addon profile version')
    session=path_value(block.get('session'));home=path_value(block.get('home'))
    if home!=(session/'shvi').resolve():raise ValueError('SHVI home must be session/shvi')
    for key in ('package','baseline_cache'):
        protected=Path(profile[key]).resolve()
        if session==protected or session in protected.parents or protected in session.parents:
            raise ValueError('Addon session overlaps preserved baseline')
    manifest_path=session/'staging-manifest.private.json'
    if not manifest_path.is_file() or manifest_path.stat().st_size>256*1024:raise ValueError('Bounded addon staging manifest required')
    manifest=read_json(manifest_path)
    if manifest.get('no_old_identity_receipts') is not True:raise ValueError('Fresh addon session manifest required')
    supplied=block.get('payloads',{})
    if not isinstance(supplied,dict) or set(supplied)!=set(PAYLOADS) or set(manifest.get('payloads',{}))!=set(PAYLOADS):
        raise ValueError('Exactly core, host_dll, trainer and native_bindings payloads required')
    verified={}
    for name,relative in PAYLOADS.items():
        entry=supplied[name]
        if not isinstance(entry,dict):raise ValueError('Addon payload entry must be an object')
        path=contained(path_value(entry.get('path')),session)
        expected=(session/relative).resolve();digest=entry.get('sha256');size=entry.get('bytes')
        if path!=expected or not re.fullmatch('[0-9a-f]{64}',str(digest)) or type(size)is not int or size<=0:
            raise ValueError('Invalid exact addon payload identity: '+name)
        frozen=manifest['payloads'][name]
        if path_value(frozen.get('path'))!=path or frozen.get('sha256')!=digest or frozen.get('bytes')!=size:
            raise ValueError('Addon payload differs from staging manifest: '+name)
        if not path.is_file() or path.stat().st_size!=size or sha256(path)!=digest:
            raise ValueError('Addon payload SHA/size changed: '+name)
        verified[name]={'path':str(path),'sha256':digest,'bytes':size}
    plugins={p.resolve() for p in (home/'plugins').iterdir() if p.is_file() and p.suffix.lower() in ('.asi','.dll')}
    if plugins!={Path(verified['trainer']['path'])}:raise ValueError('Unexpected executable addon plugin in SHVI home')
    libraries={p.resolve() for p in (session/'addon').iterdir() if p.is_file() and p.suffix.lower()=='.dll'}
    if libraries!={Path(verified['core']['path']),Path(verified['host_dll']['path'])}:raise ValueError('Unexpected addon library in session')
    native=block.get('environment',{})
    if not isinstance(native,dict) or set(native)-set(VALUES)-PATH_KEYS:raise ValueError('Unapproved addon environment key')
    for key,value in native.items():
        if not isinstance(value,str) or '\0' in value or len(value)>32760:raise ValueError('Invalid addon environment value')
        if key in VALUES and value not in VALUES[key]:raise ValueError('Unapproved addon environment value: '+key)
    env={key:value for key,value in native.items() if key in VALUES}
    env['PROJECTMANDY_NATIVE_TRAINER']='0'
    if 'PROJECTMANDY_USER_SETTINGS_DIR' in native:
        state_root=profile.get('addon_home_state_root')
        if not state_root:raise ValueError('User settings require an explicit shared state root')
        settings=path_value(native['PROJECTMANDY_USER_SETTINGS_DIR'])
        if settings!=path_value(state_root)/'trainer-settings':raise ValueError('Trainer settings must use the shared state root')
        env['PROJECTMANDY_USER_SETTINGS_DIR']=str(settings)

    prepared=None
    if native.get('PROJECTMANDY_CATALOG_MODE') in ('installation','qualification','prepared') and not catalog_pending:
        prepared=validate_prepared_metadata(profile,home,manifest)
        if prepared['mode']!=native['PROJECTMANDY_CATALOG_MODE']:raise ValueError('Addon catalog mode differs from staged metadata')
    # Core first, host callback second; caller cannot supply another DLL list.
    dlls=verified['core']['path']+';'+verified['host_dll']['path']
    if 'PROJECTMANDY_HOST_DLLS' in native:
        selected=native['PROJECTMANDY_HOST_DLLS'].split(';')
        if len(selected)!=2 or [path_value(p) for p in selected]!=[Path(verified['core']['path']),Path(verified['host_dll']['path'])]:
            raise ValueError('Addon host DLL list must be exact core then host order')
    if 'SHVI_HOME' in native and path_value(native['SHVI_HOME'])!=home:raise ValueError('Addon SHVI_HOME changed')
    if 'LARP_NO_MODS' in native and native['LARP_NO_MODS']!='1':raise ValueError('Implicit native mod discovery must stay disabled')
    log=path_value(native.get('PROJECT_MANDY_HOST_LOG',str(session/'mandy-host.log')))
    if log.parent!=session or log.suffix.lower()!='.log':raise ValueError('Addon host log must be a session-root .log file')
    env.update(PROJECTMANDY_HOST_DLLS=dlls,SHVI_HOME=str(home),PROJECT_MANDY_HOST_LOG=str(log),LARP_NO_MODS='1')
    replacement=None
    if 'PROJECT_MANDY_REPLACEMENT_PROFILE' in native:
        replacement=contained(path_value(native['PROJECT_MANDY_REPLACEMENT_PROFILE']),home)
        relative=replacement.relative_to(session).as_posix()
        rows=[row for row in manifest.get('files',[]) if str(row.get('path','')).replace('\\','/')==relative]
        if len(rows)!=1 or not replacement.is_file() or replacement.stat().st_size>16384 or sha256(replacement)!=rows[0].get('sha256'):
            raise ValueError('Replacement profile must match bounded staged manifest file')
        if not isinstance(read_json(replacement),dict):raise ValueError('Replacement profile must be an object')
        env['PROJECT_MANDY_REPLACEMENT_PROFILE']=str(replacement)
    armed=character in ('mandy','vicki')
    # The addon owns the small build-bound Mandy/Vicki interoperability profiles.
    # An external profile is optional, but when explicitly supplied must validate.
    if character=='vicki' and replacement is not None:
        document=read_json(replacement);entry=document.get('profiles',{}).get('vicki')
        if type(document.get('version'))is not int or document['version']!=1 or document.get('game_build')!=1794606036 or not isinstance(entry,dict):
            raise ValueError('Vicki replacement profile does not match the qualified game build')
        for key,bits in (('model',64),('model_name',32),('outfit',32)):
            text=entry.get(key)
            if not isinstance(text,str) or not re.fullmatch(r'0x[0-9a-fA-F]+|[0-9]+',text):raise ValueError('Invalid Vicki replacement identity')
            number=int(text,16 if text.startswith('0x') else 10)
            if not 0<number<1<<bits:raise ValueError('Vicki replacement identity is out of range')
        label=entry.get('label')
        if not isinstance(label,str) or not 0<len(label.encode('utf-8'))<=48 or any(ord(c)<32 for c in label):raise ValueError('Invalid Vicki replacement label')
    if character:
        # These are generated only from an explicit typed user selection after
        # exact addon/profile validation. Raw startup overrides remain refused.
        env.update(PROJECT_MANDY_REPLACEMENT_TARGET=character,
                   PROJECT_MANDY_REPLACEMENT_AUTOSTART='1' if armed else '0',
                   PROJECT_MANDY_REPLACEMENT_REDIRECT='1' if armed else '0')
        if armed:env['PROJECT_MANDY_EXPERIMENTAL']='1'
    return env,{'enabled':True,'session':str(session),'home':str(home),'payloads':verified,'prepared_metadata':prepared,
                'catalog_readiness':'pending' if catalog_pending else 'validated',
                'manifest_sha256':sha256(manifest_path),'replacement_profile':str(replacement) if replacement else None,
                'replacement_selection':{'requested':character,'startup_armed':armed,'profile_source':'explicit staged profile'if replacement else'built-in build-bound profile','scope':'Logical Lucia only; addon waits for current-process qualification and stable player; appearance not yet confirmed'},
                'qualification':'fresh PID/creation feature qualification still required; explicit startup selection awaits addon checks' if armed else 'fresh PID/creation feature qualification still required; no automatic appearance writes',
                'input_blocking':'LARP keyboard/mouse blocking is not qualified by payload validation'}
