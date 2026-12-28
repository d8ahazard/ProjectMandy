"""Root-owned preload handoff for read-only, pre-gameplay metadata snapshots.

An exported acknowledgement means stable snapshot acquisition only. It does not
assert catalog completeness, ownership, application authority or physical fit.
The root launcher owns child creation, waiting and termination; this module
never launches a process, calls target functions or writes target memory.
"""
from __future__ import annotations
import hashlib
import json
from pathlib import Path
import re
import sys
import time

from pm_runtime import REPO, identity, private_path, read_json, sha256, write_json

SCHEMA = 'ProjectMandy.MetadataPreparation'
GENERATION_INSTABILITY = frozenset((
    'Bucket changed during snapshot; discard graph',
    'Hash index changed during snapshot; discard graph',
    'Appearance record changed during snapshot; discard graph',
    'Leaf metadata generation changed',
    'Catalog metadata changed during enumeration',
    'Leaf registry changed during enumeration',
    'Leaf state/tag metadata changed during enumeration',
    'Metadata changed during preparation snapshot',
    'Pedtype property policy changed during snapshot',
    'Pedtype policy changed before static publication',
    'Cached text controls changed during preparation',
    'Primary label metadata changed during capture',
    'Bank/node metadata changed across capture',
    'Item primary label mapping changed across text capture',
    'Cached TextStore bank generation changed across wardrobe batches',
    'Model registry/pool changed during full census',
    'Model key/token/exclusion arrays changed during census',
    'Model identity/type changed during census',
))


def retry_generation_snapshot(attempt,*,deadline,max_attempts=4,emit=None,clock=time.monotonic,sleep=time.sleep):
    """Discard whole read-only attempts only for known concurrent mutations.

    The callback creates a fresh bounded reader and revalidates process, mapped
    code and layout on every attempt. No target call or gameplay action is sent.
    Invalid pointers, layouts, decoding and exhausted budgets are not retried.
    """
    from appearance_live_probe import Refusal
    if type(max_attempts)is not int or not 1<=max_attempts<=4:raise ValueError('Snapshot attempts must be bounded to1..4')
    for number in range(1,max_attempts+1):
        if clock()>=deadline:raise TimeoutError('Metadata snapshot retry deadline reached')
        try:return attempt()
        except Exception as error:
            if not isinstance(error,(ValueError,Refusal)) or str(error) not in GENERATION_INSTABILITY or number==max_attempts or clock()+.25>=deadline:raise
            if emit:emit(f'LARP_PROGRESS Catalog registry changed; discarding read-only snapshot and retrying ({number}/{max_attempts}).',flush=True)
            sleep(.25)
CENSUS_INSTABILITY = frozenset(m for m in GENERATION_INSTABILITY if m.startswith('Model '))


def stable_vehicle_census(new_reader,title,*,attempts=8,emit=None,sleep=time.sleep):
    """The resident-model census alone races streaming while the world loads.

    Re-reading it (with a fresh bounded reader) avoids discarding the whole
    snapshot for a registry that settles within seconds. Other refusals stand.
    """
    from appearance_live_probe import Refusal
    import feature_vehicle_registry
    for number in range(1,attempts+1):
        try:return feature_vehicle_registry.census(new_reader(),title)
        except Refusal as error:
            if str(error) not in CENSUS_INSTABILITY or number==attempts:raise
            if emit:emit(f'LARP_PROGRESS Catalogs: model registry still streaming; re-reading the vehicle census ({number}/{attempts}).',flush=True)
            sleep(min(2.0,.25*number))
LAYOUT_GUARDS = (
    (0x3084a70,1088,'aa2a18efdbc03de64834ba294e8e5ee03d8aa22275e90ae8ab4e7f2964524c97'),
    (0x14739b0,210,'b3b1a4ab690c8f4065eca6e2448fe722e4c952dc733f7c718654e8551000f299'),
    (0x3e97600,794,'4545dadfdde3a2b62a6c4cd772888fb0d8af4eec3bf4b0684d4a5310e1a5a843'))


def _check_layout(reader,title):
    for rva,size,digest in LAYOUT_GUARDS:
        if hashlib.sha256(reader.read(title+rva,size)).hexdigest()!=digest:
            raise ValueError('Mapped preparation metadata layout differs from the qualified title')


