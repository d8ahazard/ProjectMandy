"""Wait cheaply for normal qualification, then qualify optional features read-only."""
import argparse,json,subprocess,sys,time
from pathlib import Path
from qualify_trainer import verify_owned_identity,wait_for_normal_receipt
import appearance_live_probe as live

def candidate_flags(experimental,state):
    if not experimental:return []
    flags=['--item-candidate','--vehicle-candidate']
    if not state.get('qualification_capabilities_only') and state.get('native_environment',{}).get('PROJECT_MANDY_WEAPON_SWAP_LAB')=='1':flags.append('--weapon-swap-candidate')
    return flags


def catalog_binding_mode(state, home):
    """The strict launch may bind prepared IDs, never replace their metadata."""
    if state.get('qualification_capabilities_only') is True:return True,['--capabilities-only']
    prepared=state.get('catalog_preparation') or {}
    mode=prepared.get('mode','legacy')
    if mode=='legacy':return False,[]
    if mode=='qualification':
        if prepared.get('qualification_session')is not True or prepared.get('disposable_data')is not True or prepared.get('trainer_ready')is not False:
            raise live.Refusal('Qualification binding requires an explicit disposable session')
        path=Path(home)/'weapon-audit-input.json'
        if not path.is_file():raise live.Refusal('Prepared all-discovered weapon identity input is missing')
        return True,['--prepared-audit',str(path)]
    installation=prepared.get('installation') or {}
    if mode=='prepared':
        if installation.get('state')!='prepared' or installation.get('coverage_complete')is not False or prepared.get('trainer_ready')is not False:
            raise live.Refusal('Prepared metadata cannot claim whole-installation readiness')
    elif mode!='installation':raise live.Refusal('Unknown catalog preparation mode')
    elif installation.get('state')!='ready' or installation.get('coverage_complete') is not True:
        raise live.Refusal('Installation catalogs did not finish before gameplay')
    path=Path(home)/'feature_catalogue.json'
    if not path.is_file():raise live.Refusal('Prepared weapon/vehicle catalog is missing from this session')
    return True,['--prepared-catalog',str(path)]

