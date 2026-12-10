"""Prepare private metadata once, then supervise one owned play's read-only services.

No recovered catalogs ship here. Installation mode resolves names and mappings
before gameplay. Historical runtime discovery exists only in explicit legacy mode.
"""
from __future__ import annotations
import argparse,datetime,hashlib,json,os,subprocess,sys,threading,time,uuid
from pathlib import Path
from contextlib import contextmanager
from pm_runtime import PRIVATE,REPO,identity,private_path,read_json,sha256,write_json
from wardrobe_owned_broker import context_lock,qualification_matches,publish_indexed_context

SCHEMA='ProjectMandy.CatalogStatus'


def catalog_progress_event(line):
    """Convert bounded reader messages into the launcher's existing stage protocol."""
    if line.startswith('LARP_PROGRESS '):
        message=line[len('LARP_PROGRESS '):].strip()
        return dict(stage='catalogs',state='running',message=message[:600]) if message else None
    if line.startswith('LARP_CATALOG_PROGRESS '):
        try:value=json.loads(line[len('LARP_CATALOG_PROGRESS '):])
        except (ValueError,TypeError):return None
        if not isinstance(value,dict) or not isinstance(value.get('message'),str):return None
        result=dict(stage='catalogs',state='running',message=value['message'][:600])
        done,total=value.get('completed'),value.get('total')
        if type(done)is int and type(total)is int and 0<=done<=total and total>0:
            result.update(completed=done,total=total)
        return result
    return None


@contextmanager
def reader_progress(directory,emit,*,interval=.25,heartbeat=5.):
    """Mirror this job's reader log, with bounded reads and owned-thread cleanup.

    Preparation-only supervision. It never scans archives, changes cache identity,
    reads another process, submits actions or claims a completed catalog.
    """
    if emit is None:
        yield
        return
    stop=threading.Event();log=Path(directory)/'reader-console.private.log'
    def supervise():
        offset=0;pending='';last_event=None;last_emit=0.;started=time.monotonic()
        while not stop.is_set():
            try:
                with log.open('rb')as stream:
                    stream.seek(offset);raw=stream.read(65536);offset+=len(raw)
                pending+=raw.decode('utf-8',errors='replace')
                lines=pending.split('\n');pending=lines.pop()[-8192:]
                for line in lines:
                    event=catalog_progress_event(line.rstrip('\r'))
                    if event:last_event=event
            except (FileNotFoundError,PermissionError):pass
            current=time.monotonic()
            if last_event and (last_event!=getattr(supervise,'sent',None) or current-last_emit>=heartbeat):
                event=dict(last_event)
                if current-last_emit>=heartbeat:
                    event['message']+=f' | {int(current-started)}s elapsed'
                emit('LARP_STAGE '+json.dumps(event,separators=(',',':')),flush=True)
                supervise.sent=last_event;last_emit=current
            stop.wait(interval)
    worker=threading.Thread(target=supervise,name='catalog-progress',daemon=True);worker.start()
    try:yield
    finally:
        stop.set();worker.join(timeout=2.)

def now():return datetime.datetime.now(datetime.timezone.utc).isoformat()

def _index(context,root):
    sys.path.insert(0,str(REPO/'python'))
    from projectmandy_wardrobe.index import prepare
    return prepare(context,root)

