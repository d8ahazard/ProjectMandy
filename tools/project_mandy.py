"""Configure and launch the independent Project Mandy addon."""
from __future__ import annotations
import argparse
import datetime
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid
from pm_runtime import PRIVATE, REPO, active_titles, identity, inventory, private_path, read_json, sha256, write_json

DEFAULT_PROFILE = PRIVATE / 'profiles' / 'victory.json'


def qualified_game_directory(plan):
    """Use the verified plan's installation, never a developer-machine path."""
    native=plan.get('native_environment',{})
    configured=native.get('VICTORY_GAME_DIR') or plan.get('game_dir')
    if configured:
        path=Path(configured)
        if not path.is_absolute():raise ValueError('Qualified game directory must be absolute')
        return path
    command=plan.get('command',[])
    if len(command)>=3 and command[1]in ('run','play'):
        executable=Path(command[2])
        if executable.is_absolute()and executable.suffix.lower()=='.exe':return executable.parent
    raise ValueError('Qualified launch plan does not identify its game installation')


def stage_replacement_profiles(directory,native):
    """Freeze optional overrides or built-in interoperability IDs for older ASIs."""
    selected=native.get('PROJECT_MANDY_REPLACEMENT_PROFILE','')
    source=Path(selected) if selected else None
    if source is not None and source.is_file():
        if not source.is_absolute() or source.stat().st_size>65536:raise ValueError('Invalid replacement override path or size')
        value=read_json(source)
        if value.get('version')!=1 or value.get('game_build')!=1794606036:raise ValueError('Replacement override build differs')
        basis='optional private override';source_sha=sha256(source)
    else:
        value={'version':1,'game_build':1794606036,'profiles':{'vicki':{'label':'Vicki','model':'0x63073d1ee4a0783a','model_name':'0x13ee48c8','outfit':'0xc9754acf'}}}
        basis='built-in experimental interoperability descriptor';source_sha=None
    destination=Path(directory)/'replacement_profiles.private.json'
    if source is None or not source.is_file() or source.resolve()!=destination.resolve():write_json(destination,value)
    native['PROJECT_MANDY_REPLACEMENT_PROFILE']=str(destination)
    return {'path':str(destination),'sha256':sha256(destination),'basis':basis,'source':str(source) if source and source.is_file() else None,'source_sha256':source_sha,'automatic_application':False,'appearance_verified':False}


def freeze_wardrobe_save(context, run):
    """Preserve a plain container's real companions; never invent missing data."""
    if not context or not context.get('save_input'):return context
    selected=Path(context['save_input'])
    if not selected.exists():return context  # Existing non-container callers keep their contract.
    source=selected/'0' if selected.is_dir() else selected
    with source.open('rb') as stream:magic=stream.read(4)
    if magic!=b'ASAV':return context
    sources={'0':source,'1':source.with_name('1'),'manifest':source.with_name('manifest')}
    def snapshot():
        result={}
        for name,path in sources.items():
            if path.is_symlink() or not path.is_file():raise ValueError('Save container requires original companion '+name)
            before=path.stat()
            limit=128<<20 if name=='0' else 1<<20
            if before.st_size>limit:raise ValueError('Save container member exceeds bound: '+name)
            raw=path.read_bytes();after=path.stat()
            identity=lambda stat:(stat.st_dev,stat.st_ino,stat.st_size,stat.st_mtime_ns)
            if identity(before)!=identity(after) or len(raw)!=after.st_size:raise ValueError('Save container changed during snapshot')
            result[name]=(raw,identity(after))
        return result
    first=snapshot()
    hashes={name:hashlib.sha256(row[0]).hexdigest() for name,row in first.items()}
    generation=hashlib.sha256(json.dumps(hashes,sort_keys=True).encode()).hexdigest()
    parent=private_path(Path(run)/'save-inputs');parent.mkdir(parents=True,exist_ok=True)
    folder=parent/generation
    if snapshot()!=first:raise ValueError('Save container changed before snapshot publication')
    if folder.exists():
        if folder.is_symlink() or not folder.is_dir():raise ValueError('Frozen save generation is not a directory')
        for name,(raw,_) in first.items():
            path=folder/name
            if path.is_symlink() or not path.is_file() or path.read_bytes()!=raw:raise ValueError('Existing frozen save generation differs')
    else:
        temporary=parent/('.pending-'+uuid.uuid4().hex);temporary.mkdir()
        try:
            for name,(raw,_) in first.items():(temporary/name).write_bytes(raw)
            if snapshot()!=first:raise ValueError('Save container changed before snapshot publication')
            try:temporary.rename(folder)
            except FileExistsError:
                if folder.is_symlink() or any((folder/name).is_symlink() or (folder/name).read_bytes()!=raw for name,(raw,_) in first.items()):
                    raise ValueError('Concurrent frozen save generation differs') from None
        finally:
            if temporary.exists():
                for path in temporary.iterdir():path.unlink()
                temporary.rmdir()
    receipt={'schema':1,'generation':generation,'source':str(source.resolve()),'directory':str(folder),
             'files':[{'name':name,'sha256':hashes[name],'bytes':len(row[0]),'source':str(sources[name].resolve())} for name,row in first.items()],
             'scope':'Immutable original container bytes; no save parsing, correction or mutation authority'}
    return dict(context,save_input=str(folder/'0'),save_snapshot=receipt)


