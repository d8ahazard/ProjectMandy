"""Relocatable launcher with one configurable LocalAppData storage root."""
from __future__ import annotations
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import uuid


FRONTEND='ProjectMandy_Launcher.exe'
RUNTIME='app/bin/ProjectMandy.exe'
# Packages assembled before the rename; read and verified, never produced.
LEGACY_FRONTEND='ProjectMandy.exe'
LEGACY_RUNTIME='app/bin/larp.exe'

SHADER_POLICIES=('replacement-pack','translated-only')
TRANSLATED_SHADER_WARNING=('Translated shaders only: replacement shaders are disabled. '
                           'Performance and rendering fidelity are unqualified in this mode.')


def resolve_shader_policy(value):
    policy=value.get('shader_policy','replacement-pack')
    if not isinstance(policy,str) or policy not in SHADER_POLICIES:
        raise ValueError('shader_policy must be replacement-pack or translated-only')
    return policy


NATIVE_BINDING_POLICIES=('required-file','qualified-local-generation-v1','licensed-scripthook-db-v1')


def resolve_native_bindings_policy(value):
    policy=value.get('native_bindings_policy','required-file')
    if not isinstance(policy,str) or policy not in NATIVE_BINDING_POLICIES:
        raise ValueError('native_bindings_policy must be required-file, qualified-local-generation-v1 or licensed-scripthook-db-v1')
    return policy


def shader_policy_warnings(policy):
    return [TRANSLATED_SHADER_WARNING] if policy=='translated-only' else []


def digest(path):
    value=hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda:stream.read(1024*1024),b''):value.update(block)
    return value.hexdigest()


def load(path):return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def write(path,value):
    path=Path(path);path.parent.mkdir(parents=True,exist_ok=True)
    temporary=path.with_name(path.name+'.'+uuid.uuid4().hex+'.tmp')
    temporary.write_text(json.dumps(value,indent=2)+'\n',encoding='utf-8')
    os.replace(temporary,path)


def member(root,name):
    if not isinstance(name,str) or not name or '\\' in name:raise ValueError('Invalid package member')
    from pathlib import PureWindowsPath
    if PureWindowsPath(name).drive or name.startswith('/'):raise ValueError('Invalid absolute package member')
    path=(root/name).resolve()
    if root.resolve() not in path.parents:raise ValueError('Package member escapes package')
    if any(part in ('..','.') for part in Path(name).parts):raise ValueError('Unsafe package member')
    return path


def data_root(root):
    root=Path(root).resolve()
    if (root/'Data/portable-manifest.json').is_file():return root/'Data'
    return root


def package_root(root):
    """Payload lookup uses Data; the immutable v2 boundary includes its parent."""
    payload=data_root(root)
    if payload.name.lower()=='data':return payload.parent
    manifest=payload/'portable-manifest.json'
    if manifest.is_file() and load(manifest).get('version')==2:return payload.parent
    return payload


def configured_path(value,root):
    path=Path(value).expanduser()
    return (path if path.is_absolute() else root/path).resolve()


def state_root(root,config):
    override=os.environ.get('PROJECTMANDY_DATA_DIR') or config.get('state_root')
    if override:return external(override,root)
    local=os.environ.get('LOCALAPPDATA')
    if not local or not Path(local).is_absolute():
        raise ValueError('Windows LocalAppData is unavailable; set PROJECTMANDY_DATA_DIR to your data folder')
    return external(Path(local)/'ProjectMandy',root)


PRIVATE_SETTINGS=('native_bindings','replacement_profile','wardrobe_context','wardrobe_label_input','wardrobe_label_input_sha256','qualification_catalog_manifest','prepared_catalog_manifest','user_models')
PUBLIC_CATALOG_MODES=(None,'installation','prepared')