def prepare(profile,*,directory=None,emit=None,indexer=_index,runtime_prepare=None):
    """No process access. Both Prewarm and Launch use this content-keyed cache."""
    root=private_path(directory or profile.get('catalog_directory',PRIVATE/'catalog-index'))
    root.mkdir(parents=True,exist_ok=True);staging=root/'preparation';staging.mkdir(exist_ok=True)
    mode=profile.get('catalog_mode','installation')
    if mode not in ('installation','qualification','prepared','legacy'):raise ValueError('Unsupported catalog preparation mode')
    if profile.get('qualification_catalog_manifest') is not None or profile.get('prepared_catalog_manifest') is not None:
        from cached_qualification_catalog import prepare as prepare_cached
        return prepare_cached(profile,root,emit=emit)
    if mode in ('installation','qualification','prepared'):
        return prepare_installed(profile,root,staging,emit=emit,indexer=indexer,runtime_prepare=runtime_prepare)
    from project_mandy import prepare_wardrobe_context
    context,labels=prepare_wardrobe_context(profile,staging,reuse_staged=True,private_root=root.parent)
    context=dict(context or {});context.setdefault('catalog_inputs',[])
    if not isinstance(context['catalog_inputs'],list) or len(context['catalog_inputs'])>8:raise ValueError('Wardrobe context exceeds eight bounded source reports')
    game=profile.get('game') or profile.get('native_environment',{}).get('VICTORY_GAME_DIR') or profile.get('game_dir','')
    exe=Path(game)/'game_scarlett_master.exe'
    if not exe.is_file():raise ValueError('Catalog preparation needs the configured game executable')
    context['game_identity']={'title_sha256':sha256(exe),'bytes':exe.stat().st_size}
    context['catalog_index_root']=str(root)
    # Do not borrow another process's current-scene authority.
    for key in ('expected_pid','expected_creation'):context.pop(key,None)
    if context.get('scene_input'):context['historical_scene_input']=context.pop('scene_input')
    context.pop('scene_origin',None)
    if emit:emit('LARP_STAGE '+json.dumps(dict(stage='catalogs',state='running',message='Indexing prepared clothing choices')),flush=True)
    context,index=indexer(context,root)
    digest=hashlib.sha256(json.dumps(context,sort_keys=True).encode()).hexdigest()
    folder=staging/digest;folder.mkdir(exist_ok=True);path=folder/'context.private.json'
    write_json(path,context)
    result={'version':1,'state':'partial' if index else 'awaiting_runtime','context_file':str(path),
            'directory':str(root),'index':index,'labels':labels,'available':bool(index and index.get('item_count',0)),
            'catalog_complete':False,'prepared_utc':now(),'source':'supplied private metadata' if context['catalog_inputs'] else 'automatic runtime bootstrap',
            'scope':'Display metadata only; currently registered content does not establish whole-game coverage, ownership or fit'}
    write_json(folder/'preparation.private.json',result)
    if emit:emit('LARP_PROGRESS '+('Wardrobe metadata cache ready (partial coverage).' if result['available'] else 'Wardrobe will prepare registered items automatically when gameplay is qualified.'),flush=True)
    return result