def animal_loadout_flags(home):
    """Optional private source paths only; neither catalog rows nor authority."""
    path=Path(home)/'animal_loadout_inputs.json'
    if not path.exists():
        marker=Path(home)/'animal-loadout-source.private.json'
        if not marker.exists():return []
        if marker.is_symlink() or marker.stat().st_size>8192:raise live.Refusal('Animal source marker exceeds bound or is linked')
        value=json.loads(marker.read_text(encoding='utf-8-sig'))
        if value.get('version')!=1:raise live.Refusal('Animal source marker version differs')
        if value.get('state')=='unavailable':return []
        if value.get('state')!='ready' or value.get('title_sha256')!=live.TITLE_SHA256:raise live.Refusal('Animal source title/state differs')
        source=Path(value.get('xml',''))
        if not source.is_absolute() or source.is_symlink() or not source.is_file() or not 0<source.stat().st_size<=32<<20:raise live.Refusal('Installed animal loadout source is absent or exceeds bound')
        import hashlib
        if hashlib.sha256(source.read_bytes()).hexdigest()!=value.get('sha256'):raise live.Refusal('Installed animal loadout source changed after preparation')
        return ['--animal-loadout-xml',str(source),'--animal-model-index',str(Path(home)/'user_models.json')]
    if path.stat().st_size>8192:raise live.Refusal('Animal loadout input configuration exceeds8KiB')
    value=json.loads(path.read_text(encoding='utf-8-sig'))
    if not isinstance(value,dict) or set(value)!={'models','psin','xml'}:raise live.Refusal('Animal loadout input configuration requires exactly models,psin,xml paths')
    flags=[]
    for key in ('models','psin','xml'):
        text=value[key]
        if not isinstance(text,str) or not text or len(text)>4096:raise live.Refusal('Animal loadout input path is invalid: '+key)
        source=Path(text)
        if not source.is_absolute() or not source.is_file():raise live.Refusal('Animal loadout input path must be an existing absolute file: '+key)
        flags.extend(['--animal-loadout-'+key,str(source.resolve())])
    return flags


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--state',type=Path,required=True);p.add_argument('--exe',type=Path,required=True);p.add_argument('--experimental',action='store_true');p.add_argument('--timeout',type=float,default=600);p.add_argument('--startup-wait-seconds',type=float,default=None,help='Separate cheap readiness wait, plus normal checker budget; features get a fresh post-ready deadline');args=p.parse_args()
    if not 1<=args.timeout<=3600:raise ValueError('Timeout1..3600seconds')
    if args.startup_wait_seconds is not None and not 1<=args.startup_wait_seconds<=14400:raise ValueError('Separate startup wait1..14400seconds')
    state=json.loads(args.state.read_text(encoding='utf-8-sig'));home=args.state.parent/'shvi';deadline=time.monotonic()+args.timeout
    # The normal checker may use its entire startup wait, then its own600s
    # qualification budget. Join that one worker without reading game memory.
    if args.startup_wait_seconds is not None:deadline+=args.startup_wait_seconds
    wait_for_normal_receipt(state,home,deadline,identity_check=verify_owned_identity)
    capture=home/'registered-weapons.private.json';strict,binding_args=catalog_binding_mode(state,home)
    command=[sys.executable,'-B',str(Path(__file__).with_name('qualify_features.py')),'--state',str(args.state),'--exe',str(args.exe),'--out',str(home/'feature_qualification.json')]
    command.extend(binding_args if strict else ['--weapon-capture',str(capture)])
    command.extend(candidate_flags(args.experimental,state))
    # The first feature job starts before catalog staging. Join that existing
    # stage, never scan archives or start a second preparation job here.
    if state.get('qualification_capabilities_only') is True:
        while not (home/'animal-loadout-source.private.json').exists():
            wait_for_normal_receipt(state,home,deadline,identity_check=verify_owned_identity)
            verify_owned_identity(state)
            if time.monotonic()>=deadline:break
            time.sleep(.25)
        if args.startup_wait_seconds is not None and not (home/'animal-loadout-source.private.json').exists():
            raise live.Refusal('Installed animal source readiness timed out; feature validator was not started')
    if args.startup_wait_seconds is not None:
        wait_for_normal_receipt(state,home,deadline,identity_check=verify_owned_identity)
        deadline=time.monotonic()+args.timeout
    command.extend(animal_loadout_flags(home))
    if args.startup_wait_seconds is None:
        result=subprocess.run(command,check=False)
    else:
        verify_owned_identity(state)
        remaining=deadline-time.monotonic()
        if remaining<=0:raise live.Refusal('Feature qualification deadline elapsed before validator started')
        try:result=subprocess.run(command,check=False,timeout=remaining)
        except subprocess.TimeoutExpired as error:raise live.Refusal('Feature validator exceeded its post-ready qualification deadline')from error
    if result.returncode:return result.returncode
    if strict:
        verify_owned_identity(state)
        print('Current-process native capabilities and available installed animal loadout links qualified; no browse catalogs rebuilt' if state.get('qualification_capabilities_only') else
              'Prepared item IDs qualified for this process; no catalog, labels or discovery index rebuilt',flush=True)
        return 0
    catalogue=home/'feature_catalogue.json'
    from feature_catalogue import atomic_write,refresh_weapon_capture
    verify_owned_identity(state)
    current=json.loads(catalogue.read_text(encoding='utf-8-sig'))if catalogue.exists()else {'version':1,'build':1794606036,'entries':[]}
    fresh=json.loads(capture.read_text())
    if fresh.get('pid')!=state['pid'] or str(fresh.get('creation_filetime'))!=str(state['identity']['created']):raise live.Refusal('Weapon capture does not belong to this exact process')
    current=refresh_weapon_capture(current,fresh)
    current['weapon_capture_pid']=state['pid'];current['weapon_capture_creation']=str(state['identity']['created'])
    verify_owned_identity(state);atomic_write(catalogue,json.dumps(current,separators=(',',':'))+'\n')
    census=[sys.executable,'-B',str(Path(__file__).with_name('feature_vehicle_registry.py')),'--state',str(args.state),'--qualification',str(home/'feature_qualification.json'),'--out',str(args.state.parent/'feature-vehicles.private.json')]
    if catalogue.exists():census.extend(['--catalogue-input',str(catalogue),'--catalogue-out',str(catalogue)])
    for delay in (0,5,10,20):
        if delay:time.sleep(delay)
        verify_owned_identity(state)
        result=subprocess.run(census,check=False)
        if result.returncode==0:break
    if result.returncode:print('Registered vehicle census refused changing/unavailable metadata; no partial census was labelled complete',flush=True)
    return 0

if __name__=='__main__':raise SystemExit(main())