def registered_leaf_snapshot(leaves,title_sha256):
    """Separate stable enumeration from usable metadata, without dropping rows."""
    enumeration_complete=bool(leaves) and all(row.get('snapshot_complete')is True
        and row.get('record_snapshot_verified')is True for row in leaves)
    unresolved=sum(row.get('metadata_complete')is not True or row.get('ancestry_complete')is not True
        or row.get('qualifier_lookup_verified')is not True or row.get('record_snapshot_verified')is not True for row in leaves)
    metadata_complete=enumeration_complete and unresolved==0
    return dict(schema='ProjectMandy.RegisteredLeaves',version=1,title_sha256=title_sha256,
        read_only=True,no_native_calls=True,enumeration_complete=enumeration_complete,
        consistency='global-generation' if enumeration_complete else 'per-record',
        complete=enumeration_complete and metadata_complete,metadata_complete=metadata_complete,
        rows_discovered=len(leaves),rows_unresolved=unresolved,items=leaves)


def preparation_leaf_options(catalog_mode):
    """Only the explicit preview accepts individually verified streaming rows.

    A partial observation cannot establish global coverage or application
    authority. Strict installation and disposable qualification keep their
    existing whole-generation contract.
    """
    if catalog_mode not in ('installation','qualification','prepared'):
        raise ValueError('Unsupported preparation catalog mode')
    return dict(allow_partial=catalog_mode=='prepared')


def wait_leaf_registry_quiet(reader,root_address,*,deadline,emit=None,clock=time.monotonic,sleep=time.sleep):
    """Observe one second of unchanged ready root/header, without scanning rows.

    This is a bounded registration readiness condition, not an atomic snapshot.
    The subsequent fresh Bucket and strict generation validation remain required.
    The supplied reader retains its existing call/byte budget and deadline.
    """
    from appearance_live_probe import u32,u64,Refusal
    previous=None;quiet_since=None;next_progress=clock()
    while clock()<deadline:
        root=reader.read(root_address,8);pointer=u64(root);header=None;records=capacity=0
        if pointer:
            header=reader.read(pointer,48)
            records,capacity=u32(header,12),u32(header,8)
            if header[0x28]==1:
                groups=u32(header,0x18)
                if records>capacity or capacity>131072:
                    raise Refusal('Invalid or unbounded flat-array count/capacity')
                if groups>8192 or (groups and groups & (groups-1)):
                    raise Refusal('Unbounded or unsupported bucket group count')
                ready=bool(records and groups)
            else:ready=False
            # Reject a torn root/header sample as unready, not as stability.
            ready=ready and reader.read(root_address,8)==root
        else:ready=False
        now=clock();marker=(root,header)if ready else None
        if marker is None:
            previous=None;quiet_since=None
        elif marker!=previous:
            previous=marker;quiet_since=now
        quiet=0 if quiet_since is None else now-quiet_since
        if marker is not None and quiet>=1.0 and now<deadline:
            if emit:emit(f'LARP_PROGRESS Catalogs: appearance registry settled ({records:,} records).',flush=True)
            return root,header
        if emit and now>=next_progress:
            emit(f'LARP_PROGRESS Catalogs: waiting for appearance registry registration ({records:,} records, {capacity:,} capacity; {quiet:.1f}s unchanged).',flush=True)
            next_progress=now+2
        remaining=deadline-clock()
        if remaining>0:sleep(min(.25,remaining))
    raise TimeoutError('Appearance registry did not remain ready and unchanged for one second before the registration deadline')


def _marker(value, pid, nonce, states):
    return (isinstance(value, dict) and value.get('schema') == SCHEMA and
        type(value.get('version')) is int and value['version'] == 1 and type(value.get('pid')) is int and
        value['pid'] == pid and value.get('nonce') == nonce and value.get('state') in states)


def wait_ready(receipt, jobdir, nonce, *, timeout=180, alive=identity, clock=time.monotonic, sleep=time.sleep):
    """Only the exact root-owned process can participate in this handoff."""
    if not re.fullmatch(r'[0-9a-f]{32}', nonce): raise ValueError('Invalid metadata preparation nonce')
    jobdir = private_path(jobdir)
    if not jobdir.is_dir() or jobdir.is_symlink(): raise ValueError('Existing private preparation directory required')
    persistent=receipt.get('persistent_preparation') is True
    if (receipt.get('mode') not in ('preload','metadata') and not (receipt.get('mode')=='play' and persistent)) or not receipt.get('identity'):
        raise ValueError('Metadata preparation requires a root-owned metadata bootstrap or explicit preload diagnostic receipt')
    if not isinstance(timeout,(int,float))or not 0<timeout<=180:raise ValueError('Metadata preparation deadline must be bounded to180 seconds')
    deadline = clock()+timeout
    while clock() < deadline:
        if alive(receipt['pid']) != receipt['identity']:
            raise ValueError('Owned preparation process identity changed or exited')
        marker = jobdir/'ready.json'
        if marker.is_file():
            if marker.is_symlink() or marker.stat().st_size > 4096: raise ValueError('Invalid preparation marker extent')
            value = read_json(marker)
            if not _marker(value, receipt['pid'], nonce, {'ready'}): raise ValueError('Preparation marker does not match owned process/nonce')
            return deadline
        sleep(0.1)
    raise TimeoutError('Preload metadata readiness marker did not arrive before its deadline')