def prepare_wardrobe_context(profile, run, *, reuse_staged=False,private_root=None):
    """Freeze an optional reviewed name overlay before the host is launched."""
    context_path = Path(profile.get('wardrobe_context', PRIVATE/'profiles/wardrobe-context.json'))
    context = read_json(context_path) if context_path.exists() else None
    context = freeze_wardrobe_save(context,run)
    selected = profile.get('wardrobe_label_input')
    if selected is None: return context, None
    if context is None: raise ValueError('Wardrobe label override requires an existing wardrobe context')
    path = private_path(selected)
    if Path(private_root or PRIVATE).resolve() not in path.parents:
        raise ValueError('Wardrobe label override must remain in the private cache')
    def bounded():
        with path.open('rb') as file: raw = file.read((16 << 20) + 1)
        if len(raw) > 16 << 20: raise ValueError('Wardrobe label override exceeds16MiB')
        return raw
    def pairs(values):
        row = {}
        for name, value in values:
            if name in row: raise ValueError('Duplicate wardrobe overlay member')
            row[name] = value
        return row
    raw = bounded(); digest = hashlib.sha256(raw).hexdigest()
    expected = profile.get('wardrobe_label_input_sha256')
    if expected is not None and (not isinstance(expected, str) or not re.fullmatch(r'[0-9a-fA-F]{64}', expected) or expected.lower() != digest):
        raise ValueError('Wardrobe label override fingerprint differs from profile')
    overlay = json.loads(raw.decode('utf-8-sig'), object_pairs_hook=pairs)
    from appearance_live_probe import TITLE_SHA256
    if (overlay.get('schema') != 1 or overlay.get('status') != 'runtime_item_display_names' or
            overlay.get('read_only') is not True or overlay.get('title_sha256') != TITLE_SHA256 or
            not isinstance(overlay.get('rows'), list) or len(overlay['rows']) > 32768):
        raise ValueError('Wardrobe label override lacks qualified bounded metadata')
    for row in overlay['rows']:
        name = row.get('item_name_text')
        if (row.get('runtime_text_verified') is not True or not isinstance(name, str) or
                not name or not name.isprintable() or len(name.encode('utf-8')) > 512 or
                not all(isinstance(row.get(field), str) and re.fullmatch(r'(?:0x)?[0-9a-fA-F]{1,8}', row[field])
                        for field in ('key', 'category'))):
            raise ValueError('Wardrobe label override contains invalid/unverified item names')
    if bounded() != raw: raise ValueError('Wardrobe label override changed during snapshot')
    folder = Path(run) / digest if reuse_staged else Path(run)
    if reuse_staged: folder.mkdir(parents=True, exist_ok=True)
    frozen = folder / 'wardrobe-labels.private.json'
    try:
        with frozen.open('xb') as file: file.write(raw)
    except FileExistsError:
        if not reuse_staged: raise
        if frozen.is_symlink() or not frozen.is_file():
            raise ValueError('Staged wardrobe labels are not a regular file') from None
        with frozen.open('rb') as file: existing = file.read((16 << 20) + 1)
        if existing != raw:
            raise ValueError('Existing staged wardrobe labels differ; source was not overwritten') from None
    updated = dict(context, label_input=str(frozen), label_input_sha256=digest)
    return updated, {'source_path': str(path), 'source_sha256': digest, 'frozen_path': str(frozen),
                     'frozen_sha256': digest, 'bytes': len(raw), 'named_items': len(overlay['rows'])}

