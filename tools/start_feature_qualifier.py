"""Wait cheaply for normal qualification, then qualify optional features read-only."""
import argparse,json,subprocess,sys,time
from pathlib import Path
from qualify_trainer import verify_owned_identity
import appearance_live_probe as live

def candidate_flags(experimental,state):
    if not experimental:return []
    flags=['--item-candidate','--vehicle-candidate']
    if state.get('native_environment',{}).get('PROJECT_MANDY_WEAPON_SWAP_LAB')=='1':flags.append('--weapon-swap-candidate')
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
    capture=args.state.parent/'feature-weapons.private.json';command=[sys.executable,'-B',str(Path(__file__).with_name('qualify_features.py')),'--state',str(args.state),'--exe',str(args.exe),'--out',str(home/'feature_qualification.json'),'--weapon-capture',str(capture)]
    command.extend(candidate_flags(args.experimental,state))
    result=subprocess.run(command,check=False)
    if result.returncode:return result.returncode
    catalogue=home/'feature_catalogue.json'
    if catalogue.exists():
        from feature_catalogue import atomic_write
        current=json.loads(catalogue.read_text(encoding='utf-8-sig'));fresh=json.loads(capture.read_text());rows=current.get('entries',[]);old={int(row['key'],16):row for row in rows if row.get('kind')=='weapon'};new=[row for row in rows if row.get('kind')!='weapon']
        for row in fresh['rows']:
            key=int(row['key'],16);old.setdefault(key,dict(kind='weapon',key=f'0x{key:08X}',label=f'Weapon 0x{key:08X}',category='registered_weapon',source='fresh private registered weapon table'))
        new.extend(old.values())
        current['entries']=new;current['weapon_capture_pid']=state['pid'];current['weapon_capture_creation']=str(state['identity']['created']);atomic_write(catalogue,json.dumps(current,separators=(',',':'))+'\n')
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