def preferences(root):
    """Package defaults are read-only; user preferences live with all other state."""
    root=data_root(root);defaults=load(root/'portable-settings.json')
    path=state_root(root,defaults)/'portable-settings.json'
    if path.is_file():
        if path.stat().st_size>1<<20:raise ValueError('Portable preferences exceed the size bound')
        saved=load(path)
        if not isinstance(saved,dict):raise ValueError('Portable preferences must be a JSON object')
        saved={k:v for k,v in saved.items() if k!='state_root'}
        if load(root/'portable-manifest.json').get('schema')=='ProjectMandy.Portable':
            # Older private and test packages wrote their own prerequisites into
            # this shared file. A public package never honors them, so they are
            # left out instead of blocking every launch.
            stale=[k for k in PRIVATE_SETTINGS if saved.get(k)]
            if saved.get('catalog_mode')not in PUBLIC_CATALOG_MODES:stale.append('catalog_mode')
            for key in stale:saved.pop(key,None)
            if stale:print('Ignoring settings from an older ProjectMandy package: '+', '.join(stale),file=sys.stderr,flush=True)
        defaults.update(saved)
    return defaults,path


def runtime_path(manifest):
    names={row.get('path') for row in manifest.get('files',[])}
    return LEGACY_RUNTIME if LEGACY_RUNTIME in names and RUNTIME not in names else RUNTIME


def frontend_path(root,manifest):
    if manifest['version']!=2:return root/'app/ProjectMandyLauncher.exe'
    return root.parent/(manifest['frontend'].get('path') or FRONTEND)


def verify(root):
    root=data_root(root);manifest=load(root/'portable-manifest.json')
    policy=resolve_shader_policy(manifest)
    resolve_native_bindings_policy(manifest)
    if policy=='translated-only' and (manifest.get('shader_files') or any(row.get('path','').startswith('payload/shader-replace/') for row in manifest.get('files',[]))):
        raise ValueError('Translated-only portable must not contain replacement shader payloads')
    if manifest.get('schema')not in ('ProjectMandy.PrivatePortable','ProjectMandy.Portable') or manifest.get('version')not in (1,2):
        raise ValueError('Unsupported portable manifest')
    public=manifest.get('schema')=='ProjectMandy.Portable'
    if public:
        if manifest.get('distribution')!='public-release' or manifest.get('private_inputs'):
            raise ValueError('Public portable cannot contain private prerequisites')
        if manifest.get('native_bindings_policy')!='licensed-scripthook-db-v1':
            raise ValueError('Public portable requires licensed local native metadata preparation')
        if not manifest.get('release_version') or not manifest.get('components'):
            raise ValueError('Public portable requires version and component attribution')
    names=set()
    for row in manifest['files']:
        name=row['path']
        if name in names:raise ValueError('Duplicate package member')
        if public and (name.split('/')[0]in ('setup','saves','catalog-index','runtime-cache') or row.get('redistributable')is False):raise ValueError('Private input in public portable: '+name)
        names.add(name);path=member(root,name)
        if path.is_symlink() or not path.is_file() or path.stat().st_size!=row['bytes'] or digest(path)!=row['sha256']:
            raise ValueError('Portable payload changed: '+name)
    if manifest['version']==2:
        row=manifest['frontend']
        if row.get('path') not in (FRONTEND,LEGACY_FRONTEND):raise ValueError('Portable frontend changed')
        path=root.parent/row['path']
        if path.is_symlink() or not path.is_file() or digest(path)!=row['sha256'] or path.stat().st_size!=row['bytes']:
            raise ValueError('Portable frontend changed')
    if public:
        import shipped_catalog
        shipped_catalog.check_manifest(manifest)
        expected=names|{'portable-settings.json','portable-manifest.json'}
        actual={p.relative_to(root).as_posix()for p in root.rglob('*')if p.is_file()}
        if actual!=expected:raise ValueError('Public portable contains files outside its reviewed manifest')
    return manifest


def external(path,root):
    root=data_root(root);value=configured_path(path,root);boundary=package_root(root)
    if value==boundary or boundary in value.parents:
        raise ValueError('Writable state and generated metadata must stay outside the whole immutable application package')
    return value


def copy_checked(source,destination,expected):
    source=Path(source)
    if not source.is_file() or digest(source)!=expected:raise ValueError('Dependency changed: '+str(source))
    destination=Path(destination);destination.parent.mkdir(parents=True,exist_ok=True)
    if destination.exists():
        if digest(destination)!=expected:raise ValueError('Existing private dependency differs: '+str(destination))
    else:shutil.copy2(source,destination)


