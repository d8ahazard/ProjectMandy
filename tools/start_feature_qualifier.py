"""Wait cheaply for normal qualification, then qualify optional features read-only."""
import argparse,json,subprocess,sys,time
from pathlib import Path
from qualify_trainer import verify_owned_identity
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
    if not path.exists():return []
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
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--state',type=Path,required=True);p.add_argument('--exe',type=Path,required=True);p.add_argument('--experimental',action='store_true');p.add_argument('--timeout',type=float,default=600);args=p.parse_args()
    if not 1<=args.timeout<=3600:raise ValueError('Timeout1..3600seconds')
    state=json.loads(args.state.read_text(encoding='utf-8-sig'));home=args.state.parent/'shvi';deadline=time.monotonic()+args.timeout
    while True:
        verify_owned_identity(state)
        try:
            path=home/'appearance_qualification.json'
            if path.stat().st_size>65536:raise live.Refusal('Qualification receipt exceeds bound')
            receipt=json.loads(path.read_text(encoding='utf-8-sig'))
            if receipt.get('qualified') and receipt.get('pid')==state['pid'] and int(receipt.get('creation_filetime',0))==int(state['identity']['created']):break
        except (FileNotFoundError,PermissionError,json.JSONDecodeError):pass
        if time.monotonic()>=deadline:raise live.Refusal('Normal process qualification did not become ready; features remain disabled')
        time.sleep(.5)
    capture=home/'registered-weapons.private.json';strict,binding_args=catalog_binding_mode(state,home)
    command=[sys.executable,'-B',str(Path(__file__).with_name('qualify_features.py')),'--state',str(args.state),'--exe',str(args.exe),'--out',str(home/'feature_qualification.json')]
    command.extend(binding_args if strict else ['--weapon-capture',str(capture)])
    command.extend(candidate_flags(args.experimental,state))
    if state.get('qualification_capabilities_only') is not True:command.extend(animal_loadout_flags(home))
    result=subprocess.run(command,check=False)
    if result.returncode:return result.returncode
    if strict:
        verify_owned_identity(state)
        print('Current-process native capabilities qualified; no item IDs discovered or catalogs rebuilt' if state.get('qualification_capabilities_only') else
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