def prepare_installed(profile,root,staging,*,emit=None,indexer=_index,runtime_prepare=None):
    """All display relationships exist before a playable process is created."""
    from installation_catalog import prepare_installation,run_reader
    mode=profile.get('catalog_mode','installation');qualification=mode=='qualification';partial=mode in ('qualification','prepared')
    def read_metadata(reader,request,destination):
        if mode=='prepared':request=dict(request,catalog_mode=mode,scan_policy='metadata-first')
        if emit:emit('LARP_STAGE '+json.dumps(dict(stage='catalogs',state='running',message='Reading archive directories and item definitions')),flush=True)
        with reader_progress(destination,emit):
            return run_reader(reader,request,destination)
    installation=prepare_installation(profile,directory=root,emit=emit,runtime_prepare=runtime_prepare,runner=read_metadata)
    context={'catalog_inputs':[],'installation_catalog':installation['index_file'],
        'installation_generation':installation['generation'],'game_identity':installation['game_identity'],
        'catalog_index_root':str(root),'catalog_mode':mode}
    if qualification:context.update(qualification_session=True,disposable_data=True)
    # The legacy index adapter is reused as a readonly query backend; it does
    # not discover names, addresses or new definitions in this mode.
    if emit:emit('LARP_STAGE '+json.dumps(dict(stage='catalogs',state='running',message='Indexing prepared clothing choices')),flush=True)
    context,index=indexer(context,root)
    folder=staging/installation['generation'];folder.mkdir(exist_ok=True)
    path=folder/'context.private.json';write_json(path,context)
    sys.path.insert(0,str(REPO/'python'))
    from projectmandy_wardrobe.installation import query
    if emit:emit('LARP_STAGE '+json.dumps(dict(stage='catalogs',state='running',message='Projecting prepared clothing choices')),flush=True)
    browse=query(dict(context,op='catalog',body='current',_index_build=True))
    browse.update(schema='ProjectMandy.PreparedWardrobe',version=1,
        title_sha256=installation['game_identity']['title_sha256'],catalog_id=installation['generation'],
        status='available'if browse.get('items')else'verified_empty',total_items=len(browse.get('items',[])),offset=0,has_more=False,
        coverage_complete=not partial,trainer_ready=not partial and bool(browse.get('items')))
    if len(browse.get('items',[]))>131072:raise ValueError('Prepared wardrobe exceeds the bounded native browse count')
    raw=json.dumps(browse,separators=(',',':'),ensure_ascii=False).encode('utf-8')
    if len(raw)>64<<20:raise ValueError('Prepared wardrobe exceeds the native browse byte bound')
    browse_path=folder/'wardrobe-browse.private.json';browse_path.write_bytes(raw)
    if emit:emit('LARP_STAGE '+json.dumps(dict(stage='catalogs',state='running',message='Projecting prepared weapons and vehicles')),flush=True)
    report=read_json(installation['index_file']);entries=[]
    for item in report['items']:
        if item['disposition']!='selectable' or item['domain']=='wardrobe':continue
        weapon=item['domain']=='weapons';value=item['weapon_key']if weapon else item['model_key']
        value=int(value,0)if isinstance(value,str)else value
        entry={'kind':'weapon'if weapon else'vehicle','key':f'0x{value:08X}'if weapon else f'0x{value:016X}',
            'label':item['label'],'category':item['category'],'source':'Prepared local installation metadata',
            'label_basis':('Verified prelaunch TextStore metadata'if item['label_source'].get('origin')=='preparation_textstore'else item['label_source']['kind']+'; exact installed definition/localization relationship')}
        if weapon:
            group=item['weapon_group'];group=int(group,0)if isinstance(group,str)else group
            entry.update(group_key=f'0x{group:08X}',category_basis='Exact installed weapon-group definition')
        entries.append(entry)
    # Browser identities have a smaller contract than strict definition/class
    # coverage. Keep the disposition ledger unchanged and retain native checks.
    from projectmandy_catalog.vehicles import browser_candidates
    coverage=report.get('coverage_report')or{}
    candidate_vehicles=browser_candidates(coverage.get('registered_vehicle_metadata'),coverage.get('installed_model_names'),
        title_sha256=installation['game_identity']['title_sha256'])
    strict_vehicle_keys={entry['key']for entry in entries if entry['kind']=='vehicle'}
    entries.extend(entry for entry in candidate_vehicles if entry['key']not in strict_vehicle_keys)
    browser_counts=dict(wardrobe=len(browse.get('items',[])),weapons=sum(entry['kind']=='weapon'for entry in entries),
        vehicles=sum(entry['kind']=='vehicle'for entry in entries),models=0)
    context['browser_counts']=dict(browser_counts)
    context['metadata_prepared']=True
    write_json(path,context)
    features=folder/'feature-catalogue.private.json'
    write_json(features,{'version':1,'build':1794606036,'entries':entries,'installation_generation':installation['generation'],
        'catalog_complete':not partial,'catalog_mode':mode,'source':'Prepared installation; current-session registration remains separately qualified'})
    audit_path=None
    if qualification:
        keys=set()
        for item in report['items']:
            if item['domain']!='weapons':continue
            value=item.get('weapon_key');value=int(value,0)if isinstance(value,str)else value
            if type(value)is int and 0<value<=0xffffffff:keys.add(value)
        audit_path=folder/'weapon-audit-input.private.json'
        write_json(audit_path,dict(schema='ProjectMandy.PreparedWeaponAudit',version=1,title_sha256=installation['game_identity']['title_sha256'],
            catalog_id=installation['generation'],catalog_mode=mode,qualification_session=True,disposable_data=True,
            read_only=True,no_mutation_authority=True,items=[dict(key=f'0x{value:08x}')for value in sorted(keys)],
            discovered=report['domains']['weapons']['discovered'],identified=len(keys),
            scope='All discovered exact weapon identities for fresh process binding; names and fit are not asserted.'))
    result={'version':1,'mode':mode,'state':mode if partial else'ready','context_file':str(path),'directory':str(root),
        'index':index,'labels':None,'available':any(browser_counts.values()),'catalog_complete':not partial,
        'trainer_ready':not partial and all(browser_counts.values()),'browser_counts':browser_counts,
        'wardrobe_available':bool(browser_counts['wardrobe']),'metadata_prepared':True,'prepared_utc':now(),
        'source':'local installation before gameplay','installation':installation,'wardrobe_browse':str(browse_path),
        'feature_catalogue':str(features),'disposition_ledger':installation['index_file'],
        'scope':'Static names/relationships ready; current actor, ownership, availability and fit are checked separately'}
    if qualification:
        ready=sum(row['resolved']for row in report['domains'].values());unresolved=sum(row['unresolved']for row in report['domains'].values())
        result.update(qualification_session=True,disposable_data=True,audit_weapon_ids=str(audit_path),
            qualification_summary=f'Qualification: {ready} ready / {unresolved} unresolved',coverage_complete=False)
        context['qualification_summary']=result['qualification_summary'];write_json(path,context)
    elif mode=='prepared':
        ready=sum(row['resolved']for row in report['domains'].values());unresolved=sum(row['unresolved']for row in report['domains'].values())
        result.update(prepared_metadata_only=True,coverage_complete=False,
            preparation_summary=f'Prepared metadata: {ready} ready / {unresolved} unresolved')
        context['preparation_summary']=result['preparation_summary'];write_json(path,context)
    result['browser_summary']='Prepared browser: '+', '.join(f'{count:,} {domain}'for domain,count in browser_counts.items())
    result['unavailable_domains']=[domain for domain,count in browser_counts.items()if not count]
    if emit:emit('LARP_PROGRESS '+result['browser_summary']+'. Empty domains remain unavailable; current-session gameplay qualification is separate.',flush=True)
    write_json(folder/'preparation.private.json',result)
    if emit:emit('LARP_PROGRESS '+result.get('qualification_summary',result.get('preparation_summary','Clothing, weapons and vehicles prepared before gameplay.')),flush=True)
    return result