def save_pickup(data,state,game,config):
    """Copy the newest LARP/VODKA/earlier-ProjectMandy saves only into an empty profile."""
    try:
        from save_sources import auto_pickup
        return auto_pickup(data,state,game=game,enabled=config.get('auto_import_saves',True) is not False and config.get('disposable_data') is not True)
    except Exception as exc:  # Save pickup is a convenience; it never blocks launching.
        print('Save pickup notice: '+str(exc),file=sys.stderr,flush=True)
        return {'action':'error','error':str(exc)}


def prepare(root,config=None,*,game_directory=None,emit_notice=True,pickup_saves=False):
    """No process inspection, mutation or launch. No old authority is copied."""
    root=data_root(root);manifest=verify(root)
    config=preferences(root)[0] if config is None else config
    config=dict(config)
    if manifest.get('schema')=='ProjectMandy.Portable':
        if any(config.get(key)for key in PRIVATE_SETTINGS):raise ValueError('Public portable prepares its own metadata; private prerequisite overrides are unavailable')
        if config.get('catalog_mode')not in PUBLIC_CATALOG_MODES:raise ValueError('Public portable requires installation-driven preparation')
    if game_directory is not None:config['game_directory']=game_directory
    state=state_root(root,config)
    if not config.get('game_directory'):raise ValueError('Choose the installed game folder in ProjectMandy')
    game=configured_path(config['game_directory'],root)
    boundary=package_root(root)
    if game==boundary or boundary in game.parents:raise ValueError('Game installation must stay outside the portable package')
    if not (game/'game_scarlett_master.exe').is_file():raise ValueError('Choose the installed game folder in ProjectMandy')
    # Cache formats and entry identities are checked by LARP itself: translated
    # source/settings, PSO description, adapter and driver. An EXE hash here
    # discarded all of those reusable entries after every launcher/runtime fix.
    # Keep shader policies separate; explicit user paths still take precedence.
    key='larp-cache-v1'+('-translated-only' if resolve_shader_policy(manifest)=='translated-only' else '')
    cache=external(config.get('cache_directory') or state/'runtime-cache'/key,root)
    data=external(config.get('data_directory') or state/'game-data',root)
    if cache==data or cache in data.parents or data in cache.parents:raise ValueError('Cache and saved game data must be separate')
    for target in (state,cache,data):
        if target==game or game in target.parents or target in game.parents:raise ValueError('Writable state overlaps game installation')
    state.mkdir(parents=True,exist_ok=True);cache.mkdir(parents=True,exist_ok=True);data.mkdir(parents=True,exist_ok=True)
    pickup=save_pickup(data,state,game,config) if pickup_saves else {'action':'not-requested'}
    policy=resolve_shader_policy(manifest)
    shader_root=state/'portable-dependencies'/manifest['shader_fingerprint'] if policy=='replacement-pack' else None
    shader_files=[]
    for row in manifest['shader_files'] if shader_root else []:
        source=member(root,'payload/shader-replace/'+row['path']);destination=shader_root/row['path']
        copy_checked(source,destination,row['sha256']);shader_files.append(dict(row))
    session=state/'portable-sessions'/(datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S')+'-'+uuid.uuid4().hex[:8])
    session.mkdir(parents=True,exist_ok=False)
    template=load(root/'profile-template.json')
    profile=dict(template)
    if manifest.get('schema')=='ProjectMandy.PrivatePortable' and 'pipeline_startup' in config:
        if config['pipeline_startup'] not in ('recorded','selective'):
            raise ValueError('Unknown pipeline startup policy')
        profile['pipeline_startup']=config['pipeline_startup']
    if config.get('catalog_mode')is not None:
        if config['catalog_mode']not in ('installation','qualification','prepared','legacy'):raise ValueError('Choose a supported catalog preparation mode')
        profile['catalog_mode']=config['catalog_mode']
    if manifest.get('catalog_reader'):
        reader=manifest['catalog_reader'];profile['installation_catalog_reader']={'path':str(member(root,reader['path'])),'sha256':reader['sha256']}
    profile.update(game=str(game),package=str(root/'app'),engine={'path':str(root/runtime_path(manifest)),'sha256':manifest['runtime_sha256']},
                   original_release={'path':str(root/'identity/larp-original.exe'),'sha256':manifest['original_release_sha256']},
                   cache=str(cache),baseline_cache=str(state/'preserved-baseline-unused'),data=str(data),
                   shader_policy=policy,shader_pack=str(shader_root) if shader_root else None,shader_files=shader_files,catalog_directory=str(state/'catalog-index'),settings_policy='user')
    profile.update(manage_addon_home=True,addon_home_state_root=str(state))
    from installation_catalog import default_registry
    profile.setdefault('catalog_registry',str(default_registry()))
    if manifest['version']==2:profile.update(allow_owned_home_migration=True,initialize_graphics_from_manifest=True)
    # Optional local metadata remains external; never copy a recovered catalog.
    for key in ('wardrobe_context','wardrobe_label_input','wardrobe_label_input_sha256'):
        if config.get(key):profile[key]=str(configured_path(config[key],root)) if key!='wardrobe_label_input_sha256' else config[key]
    if manifest.get('private_inputs',{}).get('wardrobe_context') and config.get('wardrobe_context'):
        profile.update(stage_private_context(root,manifest,state,configured_path(config['wardrobe_context'],root)))
    if config.get('qualification_catalog_manifest') is not None:
        supplied=config['qualification_catalog_manifest']
        if (not isinstance(supplied,dict)or config.get('catalog_mode')!='qualification'
            or config.get('qualification_session')is not True or config.get('disposable_data')is not True):
            raise ValueError('External qualification catalogs require catalog_mode=qualification, qualification_session=true and disposable_data=true')
        profile.update(catalog_mode='qualification',qualification_session=True,disposable_data=True,portable_root=str(boundary),
            qualification_catalog_manifest={'path':str(external(supplied.get('path',''),root)),'sha256':supplied.get('sha256')})
    if config.get('prepared_catalog_manifest')is not None:
        supplied=config['prepared_catalog_manifest']
        if config.get('qualification_catalog_manifest')is not None or not isinstance(supplied,dict)or profile.get('catalog_mode')!='prepared':
            raise ValueError('Prepared catalogs require explicitly selected catalog_mode=prepared and one external manifest')
        profile.update(prepared_catalog_manifest={'path':str(external(supplied.get('path',''),root)),'sha256':supplied.get('sha256')},portable_root=str(boundary))
    binding_policy=resolve_native_bindings_policy(manifest);binding_receipt=None
    profile['native_bindings_policy']=binding_policy
    if manifest.get('display_catalog'):
        import shipped_catalog
        profile.update(display_catalog=manifest['display_catalog'], catalog_mode='prepared', pipeline_startup='recorded')
        stamp=shipped_catalog.title_stamp(game)
    if config.get('enable_addon',True):
        bindings=configured_path(config['native_bindings'],root) if config.get('native_bindings') else None
        expected=manifest.get('native_bindings_sha256')
        if bindings is None and binding_policy in ('qualified-local-generation-v1','licensed-scripthook-db-v1'):
            if binding_policy=='licensed-scripthook-db-v1':
                from native_binding_preparation import prepare_licensed as prepare_native_bindings
            else:
                from native_binding_preparation import prepare as prepare_native_bindings
            binding_receipt=prepare_native_bindings(game/'game_scarlett_master.exe',state)
            if not isinstance(binding_receipt,dict) or not {'path','sha256','bytes','contracts_hash','contract_count','coverage','reused'}<=set(binding_receipt):
                raise ValueError('Local native binding preparation returned an incomplete receipt')
            if (type(binding_receipt['contract_count'])is not int or not 0<binding_receipt['contract_count']<=65536
                    or type(binding_receipt['bytes'])is not int or not 0<binding_receipt['bytes']<=32*1024*1024
                    or binding_receipt['coverage']not in ('reviewed-source-contract-subset','licensed-scripthook-native-database')
                    or not isinstance(binding_receipt['contracts_hash'],str) or len(binding_receipt['contracts_hash'])!=64
                    or any(c not in '0123456789abcdef' for c in binding_receipt['contracts_hash'])
                    or type(binding_receipt['reused'])is not bool):
                raise ValueError('Local native binding preparation returned invalid bounded coverage metadata')
            bindings=Path(binding_receipt['path']).resolve();expected=binding_receipt['sha256']
            if not bindings.is_relative_to(state.resolve()) or bindings.is_symlink() or not bindings.is_file() or bindings.stat().st_size!=binding_receipt['bytes']:
                raise ValueError('Generated native bindings must match a contained local preparation receipt')
            profile['native_binding_preparation']=dict(binding_receipt)
        if not bindings or not Path(bindings).is_file():raise ValueError('Trainer requires local native_bindings in portable-settings.json; no recovered table ships in this package')
        if not isinstance(expected,str) or len(expected)!=64 or any(c not in '0123456789abcdef' for c in expected):
            raise ValueError('Explicit native bindings need the package-qualified SHA256; clear the override to use local generation where supported')
        addon=session/'addon';home=addon/'shvi';payloads={}
        for name,relative in (('core','addon/shvi_core.dll'),('host_dll','addon/ProjectMandyHost.dll'),('trainer','shvi/plugins/project_mandy.asi')):
            row=manifest['addon_payloads'][name];destination=addon/relative
            copy_checked(member(root,row['path']),destination,row['sha256'])
            payloads[name]={'path':str(destination),'sha256':row['sha256'],'bytes':destination.stat().st_size}
        destination=home/'natives/1794606036.json';destination.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(bindings,destination)
        if digest(destination)!=expected:raise ValueError('Local native bindings differ from the qualified input')
        payloads['native_bindings']={'path':str(destination),'sha256':expected,'bytes':destination.stat().st_size}
        environment=dict(manifest['addon_environment'])
        environment['PROJECTMANDY_USER_SETTINGS_DIR']=str(state/'trainer-settings')
        environment.update(PROJECTMANDY_HOST_DLLS=payloads['core']['path']+';'+payloads['host_dll']['path'],SHVI_HOME=str(home),PROJECT_MANDY_HOST_LOG=str(addon/'mandy-host.log'))
        files=[]
        # A private exclusion list is an optional input, never a portable payload.
        scripts=state/'trainer-settings'/'mission-scripts.private.txt'
        if scripts.is_file():
            expected_scripts='3e50a4360f5b433e495feca2faafa50a0e83b8e5f5ba4ea22f82c19c3a260ac2'
            if scripts.stat().st_size==945 and digest(scripts)==expected_scripts:
                path=home/scripts.name
                copy_checked(scripts,path,expected_scripts)
                files.append({'path':path.relative_to(addon).as_posix(),'bytes':945,'sha256':expected_scripts})
            else:
                print('Unrecognized mission list. Timed weather and story locks stay unavailable.',file=sys.stderr,flush=True)
        models=config.get('user_models')
        if models:
            source=configured_path(models,root)
            if not source.is_file() or not 0<source.stat().st_size<=1<<20:raise ValueError('User models require a bounded local JSON list')
            selected=load(source)
            if not isinstance(selected,dict) or set(selected)-{'schema','version','models'} or selected.get('schema')!='ProjectMandy.UserModels' or selected.get('version')!=1:
                raise ValueError('Unsupported user model list')
            rows=selected.get('models')
            if not isinstance(rows,list) or not 1<=len(rows)<=4096:raise ValueError('User model list must contain1 to4096 entries')
            import re
            for row in rows:
                if not isinstance(row,dict) or set(row)-{'kind','label','name','key','category','family_id','family_label','variant_label','spawn_blocked_reason'} or row.get('kind') not in ('ped','object','vehicle'):raise ValueError('Invalid typed user model')
                label=row.get('label',row.get('name',''));key=row.get('key');name=row.get('name')
                if not isinstance(label,str) or not 0<len(label)<=192 or any(ord(c)<32 or ord(c)==127 for c in label):raise ValueError('User model needs a readable bounded label')
                category=row.get('category','')
                if not isinstance(category,str) or len(category.encode('utf-8'))>96 or any(ord(c)<32 or ord(c)==127 for c in category):raise ValueError('User model category must be printable and at most96 UTF-8 bytes')
                for field,limit in (('family_id',128),('family_label',192),('variant_label',96)):
                    value=row.get(field,'')
                    if not isinstance(value,str) or len(value.encode('utf-8'))>limit or any(ord(c)<32 or ord(c)==127 for c in value):raise ValueError('User model family fields must be bounded printable strings')
                reason=row.get('spawn_blocked_reason','')
                if not isinstance(reason,str) or len(reason.encode('utf-8'))>384 or any(ord(c)<32 or ord(c)==127 for c in reason):raise ValueError('User model spawn rejection must be a bounded printable string')
                if key is not None:
                    if name is not None or not isinstance(key,str) or not re.fullmatch('0x[0-9a-fA-F]{9,16}',key) or int(key,16)==0:raise ValueError('Use an exact full64 model identity')
                elif not isinstance(name,str) or not re.fullmatch('[A-Za-z0-9_]{1,128}',name):raise ValueError('Use an exact model name or full64 identity')
            model_package_root=str(Path(__file__).resolve().parents[1]/'python')
            if model_package_root not in sys.path:sys.path.insert(0,model_package_root)
            from projectmandy_catalog.ped_names import enrich_user_models
            selected=enrich_user_models(selected)
            path=home/'user_models.json';write(path,selected)
            files.append({'path':path.relative_to(addon).as_posix(),'bytes':path.stat().st_size,'sha256':digest(path)})
        placement=config.get('menu_layout')
        if placement and not configured_path(placement,root).is_file():
            # A stale optional preference must not block launching; the
            # trainer falls back to its default menu placement.
            print('Preparation notice: saved menu placement file is missing; using the default placement.',file=sys.stderr,flush=True)
            placement=None
        if placement:
            # Placement is an authored user preference, not mutation authority.
            # Reuse the existing bounded parser and retain only schema/x/y.
            from ui_preferences import bounded,layout
            selected=layout(json.loads(bounded(configured_path(placement,root),4096)))
            if selected is None:raise ValueError('Invalid menu_layout placement preference')
            path=home/'menu_layout.json';write(path,selected)
            files.append({'path':path.relative_to(addon).as_posix(),'bytes':path.stat().st_size,'sha256':digest(path)})
        replacement=config.get('replacement_profile')
        if replacement:
            path=home/'replacement_profiles.private.json';shutil.copy2(configured_path(replacement,root),path)
            if path.stat().st_size>16384 or not isinstance(load(path),dict):raise ValueError('Invalid bounded replacement profile')
            environment['PROJECT_MANDY_REPLACEMENT_PROFILE']=str(path)
            files.append({'path':path.relative_to(addon).as_posix(),'bytes':path.stat().st_size,'sha256':digest(path)})
        staging={'version':1,'no_old_identity_receipts':True,'no_pending_requests_copied':True,'payloads':payloads,'files':files}
        if manifest.get('display_catalog'):
            if stamp != shipped_catalog.title_stamp(game):
                raise ValueError('The game changed during setup. Reopen the launcher.')
            staging['prepared_metadata']=shipped_catalog.stage(root,home,binding_receipt,stamp)
            shipped_catalog.install_salon(root, state/'trainer-settings')
            environment['PROJECTMANDY_CATALOG_MODE']='prepared'
        write(addon/'staging-manifest.private.json',staging)
        profile['projectmandy_addon']={'version':1,'enabled':True,'session':str(addon),'home':str(home),'payloads':payloads,'environment':environment}
    else:
        profile['launcher_settings']=dict(profile['launcher_settings'],character='off')
    if manifest.get('schema')=='ProjectMandy.Portable':
        profile['auto_start']=False
        profile['preload_pipeline_diagnostics']=False
        profile['skin_trace']=False
        if isinstance(profile.get('projectmandy_addon'),dict):
            profile['projectmandy_addon']['environment'].update(PROJECTMANDY_PUBLIC_RELEASE='1',
                PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE='0',PROJECT_MANDY_NPC_WARDROBE_LAB='0',
                PROJECT_MANDY_MODEL_REBUILD_LAB='0',PROJECT_MANDY_SCENE_CENSUS='0',
                SHVI_MODEL_LOOKUP_TRACE='0',SHVI_MODEL_IDENTITY_PROBE='0')
    if manifest['version']==2:
        from larp_launch_settings import ensure_settings
        ensure_settings(profile)
    has_settings=any(data.glob('*/settings.ini'))
    setup={'schema':'ProjectMandy.PortableSetup','version':1,'settings_file_present':has_settings,
           'full_graphics_choices':'ready for existing native settings file' if has_settings else 'pending native first initialization',
           'limitation':None if has_settings else 'The backend can edit full graphics choices only after the runtime creates its own settings.ini; no account/profile directory ID is invented. Core environment-backed choices still apply. Reopen the launcher after first initialization before relying on all graphics controls.'}
    setup['shader_policy']=policy;setup['warnings']=shader_policy_warnings(policy);setup['save_pickup']=pickup
    setup['native_bindings_policy']=binding_policy
    if binding_receipt is not None:
        setup['native_binding_preparation']={key:binding_receipt[key] for key in ('sha256','bytes','contracts_hash','contract_count','coverage','reused','appearance_ready','unsupported_required_contracts','gameplay_qualification','metadata_sha256','source_url','license','license_path','attribution_path','denied_count','local_validated_count') if key in binding_receipt}
        if binding_receipt['coverage']=='reviewed-source-contract-subset':setup['warnings'].append('Locally generated native bindings cover a reviewed source-contract subset ('+str(binding_receipt['contract_count'])+' mappings); unsupported actions remain unavailable.')
        else:setup['warnings'].append('Licensed native metadata prepared locally ('+str(binding_receipt['contract_count'])+' mappings). Metadata coverage is not live gameplay qualification.')
    write(session/'portable-setup.private.json',setup)
    if emit_notice:
        for warning in setup['warnings']:print('Preparation notice: '+warning,flush=True)
    if not has_settings and emit_notice:print('First-launch notice: '+setup['limitation'],flush=True)
    path=session/'profile.private.json';write(path,profile)
    frontend_cache=external(config.get('frontend_cache_directory') or state/'portable-frontend',root)
    if frontend_cache!=state and state not in frontend_cache.parents:raise ValueError('Frontend cache must stay inside state_root')
    settings=frontend_cache/'launcher/settings.ini';settings.parent.mkdir(parents=True,exist_ok=True)
    if not settings.exists():
        character={'off':1,'mandy':2,'vicki':3}.get(profile['launcher_settings'].get('character'),0)
        console={'series-s':1,'series-x':2}.get(profile['launcher_settings'].get('console'),0)
        lines=['backend=1','preload=0','console='+str(console),'character='+str(character),'graphics_model=1']
        for group in ('graphics','performance'):
            lines.extend(group+'.'+key+'='+str(value) for key,value in profile['launcher_settings'].get(group,{}).items())
        settings.write_text('\n'.join(lines)+'\n',encoding='utf-8')
    env=dict(os.environ)
    env.update(PROJECTMANDY_BACKEND='larp',PROJECTMANDY_RUNTIME=profile['engine']['path'],PROJECTMANDY_LAUNCH_PROFILE=str(path),
               PROJECTMANDY_LAUNCH_HELPER=str(root/'tools/pm_larp_backend.py'),PROJECTMANDY_PYTHON=str(root/'python-runtime/python.exe') if manifest['version']==2 else sys.executable,
               PROJECTMANDY_PORTABLE_ROOT=str(root),
               PROJECTMANDY_PRIVATE_DIR=str(state),VICTORY_CACHE_DIR=str(frontend_cache),VICTORY_DATA_DIR=str(state/'frontend-data'),VICTORY_GAME_DIR=str(game),PYTHONIOENCODING='utf-8')
    env.pop('PYTHONHOME',None)
    if policy=='translated-only':env['LARP_SHADER_REPLACE']='0'
    env['PYTHONPYCACHEPREFIX']=str(state/'python-bytecode')
    # Our bundled pure-Python helper packages need no system site-packages.
    env['PYTHONPATH']=str(root/'tools')+os.pathsep+str(root/'python')
    return {'profile':str(path),'frontend':str(frontend_path(root,manifest)),'cwd':str(root/'app'),'environment':env,'setup':setup}


def stage_private_context(root,manifest,state,context_path):
    """Materialize explicitly bundled readonly metadata into mutable state.

    Runtime consumers receive current absolute paths only after relocation.
    No old scene/save/process authority from the original context is reused.
    """
    row=manifest['private_inputs']['wardrobe_context']
    if context_path!=member(root,row['path']):raise ValueError('Bundled context path differs from manifest')
    context=load(context_path);reports=context.get('catalog_inputs',[])
    if not isinstance(reports,list) or len(reports)>8:raise ValueError('Private context report count exceeds bound')
    folder=state/'setup'/row['sha256'];folder.mkdir(parents=True,exist_ok=True)
    def stage(name):
        if not isinstance(name,str) or Path(name).name!=name or '/' in name or '\\' in name:raise ValueError('Unsafe private setup member')
        source=member(root,'setup/'+name)
        entry=next((entry for entry in manifest['files'] if entry['path']=='setup/'+name),None)
        if entry is None:raise ValueError('Private setup dependency is not manifest-bound')
        destination=folder/name;copy_checked(source,destination,entry['sha256']);return str(destination)
    clean={'catalog_inputs':[stage(name) for name in reports],'owner':context.get('owner','lucia')}
    result={}
    if context.get('label_input'):
        clean['label_input']=stage(context['label_input']);clean['label_input_sha256']=context['label_input_sha256']
        result.update(wardrobe_label_input=clean['label_input'],wardrobe_label_input_sha256=clean['label_input_sha256'])
    target=folder/'wardrobe-context.json';write(target,clean);result['wardrobe_context']=str(target)
    return result


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[1])
    parser.add_argument('--verify-only',action='store_true');parser.add_argument('--prepare-only',action='store_true')
    parser.add_argument('--game-directory',help='Installed folder selected by the graphical launcher')
    parser.add_argument('--json',action='store_true',help='Emit one machine-readable object on stdout')
    args=parser.parse_args(argv)
    try:
        if args.verify_only:
            verify(args.root);result={'verified':True}
        else:
            root=data_root(args.root);config,settings_path=preferences(root)
            spec=prepare(root,config,game_directory=args.game_directory,emit_notice=not args.json,pickup_saves=True)
            if args.game_directory is not None:
                config['game_directory']=str(Path(args.game_directory).expanduser().resolve());write(settings_path,config)
            result=spec
            if not args.prepare_only:subprocess.Popen([spec['frontend']],cwd=spec['cwd'],env=spec['environment'])
        if args.json:
            if 'environment' in result:
                result=dict(result,environment={k:v for k,v in result['environment'].items() if k in ('PROJECTMANDY_BACKEND','PROJECTMANDY_RUNTIME','PROJECTMANDY_LAUNCH_PROFILE','PROJECTMANDY_LAUNCH_HELPER','PROJECTMANDY_PYTHON','PROJECTMANDY_PORTABLE_ROOT','PROJECTMANDY_PRIVATE_DIR','VICTORY_CACHE_DIR','VICTORY_DATA_DIR','VICTORY_GAME_DIR','PYTHONPATH','PYTHONPYCACHEPREFIX','PYTHONIOENCODING')})
            print(json.dumps(dict(schema='ProjectMandy.PortablePreparation',version=1,ok=True,**result)))
        elif args.verify_only:print('Portable payload verification passed')
        elif args.prepare_only:print('Prepared private profile: '+result['profile'])
        return 0
    except (OSError,ValueError,KeyError,TypeError) as exc:
        if args.json:
            code='game_directory_required' if 'Choose the installed game folder' in str(exc) else 'preparation_failed'
            print(json.dumps(dict(schema='ProjectMandy.PortablePreparation',version=1,ok=False,code=code,error=str(exc))))
        else:print('Portable preparation failed: '+str(exc),file=sys.stderr)
        return 1


if __name__=='__main__':raise SystemExit(main())
