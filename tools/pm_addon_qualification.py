"""Start the existing read-only, process-bound trainer checks after native play.

No feature is enabled by this launcher module. The existing checkers publish
their own receipts only after validating the current process and native code.
"""
import os,subprocess,sys
from pathlib import Path
from pm_runtime import identity,private_path,write_json


def start(receipt):
    addon=receipt.get('addon',{})
    if receipt.get('mode')!='play' or not addon.get('enabled'):return None
    if not receipt.get('identity'):raise ValueError('Addon qualification needs a live native identity receipt')
    if identity(receipt['pid'])!=receipt['identity']:raise ValueError('Addon qualification process identity changed')
    session=private_path(addon['session']);home=Path(addon['home']).resolve()
    if home!=(session/'shvi').resolve():raise ValueError('Qualification home must be inside its staged session')
    token=f"{receipt['pid']}-{receipt['identity']['created']}"
    state_path=session/f'qualification-state-{token}.private.json'
    native=dict(receipt['explicit_env'])
    # Metadata alias for existing external-core fingerprint checks. Never sent
    # back to the renderer as legacy configuration.
    native['VICTORY_LOAD_DLLS']=native['PROJECTMANDY_HOST_DLLS']
    pending=receipt.get('catalog_readiness')=='pending' or addon.get('catalog_readiness')=='pending'
    state={**receipt,'native_environment':native,'qualification_wait_for_offline':True,'qualification_capabilities_only':pending,
           'qualification_scope':'read-only current process; no native invocation or target writes'}
    write_json(state_path,state)
    tools=Path(__file__).resolve().parent;exe=receipt['argv'][2]
    normal=[sys.executable,'-B',str(tools/'qualify_trainer.py'),'--state',str(state_path),'--exe',exe,'--wait-seconds','600','--poll-seconds','2','--startup-wait-seconds','14400']
    features=[sys.executable,'-B',str(tools/'start_feature_qualifier.py'),'--state',str(state_path),'--exe',exe,'--timeout','600','--startup-wait-seconds','14400']
    if native.get('PROJECT_MANDY_EXPERIMENTAL')=='1':
        normal.append('--wardrobe-candidate');features.append('--experimental')
    for script in ('qualify_trainer.py','start_feature_qualifier.py','qualify_features.py'):
        if not (tools/script).is_file():raise ValueError('Required addon validation helper missing: '+script)
    env=dict(os.environ,PROJECTMANDY_PRIVATE_DIR=str(session),PYTHONIOENCODING='utf-8')
    children=[];jobs=[]
    try:
        for name,command in (('appearance',normal),('features',features)):
            log=session/f'qualification-{name}-{token}.log'
            with log.open('wb') as stream:
                child=subprocess.Popen(command,env=env,stdin=subprocess.DEVNULL,stdout=stream,stderr=subprocess.STDOUT,
                                       creationflags=0x08000000 if os.name=='nt' else 0)
            children.append(child)
            jobs.append({'kind':name,'pid':child.pid,'identity':identity(child.pid),'log':str(log),'command':command})
    except BaseException:
        for child in children:
            if child.poll() is None:
                child.terminate()
                try:child.wait(timeout=5)
                except subprocess.TimeoutExpired:child.kill();child.wait()
        raise
    return {'state':'checking','state_file':str(state_path),'home':str(home),'jobs':jobs,
            'lifecycle_version':2,'startup_wait_seconds':14400,'qualification_wait_seconds':600,
            'scope':'Cheap pinned-process link, offline tick and receipt wait, then bounded existing validators; no copied qualification receipts'}