def prepare_profile(profile,*,emit=None,runtime_prepare=None):
    if not isinstance(profile.get('projectmandy_addon'),dict) or not profile['projectmandy_addon'].get('enabled'):
        return dict(profile),None
    result=profile.get('_catalog_preparation')
    if result is not None and (profile.get('qualification_catalog_manifest') is not None or profile.get('prepared_catalog_manifest') is not None):
        # Revalidate the hash-pinned external generation before each launch chain
        # handoff. This is file-only, never an implicit game/archive discovery.
        from cached_qualification_catalog import prepare as prepare_cached
        refreshed=prepare_cached(profile,result['directory'],emit=emit)
        if result.get('external_manifest')!=refreshed.get('external_manifest'):raise ValueError('Cached qualification preparation belongs to another external manifest')
        result=refreshed
    if result is None:result=prepare(profile,emit=emit,runtime_prepare=runtime_prepare)
    elif result.get('mode','legacy') != profile.get('catalog_mode','installation'):
        raise ValueError('Discard cached preparation from another catalog mode before launch')
    return dict(profile,_catalog_preparation=result),result

def make_state(receipt,prepared):
    addon=receipt['addon'];run=private_path(addon['session']);home=private_path(addon['home'])
    if home!=(run/'shvi').resolve():raise ValueError('Catalog home differs from this staged addon')
    native=dict(receipt['explicit_env']);native['VICTORY_LOAD_DLLS']=native.get('PROJECTMANDY_HOST_DLLS',native.get('VICTORY_LOAD_DLLS',''))
    exe=Path(receipt['argv'][2]).resolve();native['VICTORY_GAME_DIR']=str(exe.parent)
    return {'pid':receipt['pid'],'identity':receipt['identity'],'run':str(run),'native_environment':native,
            'game_executable':str(exe),'catalog_preparation':prepared,'read_only':True}

def start(receipt,prepared,*,popen=subprocess.Popen,alive=identity):
    """Called only by the root-owned launcher after it creates its native child."""
    if receipt.get('mode')!='play' or not receipt.get('addon',{}).get('enabled'):return None
    if alive(receipt['pid'])!=receipt['identity']:raise ValueError('Catalog service game identity changed')
    state=make_state(receipt,prepared);run=Path(state['run']);token=f"{state['pid']}-{state['identity']['created']}"
    record=run/f'catalog-service-{token}.private.json'
    if record.is_file():
        old=read_json(record)
        if old.get('game_identity')==state['identity'] and old.get('identity') and alive(old['pid'])==old['identity']:return old
        raise ValueError('Catalog service receipt exists; do not start a duplicate session service')
    state_path=run/f'catalog-state-{token}.private.json';write_json(state_path,state)
    env=dict(os.environ,PROJECTMANDY_PRIVATE_DIR=str(run),PYTHONIOENCODING='utf-8')
    log=run/f'catalog-service-{token}.log'
    command=[sys.executable,'-B',str(REPO/'tools/catalog_preparation.py'),'serve','--state',str(state_path)]
    with log.open('xb')as stream:
        child=popen(command,env=env,stdin=subprocess.DEVNULL,stdout=stream,stderr=subprocess.STDOUT,creationflags=0x08000000 if os.name=='nt' else 0)
    try:
        owner=alive(child.pid)
        if not owner:raise ValueError('Catalog service did not publish a process identity')
        result={'pid':child.pid,'identity':owner,'game_identity':state['identity'],'state_file':str(state_path),'log':str(log),'state':'starting'}
        write_json(record,result);return result
    except BaseException:
        if child.poll() is None:child.terminate();child.wait(timeout=5)
        raise