def profile_native_environment(native):
    # Frame-capture paths are rebound per session. Memory gathering and the
    # explicit read-only save export are runtime modes with their own policy.
    runtime_capture = {'VICTORY_LAND_CAPTURE', 'VICTORY_LAND_CAPTURE_MB',
                       'VICTORY_SAVE_CAPTURE'}
    return {k:v for k,v in native.items()
            if ('CAPTURE' not in k or k in runtime_capture)
            and k != 'VICTORY_SEND_POOL_PROFILE'}


def configure(args):
    verified = read_json(args.from_verified)
    if not verified.get('reload_without_intro_fast_forward_verified'):
        raise ValueError('Source checkpoint has not passed a normal-speed reload')
    plan_path = Path(verified['source_plan'])
    if sha256(plan_path) != verified['source_plan_sha256']:
        raise ValueError('Qualified source plan changed')
    plan = read_json(plan_path)
    app = Path(plan['command'][0])
    app_hash = plan.get('binary_sha256', plan.get('app_sha256'))
    if sha256(app) != app_hash:
        raise ValueError('Qualified app changed')
    core = Path(plan['native_environment']['VICTORY_LOAD_DLLS'])
    native = Path(plan['native_environment']['SHVI_HOME']) / 'natives/1794606036.json'
    host = Path(args.host_dll)
    trainer = Path(args.trainer)
    files = {'host_dll': host, 'trainer': trainer, 'core': core, 'native_bindings': native}
    payloads = {key:{'path':str(path.resolve()),'sha256':sha256(path)} for key,path in files.items()}
    if payloads['core']['sha256'] != verified['core_sha256']:
        raise ValueError('Qualified external ScriptHook core changed')
    profile = {'version':1,'host':'victory','command':plan['command'],'app_sha256':app_hash,
               'native_environment':plan['native_environment'],'payloads':payloads,
               'seed_data':verified['seed_data'],'seed_receipt':verified['seed_receipt'],
               'seed_receipt_sha256':verified['seed_receipt_sha256'],
               'source_commit':plan['source_commit'],'source_plan_sha256':verified['source_plan_sha256'],
               'game_dir':str(qualified_game_directory(plan)),'seed_runtime_verified':True,
               'policy':'Fresh checkpoint copy per run; original and golden saves unchanged',
               'appearance_status':'Experimental; wardrobe retention and global coverage not verified'}
    write_json(private_path(args.profile),profile)
    return {'profile':str(args.profile),'host':'victory','payloads':payloads}

def prepare_catalogs(profile_path):
    from catalog_preparation import prepare
    return prepare(read_json(profile_path),directory=PRIVATE/'catalog-index')