def wait_prepared(receipt,jobdir,nonce,*,timeout=30,alive=identity,clock=time.monotonic,sleep=time.sleep):
    """The native side must consume exported ack before it accepts continuation."""
    if receipt.get('persistent_preparation') is not True or not receipt.get('identity'):raise ValueError('Persistent preparation receipt required')
    if not re.fullmatch(r'[0-9a-f]{32}',nonce) or not 0<timeout<=180:raise ValueError('Invalid bounded continuation handoff')
    directory=private_path(jobdir)
    if directory.is_symlink() or not directory.is_dir():raise ValueError('Invalid preparation directory')
    deadline=clock()+timeout
    while clock()<deadline:
        if alive(receipt['pid'])!=receipt['identity']:raise ValueError('Owned preparation process identity changed or exited')
        path=directory/'prepared.json'
        if path.is_file():
            if path.is_symlink() or path.stat().st_size>4096 or not _marker(read_json(path),receipt['pid'],nonce,{'exported'}):
                raise ValueError('Prepared marker does not match owned process/nonce')
            return deadline
        sleep(.1)
    raise TimeoutError('Native export acknowledgement was not observed')


def continue_prepared(receipt,jobdir,nonce,*,failed=False,alive=identity):
    """Publish one nonce-bound decision, never gameplay authority or a retry."""
    if receipt.get('persistent_preparation') is not True or not receipt.get('identity') or not re.fullmatch(r'[0-9a-f]{32}',nonce):
        raise ValueError('Persistent owned preparation contract required')
    if alive(receipt['pid'])!=receipt['identity']:raise ValueError('Owned preparation process identity changed or exited')
    directory=private_path(jobdir)
    if directory.is_symlink() or not directory.is_dir():raise ValueError('Invalid preparation directory')
    if not failed:
        path=directory/'prepared.json'
        if path.is_symlink() or not path.is_file() or path.stat().st_size>4096 or not _marker(read_json(path),receipt['pid'],nonce,{'exported'}):
            raise ValueError('Cannot continue before native acknowledgement')
    destination=directory/'continue.json'
    if destination.exists():raise ValueError('Continuation decision already published; never resubmit')
    value=dict(schema=SCHEMA,version=1,pid=receipt['pid'],nonce=nonce,state='failed' if failed else 'continue')
    write_json(destination,value)
    return value


def _mapped_title(reader, process, run_directory, jobdir, executable):
    import appearance_live_probe as live
    size, tails = live.profile(executable)
    # The mapper is manually loaded. Accept bases only from this owned launch's
    # console and then verify PE identity and independent original code tails.
    console = bytearray()
    for name in ('stdout.log', 'stderr.log', 'console.log'):
        path = run_directory/name
        if path.is_file() and not path.is_symlink():
            with path.open('rb') as stream: console.extend(stream.read(4 << 20))
    acquisition = jobdir/'acquisition'; acquisition.mkdir(exist_ok=True)
    (acquisition/'console.log').write_bytes(console)
    return live.find_title(reader, process, acquisition/'state.private.json', size, tails)