def _run_export(command,env,timeout=180):
    state=read_json(command[command.index('--state')+1]);started=time.monotonic()
    child=subprocess.Popen(command,env=env,stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=0x08000000 if os.name=='nt' else 0)
    try:
        while True:
            if identity(state['pid'])!=state['identity']:raise ValueError('Owned game ended during read-only metadata export')
            if time.monotonic()-started>=timeout:raise subprocess.TimeoutExpired(command,timeout)
            try:out,err=child.communicate(timeout=.5);break
            except subprocess.TimeoutExpired:pass
        if child.returncode:raise ValueError((err or out or 'Read-only metadata export refused')[-500:])
    finally:
        if child.poll()is None:
            child.terminate()
            try:child.wait(timeout=5)
            except subprocess.TimeoutExpired:child.kill();child.wait()

def merge_runtime(context,manifest,state):
    if manifest.get('read_only')is not True or manifest.get('pid')!=state['pid'] or manifest.get('identity')!=state['identity'] or manifest.get('game_catalog_complete')is not False:
        raise ValueError('Registered catalog does not belong to this exact process')
    paths=manifest.get('catalog_inputs')
    if not isinstance(paths,list) or not 1<=len(paths)<=8:raise ValueError('No bounded registered metadata reports supplied')
    keep=[];archived=list(context.get('historical_catalog_inputs',[]))
    for name in context.get('catalog_inputs',[]):
        report=read_json(name)
        if report.get('status')in('runtime_wardrobe_catalogue','ownership_item_mapping','ownership_catalog_candidates'):archived.append(name)
        else:keep.append(name)
    if len(keep)+len(paths)>8:raise ValueError('Current catalog and preserved sources exceed the bounded input count')
    for name in paths:
        report=read_json(name)
        if report.get('read_only')is not True or report.get('pid')!=state['pid'] or report.get('identity')!=state['identity']:raise ValueError('Registered shard process identity differs')
    result=dict(context,catalog_inputs=keep+paths,historical_catalog_inputs=list(dict.fromkeys(archived)),
                expected_pid=state['pid'],expected_creation=str(state['identity']['created']))
    for key in ('catalog_index','catalog_index_fingerprint'):result.pop(key,None)
    return result

def refresh_registered(state_path,context_path,*,alive=identity,runner=_run_export,indexer=_index):
    """One attach/export/index operation, outside menu request handling."""
    state=read_json(state_path);run=Path(state['run']);home=Path(state['native_environment']['SHVI_HOME'])
    if alive(state['pid'])!=state['identity']:raise ValueError('Game identity changed before metadata export')
    qualified=home/'appearance_qualification.json'
    if not qualification_matches(read_json(qualified),state):raise ValueError('Fresh linked-program qualification is not ready')
    output=run/'catalog-runtime'/f"{state['pid']}-{state['identity']['created']}-{uuid.uuid4().hex}"
    env=dict(os.environ,PROJECTMANDY_PRIVATE_DIR=str(run),PYTHONIOENCODING='utf-8')
    runner([sys.executable,'-B',str(REPO/'tools/wardrobe_catalog_export.py'),'--state',str(state_path),'--qualification',str(qualified),'--exe',state['game_executable'],'--out',str(output),'--allow-partial'],env)
    manifest=read_json(output/'manifest.private.json')
    if alive(state['pid'])!=state['identity']:raise ValueError('Game identity changed during metadata export')
    def build_context(value):
        return merge_runtime(value,manifest,state)
    index={}
    def build_index(value,root):
        built,receipt=indexer(value,root)
        index.clear();index.update(receipt)
        return built,receipt
    # Never hold the broker's context reader lock while parsing 88k definitions
    # and building a replacement SQLite generation.
    context=publish_indexed_context(context_path,build_context,state,alive,build_index)
    # The selected outfit is optional; absent/early player data never makes a
    # registered catalog disappear. It grants no mutation authority.
    scene=output.parent/(output.name+'-selected.private.json');scene_error=None
    try:
        runner([sys.executable,'-B',str(REPO/'tools/appearance_active_probe.py'),'--state',str(state_path),'--exe',state['game_executable'],'--out',str(scene)],env,timeout=30)
        snapshot=read_json(scene)
        if snapshot.get('status')!='snapshot' or snapshot.get('read_only')is not True or snapshot.get('pid')!=state['pid'] or snapshot.get('identity')!=state['identity']:raise ValueError('Selected outfit snapshot identity differs')
        with context_lock(context_path):
            if alive(state['pid'])!=state['identity']:raise ValueError('Game identity changed before scene publication')
            context=read_json(context_path);context.update(scene_input=str(scene),scene_origin='Selected outfit from this owned play',expected_pid=state['pid'],expected_creation=str(state['identity']['created']))
            write_json(context_path,context)
    except (OSError,ValueError,subprocess.SubprocessError)as error:scene_error=str(error)[-350:]
    return {'status':'partial','index':index,'registered_complete':manifest.get('registered_registry_complete')is True,'catalog_complete':False,'scene_error':scene_error,'manifest':str(output/'manifest.private.json')}