def launch(args):
    active = active_titles()
    if active:
        raise ValueError('Another title is alive; close it first. No process was stopped.')
    profile = read_json(args.profile)
    args.experimental=args.experimental or profile.get('native_environment',{}).get('PROJECT_MANDY_EXPERIMENTAL')=='1'
    if profile['host'] != 'victory':
        raise ValueError('XValkyrie adapter source is supplied, but its runtime is not yet qualified')
    if args.appearance == 'experimental-model-alias' and not args.experimental:
        raise ValueError('Model alias is a diagnostic and requires --experimental; wardrobe is not verified')
    if args.auto_full_outfit and not args.experimental:
        raise ValueError('Automatic full Mandy outfit requires --experimental')
    if sha256(profile['command'][0]) != profile['app_sha256']:
        raise ValueError('Configured host app changed; requalify before launching')
    for row in profile['payloads'].values():
        if sha256(row['path']) != row['sha256']:
            raise ValueError('Addon/dependency changed; run configure again')
    receipt_path = Path(profile['seed_receipt'])
    if sha256(receipt_path) != profile['seed_receipt_sha256']:
        raise ValueError('Seed receipt changed')
    receipt = read_json(receipt_path)
    seed = Path(profile['seed_data'])
    for row in receipt['files']:
        if sha256(seed/row['path']) != row['sha256']:
            raise ValueError('Seed checkpoint changed')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
    run = private_path(PRIVATE/'runs'/stamp)
    run.mkdir(parents=True,exist_ok=False)
    write_json(run/'profile.json',profile)
    shutil.copytree(seed,run/'data')
    shvi = run/'shvi'
    (shvi/'plugins').mkdir(parents=True)
    (shvi/'natives').mkdir()
    from benchmark_reference import prepare as prepare_benchmark_reference
    benchmark_receipt = prepare_benchmark_reference(profile, shvi)
    write_json(run/'benchmark-reference-receipt.json', benchmark_receipt)
    payloads = profile['payloads']
    shutil.copy2(payloads['trainer']['path'],shvi/'plugins/project_mandy.asi')
    shutil.copy2(payloads['native_bindings']['path'],shvi/'natives/1794606036.json')
    catalogue_path=Path(profile.get('feature_catalogue',PRIVATE/'feature-catalogue-full-1.private.json'))
    if catalogue_path.is_file():
        if catalogue_path.stat().st_size>1<<20:raise ValueError('Feature catalogue exceeds metadata size limit')
        shutil.copy2(catalogue_path,shvi/'feature_catalogue.json')
    # Freeze addon binaries into each session; later rebuilds cannot change a live module.
    addon = run/'addon'
    addon.mkdir()
    shutil.copy2(payloads['host_dll']['path'],addon/'ProjectMandyHost.dll')
    (run/'home').mkdir()
    (run/'keys.txt').write_bytes(b'')
    (run/'victory.toml').write_bytes(b'[paths]\n')
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith(('VICTORY_','SHVI_','PROJECT_MANDY_'))}
    native = profile_native_environment(profile['native_environment'])
    native.pop('VICTORY_SKIP_TO_IIS',None)
    # A timing writer creates its file once and refuses an existing pathname.
    # Keep restarted profiles independent instead of silently losing telemetry.
    if 'VICTORY_PRESENT_INTERVALS' in native:
        native['VICTORY_PRESENT_INTERVALS'] = str(run/'main-present.jsonl')
    native.update(VICTORY_DATA_DIR=str(run/'data'),VICTORY_HOME=str(run/'home'),
                  VICTORY_CONFIG=str(run/'victory.toml'),VICTORY_LOG_FILE=str(run/'startup.log'),
                  VICTORY_KEYS_FILE=str(run/'keys.txt'),SHVI_HOME=str(shvi),
                  VICTORY_LOAD_DLLS=payloads['core']['path']+';'+str(addon/'ProjectMandyHost.dll'),
                  SHVI_MODEL_LOOKUP_TRACE='0',SHVI_MODEL_IDENTITY_PROBE='0',
                  PROJECT_MANDY_APPEARANCE=args.appearance,
                  PROJECT_MANDY_EXPERIMENTAL='1' if args.experimental else '0',
                  PROJECT_MANDY_AUTO_FULL_OUTFIT='1' if args.auto_full_outfit else '0',
                  PROJECT_MANDY_ITEM_VM_THUNK='1' if args.experimental else '0',
                  PROJECT_MANDY_ITEM_VM_ZERO_TAIL='1' if args.experimental else '0',
                  SHVI_EXPERIMENTAL_VEHICLE='1' if args.experimental else '0',
                  PROJECT_MANDY_HOST_LOG=str(run/'mandy-host.log'))
    if args.diagnostics:
        (run/'presented').mkdir()
        native.update(VICTORY_CAPTURE=str(run/'presented'),VICTORY_CAPTURE_ON_REQUEST='1',
                      VICTORY_ASYNC_LOG='1',VICTORY_ASYNC_LOG_MS='5000')
    from input_profile import controller_present, select_input_environment
    native, input_receipt = select_input_environment(native, profile.get('prompt_policy',profile.get('input_policy','auto')), controller_present(),
                                                    profile.get('independent_prompt_selection') is True)
    from ui_preferences import prepare as prepare_ui_preferences
    native, ui_receipt = prepare_ui_preferences(native, shvi, profile.get('ui_preferences_dir'))
    write_json(run/'input-profile.json',input_receipt)
    write_json(run/'ui-preferences.json',ui_receipt)
    replacement_profile_receipt=stage_replacement_profiles(shvi,native)
    write_json(run/'replacement-profile-receipt.json',replacement_profile_receipt)
    env.update(native)
    from catalog_preparation import prepare as prepare_catalogs_shared,start as start_catalog_service
    from installation_catalog import default_registry
    profile.setdefault('catalog_registry',str(default_registry()))
    catalog_prepared=prepare_catalogs_shared(profile,directory=PRIVATE/'catalog-index')
    wardrobe_context=read_json(catalog_prepared['context_file']);wardrobe_labels=catalog_prepared.get('labels')
    write_json(run/'wardrobe-context.json',wardrobe_context)
    if catalog_prepared.get('index'):write_json(run/'catalog-index-receipt.json',catalog_prepared['index'])
    if wardrobe_labels is not None: write_json(run/'wardrobe-labels-receipt.json', wardrobe_labels)
    write_json(run/'launch-plan.json',{'profile':str(Path(args.profile).resolve()),'profile_sha256':sha256(args.profile),
               'command':profile['command'],'native_environment':native,'payloads':payloads,'input':input_receipt,
               'wardrobe_labels':wardrobe_labels,
               'addon_options':{'appearance':args.appearance,'experimental':args.experimental,
                                'auto_full_outfit':args.auto_full_outfit,
                                'automatic_qualification':not args.no_auto_qualification},
               'addon_sources':{str(p.relative_to(REPO)):sha256(p) for folder in (REPO/'src',REPO/'tools') for p in folder.rglob('*') if p.is_file() and p.suffix in ('.cpp','.hpp','.h','.py')},
               'seed_files':inventory(run/'data')})
    with (run/'console.log').open('xb') as log:
        child = subprocess.Popen(profile['command'],cwd=run,env=env,stdout=log,stderr=subprocess.STDOUT,
                                 creationflags=subprocess.CREATE_NO_WINDOW)
    ident = None
    for _ in range(20):
        ident = identity(child.pid)
        if ident:
            break
        if child.poll() is not None:
            raise ValueError('Host exited before startup; inspect console.log')
        time.sleep(.05)
    if not ident:
        raise ValueError('Could not identify the launched host')
    state = {'pid':child.pid,'identity':ident,'binary':profile['command'][0],
             'binary_sha256':profile['app_sha256'],'run':str(run),'data_dir':str(run/'data'),
             'keys_file':str(run/'keys.txt'),'native_environment':native,'source_commit':profile['source_commit'],
             'appearance':args.appearance,'experimental':args.experimental,
             'automatic_qualification':not args.no_auto_qualification,
             'profile_path':str(run/'profile.json'),'wardrobe_verified':False,'global_replacement_verified':False}
    write_json(run/'state.json',state)
    write_json(PRIVATE/'latest.json',state)
    # Read-only qualification waits for the linked native program. It enables
    # the typed appearance action without requiring an external SDK checkout.
    if not args.no_auto_qualification:
        qualification_command = [sys.executable,str(REPO/'tools/qualify_trainer.py'),
                                 '--state',str(run/'state.json'),
                                 '--exe',str(Path(native['VICTORY_GAME_DIR'])/'game_scarlett_master.exe')]
        if args.experimental:
            qualification_command.append('--wardrobe-candidate')
        with (run/'qualification.log').open('xb') as log:
            qualifier = subprocess.Popen(qualification_command,
                                        cwd=run,stdout=log,stderr=subprocess.STDOUT,
                                        creationflags=subprocess.CREATE_NO_WINDOW)
        write_json(run/'qualifier.json',{'pid':qualifier.pid,'identity':identity(qualifier.pid)})
        feature_command=[sys.executable,'-B',str(REPO/'tools/start_feature_qualifier.py'),'--state',str(run/'state.json'),'--exe',str(Path(native['VICTORY_GAME_DIR'])/'game_scarlett_master.exe')]
        if args.experimental:feature_command.append('--experimental')
        with (run/'feature-qualification.log').open('xb') as log:
            features=subprocess.Popen(feature_command,cwd=run,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
        write_json(run/'feature-qualifier.json',{'pid':features.pid,'identity':identity(features.pid)})
    service=start_catalog_service({'mode':'play','pid':child.pid,'identity':ident,'addon':{'enabled':True,'session':str(run),'home':str(shvi)},
        'argv':profile['command'],'explicit_env':native},catalog_prepared)
    write_json(run/'catalog-service.json',service)
    with (run/'broker.log').open('xb') as log:
        broker = subprocess.Popen([sys.executable,str(REPO/'tools/research_broker.py'),'--state',str(run/'state.json')],
                                  cwd=run,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
    write_json(run/'broker.json',{'pid':broker.pid,'identity':identity(broker.pid)})
    return {'pid':child.pid,'run':str(run),'message':'Project Mandy started. Enter selects local Player A; F4 opens Project Mandy.',
            'save_policy':profile['policy'],'appearance':args.appearance}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command',required=True)
    config = sub.add_parser('configure')
    config.add_argument('--from-verified',required=True,help='Explicit private checkpoint receipt; never supplied by this project')
    config.add_argument('--host-dll',default=str(PRIVATE/'host/ProjectMandyHost.dll'))
    config.add_argument('--trainer',default=str(PRIVATE/'trainer/project_mandy.asi'))
    config.add_argument('--profile',default=str(DEFAULT_PROFILE))
    play = sub.add_parser('launch')
    play.add_argument('--profile',default=str(DEFAULT_PROFILE))
    play.add_argument('--appearance',choices=('off','observe','experimental-model-alias'),default='observe')
    play.add_argument('--experimental',action='store_true')
    play.add_argument('--auto-full-outfit',action='store_true',
                      help='Opt in to automatic full Mandy outfit reapplication; changes clothing')
    play.add_argument('--diagnostics',action='store_true')
    play.add_argument('--no-auto-qualification',action='store_true',
                      help='Diagnostic control: qualify manually after startup')
    catalogs=sub.add_parser('prepare-catalogs',help='Index supplied private catalogs without launching or invoking natives')
    catalogs.add_argument('--profile',default=str(DEFAULT_PROFILE))
    sub.add_parser('status')
    args = parser.parse_args()
    try:
        if args.command == 'configure':
            result = configure(args)
        elif args.command == 'launch':
            result = launch(args)
        elif args.command == 'prepare-catalogs':
            result = prepare_catalogs(args.profile)
        else:
            state = read_json(PRIVATE/'latest.json')
            result = {'state':state,'alive':identity(state['pid'])==state['identity']}
        print(json.dumps({'ok':True,'result':result},indent=2))
        return 0
    except Exception as exc:
        print(json.dumps({'ok':False,'error':str(exc)}))
        return 1

if __name__ == '__main__':
    raise SystemExit(main())