def read_only_prepare(receipt, jobdir, nonce, game_executable, *, run_directory=None, timeout=180,registration_timeout=180,emit=None,locale="en-US",catalog_mode='installation'):
    """Acquire exact ItemDB and leaf metadata during the runtime's preload hold.

    `receipt` is the unchanged root-owned metadata-bootstrap launch receipt.
    Explicit preload diagnostic receipts remain accepted to reproduce startup
    failures; ordinary gameplay receipts are always refused.
    No live trainer qualification is required or borrowed. Static outputs carry
    no PID, address, creation time, resource handle or mutation authority.
    The explicit prepared preview accepts per-record observations and reports
    incomplete global coverage; it does not relax session/application checks.
    """
    leaf_options=preparation_leaf_options(catalog_mode)
    sys.path.insert(0, str(REPO/'python'))
    import appearance_live_probe as live
    from projectmandy_catalog.itemdb import collect as collect_items, MetadataNotReady
    from projectmandy_catalog.pedtype import collect_policy, PolicyNotReady
    from projectmandy_catalog.cached_text import collect as collect_text_controls
    from projectmandy_wardrobe.registry import collect as collect_leaves
    from weapon_names_probe import check_profiles
    from weapon_names_probe import primary_label_keys,collect_weapon_display_names
    from wardrobe_names_probe import collect_wardrobe_display_names
    from projectmandy_catalog.prepared_names import weapon_display_snapshot
    from qualify_features import registered_weapons,registered_weapon_groups,original_spans
    import feature_vehicle_registry
    from trainer_cheat_qualification import WEAPON_GROUP_SPANS
    jobdir=private_path(jobdir); game_executable=Path(game_executable).resolve()
    run_directory=private_path(run_directory or receipt.get('run_directory') or jobdir/'preload')
    deadline=wait_ready(receipt,jobdir,nonce,timeout=timeout)
    maximum=1200 if receipt.get('persistent_preparation') is True else 180
    if not isinstance(registration_timeout,(int,float)) or not 0<registration_timeout<=maximum:
        raise ValueError('Metadata registration deadline exceeds this launch contract')
    deadline=time.monotonic()+registration_timeout
    ack=dict(schema=SCHEMA,version=1,pid=receipt['pid'],nonce=nonce)
    process=None
    try:
        if sha256(game_executable) != live.TITLE_SHA256: raise ValueError('Installation title differs from supported metadata layout')
        process=live.Process(receipt)
        overall_deadline=time.monotonic()+registration_timeout+timeout
        def snapshot_attempt():
            deadline=min(overall_deadline,time.monotonic()+registration_timeout)
            process.verify()
            if identity(receipt['pid']) != receipt['identity']:raise ValueError('Preparation identity changed before snapshot attempt')
            def read(address,count):
                if time.monotonic() >= deadline: raise TimeoutError('Preparation snapshot deadline reached')
                return process.read(address,count)
            reader=live.BudgetReader(read,512 << 20,2097152)
            title=_mapped_title(reader,process,run_directory,jobdir,game_executable)
            owned_image=Path(receipt['identity']['image']).resolve()
            modules=[(base,size)for base,size,path in process.modules()if Path(path).resolve()==owned_image]
            if len(modules)!=1:raise ValueError('Preparation runtime module identity is not unique')
            runtime_module=modules[0]
            check_profiles(reader,title,runtime_module);_check_layout(reader,title)
            if emit:emit('LARP_PROGRESS Catalogs: waiting for installed metadata registration.',flush=True)
            while True:
                try:
                    pedtype_policy=dict(collect_policy(reader,title), title_sha256=live.TITLE_SHA256)
                    items=collect_items(reader,title,timeout=min(30,max(.1,deadline-time.monotonic())),byte_limit=128 << 20,call_limit=524288)
                    if not items.get('counts',{}).get('appearance_definitions'):
                        raise MetadataNotReady('Appearance definitions are not registered during this preload hold')
                    # Item discovery can span registration updates. Capture the
                    # leaf generation immediately before consuming it, rather
                    # than keeping an index captured before that slow scan.
                    root,quiet_header=wait_leaf_registry_quiet(reader,title+live.LEAF_ROOT,deadline=deadline,emit=emit)
                    bucket=live.Bucket(reader,live.u64(root),88)
                    if bucket.header!=quiet_header:raise ValueError('Bucket changed during snapshot; discard graph')
                    if bucket.groups is None or not bucket.records:
                        raise MetadataNotReady('Leaf metadata buckets are not registered during this preload hold')
                    leaves=collect_leaves(reader,bucket,pedtype_policy=pedtype_policy,
                        unavailable_qualifier_error=live.Refusal,**leaf_options)
                    if not leaves: raise MetadataNotReady('Leaf metadata registry is empty during preload hold')
                    if reader.read(title+live.LEAF_ROOT,8)!=root: raise ValueError('Leaf metadata generation changed')
                    break
                except (MetadataNotReady, PolicyNotReady):
                    if time.monotonic()+.5>=deadline: raise
                    process.verify();time.sleep(.5)
            # Slow normal loading/selection is registration time, not permission to
            # consume the short immutable snapshot deadline before data exists.
            deadline=min(overall_deadline,time.monotonic()+timeout)
            if emit:emit(f'LARP_PROGRESS Catalogs: {len(leaves):,} appearance definitions and {items["counts"]["label_definitions"]:,} item labels registered.',flush=True)
            controls=collect_text_controls(reader,title)
            for name,rva,_,length,digest in list(WEAPON_GROUP_SPANS)+original_spans(game_executable,bindings={},extras=[('weapon-registry',0x81790,285)]):
                if hashlib.sha256(reader.read(title+rva,length)).hexdigest()!=digest:
                    raise ValueError('Mapped weapon metadata accessors differ from the qualified title')
            keys=registered_weapons(reader,title);groups=registered_weapon_groups(reader,title,keys)
            label_keys,label_scope=primary_label_keys(reader,title,set(keys))
            anchors={int(row['key'],0):row['text']for row in controls.get('controls',[])if len(row['text'].encode('utf-8'))<=120}
            anchors=dict(list(anchors.items())[:8])
            wardrobe_names=collect_wardrobe_display_names(reader,title,dict(items,title_sha256=live.TITLE_SHA256),
                locale,runtime_module=runtime_module,anchors=anchors)
            names=collect_weapon_display_names(reader,title,set(keys),locale,runtime_module=runtime_module,anchors=anchors)
            display_names=weapon_display_snapshot(names,set(keys),locale=locale,title_sha256=live.TITLE_SHA256)
            weapon_report=dict(schema='ProjectMandy.RegisteredWeapons',version=1,complete=True,read_only=True,no_native_calls=True,
                title_sha256=live.TITLE_SHA256,display_names=display_names,items=[dict(row,primary_label_key=f'0x{label_keys[int(row["key"],0)]:08x}')for row in groups],label_scope=label_scope)
            feature_vehicle_registry.validate_profile(reader,title)
            census=stable_vehicle_census(lambda:live.BudgetReader(read,128 << 20,524288),title,emit=emit)
            vehicle_report=dict(schema='ProjectMandy.RegisteredVehicles',version=1,registered_complete=True,
                resident_only=True,installation_complete=False,read_only=True,no_native_calls=True,
                title_sha256=live.TITLE_SHA256,items=[dict(model_key=row['key'],stored_key=row['stored_key'],model_type=row['model_type'])for row in census['rows']],
                statistics=census['statistics'])
            if emit:emit(f'LARP_PROGRESS Catalogs: {len(groups):,} weapons and {len(vehicle_report["items"]):,} resident vehicle models inspected; resolving names and categories.',flush=True)
            from ped_model_metadata import collect as collect_ped_models
            ped_models=collect_ped_models(reader,title)
            if collect_policy(reader,title) != {key:value for key,value in pedtype_policy.items() if key != 'title_sha256'}:
                raise ValueError('Pedtype policy changed before static publication')
            check_profiles(reader,title,runtime_module);_check_layout(reader,title);process.verify()
            if identity(receipt['pid']) != receipt['identity']: raise ValueError('Preparation identity changed before static publication')
            return items,leaves,controls,weapon_report,vehicle_report,ped_models,pedtype_policy,wardrobe_names
        items,leaves,controls,weapon_report,vehicle_report,ped_models,pedtype_policy,wardrobe_names = retry_generation_snapshot(
            snapshot_attempt,deadline=overall_deadline,emit=emit)
        item_path=jobdir/'item-definitions.private.json';leaf_path=jobdir/'registered-leaves.private.json'
        write_json(item_path,dict(items,title_sha256=live.TITLE_SHA256))
        write_json(leaf_path,registered_leaf_snapshot(leaves,live.TITLE_SHA256))
        text_path=jobdir/'text-controls.private.json';write_json(text_path,dict(controls,title_sha256=live.TITLE_SHA256))
        weapon_path=jobdir/'registered-weapons.private.json';write_json(weapon_path,weapon_report)
        vehicle_path=jobdir/'registered-vehicles.private.json';write_json(vehicle_path,vehicle_report)
        model_path=jobdir/'registered-ped-models.private.json';write_json(model_path,ped_models)
        policy_path=jobdir/'pedtype-policy.private.json';write_json(policy_path,pedtype_policy)
        wardrobe_names_path=jobdir/'wardrobe-display-names.private.json';write_json(wardrobe_names_path,wardrobe_names)
        write_json(jobdir/'ack.json',dict(ack,state='exported'))
        return dict(state='exported',item_definitions=str(item_path),registered_leaves=str(leaf_path),
            pedtype_policy=str(policy_path),text_controls=str(text_path),registered_weapons=str(weapon_path),registered_vehicles=str(vehicle_path),registered_ped_models=str(model_path),
            wardrobe_display_names=str(wardrobe_names_path),
            title_sha256=live.TITLE_SHA256)
    except BaseException as error:
        write_json(jobdir/'failure.private.json',dict(state='failed',reason=str(error),read_only=True))
        write_json(jobdir/'ack.json',dict(ack,state='failed'))
        raise
    finally:
        if process is not None:process.close()