def status_document(state,context,broker,*,phase='preparing',detail='',runtime=None):
    index=context.get('catalog_index');item_count=context.get('catalog_item_count',0)
    item_count=item_count if type(item_count)is int and 0<=item_count<=1_000_000 else 0
    service_available=bool(index and Path(index).is_file() and broker.get('ready') and broker.get('healthy'))
    available=service_available and item_count>0
    counts=context.get('browser_counts')
    counts={key:(counts.get(key,0)if type(counts.get(key,0))is int and 0<=counts.get(key,0)<=1_000_000 else 0)
        for key in ('wardrobe','weapons','vehicles','models')}if isinstance(counts,dict)else dict(wardrobe=item_count,weapons=0,vehicles=0,models=0)
    if service_available and not item_count and phase not in('error','failed') and context.get('catalog_mode')in('installation','qualification','prepared'):
        phase='unavailable';detail=(detail+' No usable prepared clothing entries; see the metadata coverage report.').strip()
    epoch=str(context.get('catalog_index_fingerprint',''))+':'+str(broker.get('generation',0))
    complete=context.get('catalog_mode')=='installation' and bool(context.get('installation_catalog'))
    return {'schema':SCHEMA,'version':1,'pid':state['pid'],'identity':state['identity'],'creation_filetime':str(state['identity']['created']),'updated_utc':now(),
            'phase':phase,'available':available,'epoch':epoch,'catalog_complete':complete,
            'trainer_ready':complete and all(counts.values()),'detail':detail,'browser_counts':counts,
            'item_count':item_count,
            'wardrobe':{'index':index,'fingerprint':context.get('catalog_index_fingerprint'),'catalog_complete':complete},
            'broker':broker,'runtime':runtime}

def refresh_weapons(state,home):
    """Observe the qualifier's single-writer publication; never race its census."""
    capture=read_json(home/'registered-weapons.private.json')
    if capture.get('pid')!=state['pid'] or str(capture.get('creation_filetime'))!=str(state['identity']['created']):
        raise ValueError('Weapon metadata does not match the owned game')
    path=home/'feature_catalogue.json'
    value=read_json(path)
    if value.get('weapon_capture_pid')!=state['pid'] or str(value.get('weapon_capture_creation'))!=str(state['identity']['created']):
        raise ValueError('Qualified weapon catalog publication is not ready')
    return {'status':'partial','entries':len(value.get('entries',[])),'source':'current qualified registry','catalog_complete':False}

def recovery_request(path,state,epoch):
    """A fixed read-only control message, never an operation to run in-game."""
    with Path(path).open('rb')as file:raw=file.read(16385)
    if len(raw)>16384:raise ValueError('Catalog recovery request exceeds its bound')
    value=json.loads(raw.decode('utf-8-sig'))
    if (not isinstance(value,dict)or type(value.get('pid'))is not int or value['pid']!=state['pid']or
        type(value.get('creation_filetime'))is not str or value['creation_filetime']!=str(state['identity']['created'])or
        value.get('epoch')!=epoch or value.get('action')!='restart_readonly_broker'or value.get('operation')!='catalog'or
        not isinstance(value.get('id'),str)or not value['id'].startswith(str(state['pid'])+'-wardrobe-')or
        not 1<=len(value['id'])<=96 or any(c not in '0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_'for c in value['id'])):
        raise ValueError('Catalog recovery request is not for the exact owned read-only epoch')
    return value

