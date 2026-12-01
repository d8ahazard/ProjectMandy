"""Configure and launch the independent Project Mandy addon."""
from __future__ import annotations
import argparse
import datetime
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
from pm_runtime import PRIVATE, REPO, active_titles, identity, inventory, private_path, read_json, sha256, write_json

DEFAULT_PROFILE = PRIVATE / 'profiles' / 'victory.json'
QUALIFIED = Path('D:/XValkyrie-cache/20261129-postintro-save-1/verified-postintro.json')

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
               'game_dir':'D:/GTA6','seed_runtime_verified':True,
               'policy':'Fresh checkpoint copy per run; original and golden saves unchanged',
               'appearance_status':'Experimental; wardrobe retention and global coverage not verified'}
    write_json(private_path(args.profile),profile)
    return {'profile':str(args.profile),'host':'victory','payloads':payloads}

def launch(args):
    active = active_titles()
    if active:
        raise ValueError('Another title is alive; close it first. No process was stopped.')
    profile = read_json(args.profile)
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
    native = {k:v for k,v in profile['native_environment'].items() if 'CAPTURE' not in k and k!='VICTORY_SEND_POOL_PROFILE'}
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
    write_json(run/'input-profile.json',input_receipt)
    env.update(native)
    write_json(run/'launch-plan.json',{'profile':str(Path(args.profile).resolve()),'profile_sha256':sha256(args.profile),
               'command':profile['command'],'native_environment':native,'payloads':payloads,'input':input_receipt,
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
    # Freeze private catalogue evidence per session; menu requests cannot supply paths.
    context_path = Path(profile.get('wardrobe_context', PRIVATE/'profiles/wardrobe-context.json'))
    if context_path.exists():
        write_json(run/'wardrobe-context.json',read_json(context_path))
    with (run/'wardrobe-broker.log').open('xb') as log:
        wardrobe = subprocess.Popen([sys.executable,str(REPO/'tools/wardrobe_broker.py'),
                                     '--state',str(run/'state.json')],cwd=run,
                                    stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
    write_json(run/'wardrobe-broker.json',{'pid':wardrobe.pid,'identity':identity(wardrobe.pid)})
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
        if (run/'wardrobe-context.json').is_file():
            owned_command=[sys.executable,'-B',str(REPO/'tools/wardrobe_owned_broker.py'),
                           '--state',str(run/'state.json'),'--config',str(run/'wardrobe-context.json')]
            with (run/'wardrobe-owned.log').open('xb') as log:
                owned=subprocess.Popen(owned_command,cwd=run,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
            write_json(run/'wardrobe-owned-broker.json',{'pid':owned.pid,'identity':identity(owned.pid)})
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
    config.add_argument('--from-verified',default=str(QUALIFIED))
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
    sub.add_parser('status')
    args = parser.parse_args()
    try:
        if args.command == 'configure':
            result = configure(args)
        elif args.command == 'launch':
            result = launch(args)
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