def previous_broker_generation(status,state):
    try:published=read_json(status)
    except (OSError,ValueError):return 0
    if published.get('pid')!=state['pid'] or published.get('identity')!=state['identity']:return 0
    generation=published.get('broker',{}).get('generation',0)
    return generation if type(generation)is int and 0<=generation<1_000_000 else 0

def supervise(state_path,*,alive=identity,popen=subprocess.Popen,sleeper=time.sleep,clock=time.monotonic):
    state=read_json(state_path);run=private_path(state['run']);home=private_path(state['native_environment']['SHVI_HOME']);prepared=state['catalog_preparation']
    installation_mode=prepared.get('mode') in ('installation','qualification','prepared')
    if state_path.resolve().parent!=run.resolve() or alive(state['pid'])!=state['identity']:raise ValueError('Catalog supervisor requires its exact owned play')
    context_path=run/'wardrobe-context.json';context=read_json(prepared['context_file'])
    # Model projection is staged after the static wardrobe index. Publish its
    # final counts rather than the earlier placeholder zero in broker status.
    if isinstance(prepared.get('browser_counts'),dict):context['browser_counts']=dict(prepared['browser_counts'])
    status=home/'catalog_status.json';env=dict(os.environ,PROJECTMANDY_PRIVATE_DIR=str(run),PYTHONIOENCODING='utf-8')
    jobs={};restarts=0;generation=previous_broker_generation(status,state);runtime={};worker=None;attempts=0;retry_at=0;weapons_done=False
    # A launcher session directory may be reused after a failed/ended play.
    # Exclusive creation must not reuse the preceding supervisor's log names.
    service_id=f"{state['pid']}-{state['identity']['created']}-{uuid.uuid4().hex}"
    def worker_job():
        try:runtime.update(refresh_registered(state_path,context_path))
        except Exception as error:runtime.update(status='error',error=str(error)[-500:])
    def spawn_broker():
        nonlocal generation
        generation+=1;log=run/f'wardrobe-broker-{service_id}-{generation}.log'
        with log.open('xb')as stream:child=popen([sys.executable,'-B',str(REPO/'tools/wardrobe_broker.py'),'--state',str(state_path),'--context',str(context_path)],env=env,stdin=subprocess.DEVNULL,stdout=stream,stderr=subprocess.STDOUT,creationflags=0x08000000 if os.name=='nt' else 0)
        jobs['wardrobe']=child;return child
    with context_lock(run/'catalog-supervisor'):
        write_json(context_path,context)
        try:
            child=spawn_broker();started=clock()
            while alive(state['pid'])==state['identity']:
                try:heartbeat=read_json(home/'wardrobe_broker_status.json')
                except (OSError,ValueError):heartbeat={}
                ready=(heartbeat.get('pid')==state['pid'] and heartbeat.get('identity')==state['identity']
                       and heartbeat.get('broker_pid')==child.pid and heartbeat.get('ready')is True
                       and heartbeat.get('read_only')is True)
                fresh=ready and 0<=time.time_ns()-heartbeat.get('updated_ns',0)<=10_000_000_000
                healthy=child.poll()is None and (fresh or clock()-started<5)
                recover=False;request_path=home/'catalog_recovery_request.json'
                if request_path.is_file():
                    try:
                        epoch=str(context.get('catalog_index_fingerprint',''))+':'+str(generation)
                        requested=recovery_request(request_path,state,epoch)
                        request_path.replace(run/('catalog-recovery-'+uuid.uuid4().hex+'.private.json'))
                        if restarts<1:recover=True;runtime['recovery']={'id':requested['id'],'state':'restarting read-only broker once'}
                        else:runtime['recovery']={'id':requested['id'],'state':'unavailable; one restart already used'}
                    except (OSError,ValueError)as error:runtime['recovery_error']=str(error)[-350:]
                if recover:healthy=False
                if not healthy and child.poll()is None:
                    child.terminate()
                    try:child.wait(timeout=5)
                    except subprocess.TimeoutExpired:child.kill();child.wait()
                if not healthy and restarts<1:
                    restarts+=1;child=spawn_broker();ready=False;started=clock()
                try:context=read_json(context_path)
                except (OSError,ValueError):pass
                qualified=False
                try:qualified=qualification_matches(read_json(home/'appearance_qualification.json'),state)
                except (OSError,ValueError):pass
                if not installation_mode and not weapons_done and (home/'registered-weapons.private.json').is_file():
                    try:runtime['weapons']=refresh_weapons(state,home);weapons_done=True
                    except (OSError,ValueError,ImportError)as error:runtime['weapon_error']=str(error)[-350:]
                if not installation_mode and qualified and attempts<3 and (worker is None or not worker.is_alive()) and runtime.get('status')!='partial' and clock()>=retry_at:
                    attempts+=1;runtime.pop('status',None);runtime.pop('error',None);retry_at=clock()+30;worker=threading.Thread(target=worker_job,daemon=True);worker.start()
                if not installation_mode and 'owned'not in jobs and context.get('save_input') and qualified:
                    with (run/f'wardrobe-owned-{service_id}.log').open('xb')as stream:jobs['owned']=popen([sys.executable,'-B',str(REPO/'tools/wardrobe_owned_broker.py'),'--state',str(state_path),'--config',str(context_path)],env=env,stdin=subprocess.DEVNULL,stdout=stream,stderr=subprocess.STDOUT,creationflags=0x08000000 if os.name=='nt' else 0)
                broker={'ready':ready,'healthy':healthy,'generation':generation,'restarts':restarts,'owned_available':bool(context.get('save_input'))}
                detail='Registered metadata is partial; ownership and garment fit are separate.' if context.get('catalog_index') else 'Waiting for current gameplay metadata; no manual catalog is required.'
                phase='partial' if context.get('catalog_index') and ready and healthy else 'preparing'
                if installation_mode:
                    phase=(prepared.get('mode')if prepared.get('mode')in('qualification','prepared')else'ready')if context.get('catalog_index')and ready and healthy else'preparing'
                    detail=context.get('qualification_summary',context.get('preparation_summary',''))+' Prepared catalog metadata; current actor, ownership and item application are qualified separately. No gameplay metadata discovery runs.'
                if not healthy and restarts>=1:phase='error';detail='Wardrobe metadata service stopped after its one permitted restart.'
                elif runtime.get('recovery',{}).get('state','').startswith('unavailable'):phase='error';detail='Read-only wardrobe recovery unavailable; this play already used its one broker restart.'
                elif runtime.get('status')=='error' and not context.get('catalog_index'):phase='error';detail=runtime['error']
                elif not qualified and clock()-started>=600:phase='error';detail='Current gameplay qualification is not ready; no catalog scan was started.'
                if alive(state['pid'])!=state['identity']:break
                write_json(status,status_document(state,context,broker,phase=phase,detail=detail,runtime=runtime.copy()))
                sleeper(1)
        finally:
            # Let identity-aware helpers reap their exporter handles first.
            if worker is not None:worker.join(timeout=2)
            owned=jobs.get('owned')
            if owned is not None and owned.poll()is None:
                try:owned.wait(timeout=2)
                except subprocess.TimeoutExpired:pass
            for child in jobs.values():
                if child.poll()is None:
                    child.terminate()
                    try:child.wait(timeout=5)
                    except subprocess.TimeoutExpired:child.kill();child.wait()
            # An older play must never overwrite a newer play's readiness.
            try:published=read_json(status)
            except (OSError,ValueError):published={}
            if not published or (published.get('pid')==state['pid'] and published.get('identity')==state['identity']):
                detail=('Wardrobe metadata supervisor stopped unexpectedly; inspect its service log.'
                        if alive(state['pid'])==state['identity'] else 'Owned game ended; wardrobe service stopped.')
                write_json(status,status_document(state,context,{'ready':False,'healthy':False,'generation':generation,'restarts':restarts},phase='error',detail=detail))

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('command',choices=('prepare','serve'));parser.add_argument('--profile');parser.add_argument('--state');args=parser.parse_args()
    if args.command=='prepare':print(json.dumps(prepare(read_json(args.profile)),indent=2))
    else:supervise(Path(args.state))
if __name__=='__main__':main()
