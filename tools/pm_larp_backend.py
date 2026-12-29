"""Pinned LARP release profile adapter. No renderer flags migrate from Mandy.

prepare copies stock package data and a filtered external shader pack to a NEW
private stage; it never copies/mutates the baseline cache. plan is read-only.
run is the explicit process-start entry point used by a supervising launcher.
"""
from __future__ import annotations
import argparse, configparser, datetime, hashlib, json, os, re, shutil, subprocess, threading, time, sys, uuid
from pathlib import Path
from pm_runtime import active_titles, identity, private_path, private_output, read_json, sha256, write_json
from pm_larp_addon import addon_environment,stage_prepared_metadata
from pm_addon_qualification import start as start_addon_qualification
from larp_release_registry import get_release,profile_release,capabilities as release_capabilities
import larp_release_registry as release_registry
import larp_launch_settings as launch_settings
import catalog_preparation
from portable_launch import resolve_shader_policy,shader_policy_warnings,SHADER_POLICIES

BACKEND='larp-v1.1.6'
# Mirrors the runtime's bounded cold export and indexing window.
CATALOG_PREPARATION_SECONDS = 1200
REVISION='c048b3a54c9539a79e781dd6c46a09a08603256f'
RELEASE_SHA='ac64bea2f372cd341448e34cf246c9b3773b736fe71b84edc25bdbb9a5673d12'
PREFIXES=('VICTORY_','VIC_','PROJECTMANDY_','PROJECT_MANDY_','LARP_','DARNER_','SHVI_')
BAD_SHADOW='191ecaed66eea3b1.compute.dxil'
VODKA_MARKER=b'VODKA-BUILD-ID:'
CAPABILITIES={
    'offline_warm_cli':False,'native_startup_preload':True,
    'native_preload_contract':'LARP_PRELOAD=1 on normal run; recorded creations only; hold empty3s then writer flush sleep10s; exit marker is not an all-file durability proof',
    'native_auto_start':False,'projectmandy_skip_start':'optional integrated PROJECTMANDY_SKIP_START_V1 extension; play only',
    'startup_barrier':'stock input hold plus render-phase pipeline wait',
    'sdk_generated_fps_log_counter':False,
}


def preload_flush_budget(profile,reviewed):
    value=profile.get('preload_flush_seconds',600 if reviewed.reports_writer_backlog else reviewed.preload_flush_seconds)
    if type(value)is not int or not 1<=value<=3600:raise ValueError('preload_flush_seconds must be an integer from1 to3600 seconds')
    if 'preload_flush_seconds'in profile and not reviewed.reports_writer_backlog:
        raise ValueError('This stock release does not expose a qualified preload writer-flush budget')
    return value


def planned_capabilities(profile,reviewed):
    result=release_capabilities(reviewed);seconds=preload_flush_budget(profile,reviewed)
    result['preload_flush_seconds']=seconds
    if reviewed.reports_writer_backlog:
        result['native_preload_contract']=f'recorded creations; input hold empty3s; writer queue drains with at least1s observation, maximum{seconds}s; reported backlog must be0'
    return result

def clean_environment(inherited):
    return {k:v for k,v in inherited.items() if not k.upper().startswith(PREFIXES)}

def diagnostic_input_script(profile,mode,explicit):
    """Private declarative native PAD replay, never inherited renderer flags."""
    if 'diagnostic_input_script' not in profile:return None
    if mode!='play':raise ValueError('Diagnostic input script is play-only')
    if explicit.get('PROJECTMANDY_PUBLIC_RELEASE')=='1':raise ValueError('Public releases cannot use a diagnostic input script')
    if explicit.get('PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE')!='1':raise ValueError('Diagnostic input script requires the explicit diagnostic action lease')
    value=profile['diagnostic_input_script']
    if not isinstance(value,dict) or set(value)!={'path','sha256'}:raise ValueError('Diagnostic input script requires exact path and sha256 fields')
    name=value['path'];expected=value['sha256']
    if not isinstance(name,str) or not name or '\0' in name or not Path(name).is_absolute():raise ValueError('Diagnostic input script path must be explicit and absolute')
    if not isinstance(expected,str) or not re.fullmatch(r'[0-9a-f]{64}',expected):raise ValueError('Diagnostic input script SHA must be lowercase sha256')
    path=private_path(name)
    if not path.is_file():raise ValueError('Diagnostic input script is missing or is not a file')
    with path.open('rb') as source:raw=source.read(65537)
    if not raw or len(raw)>65536:raise ValueError('Diagnostic input script must be nonempty and at most64KiB')
    try:text=raw.decode('utf-8-sig')
    except UnicodeDecodeError as error:raise ValueError('Diagnostic input script must be UTF-8 text')from error
    if '\0' in text:raise ValueError('Diagnostic input script contains a NUL')
    digest=hashlib.sha256(raw).hexdigest()
    if digest!=expected:raise ValueError('Diagnostic input script SHA changed')
    return {'path':str(path),'sha256':digest,'bytes':len(raw),'timing':'native runtime input-release clock; script grammar validated by runtime','scope':'private diagnostic native PAD replay; no OS input or physical foreground-guard changes'}

def diagnostic_live_input(profile,mode,explicit):
    """Private append-only native PAD channel for a local agent; same guards as the replay script."""
    if 'diagnostic_live_input' not in profile:return None
    if mode!='play':raise ValueError('Diagnostic live input is play-only')
    if explicit.get('PROJECTMANDY_PUBLIC_RELEASE')=='1':raise ValueError('Public releases cannot use diagnostic live input')
    if explicit.get('PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE')!='1':raise ValueError('Diagnostic live input requires the explicit diagnostic action lease')
    value=profile['diagnostic_live_input']
    if not isinstance(value,dict) or set(value)!={'path'}:raise ValueError('Diagnostic live input requires exactly a path field')
    name=value['path']
    if not isinstance(name,str) or not name or '\0' in name or not Path(name).is_absolute():raise ValueError('Diagnostic live input path must be explicit and absolute')
    path=private_path(name)
    if path.exists() and not path.is_file():raise ValueError('Diagnostic live input path is not a file')
    return {'path':str(path),'grammar':'runtime live steps: now|+<seconds>s then press/down/up/stick/trigger','scope':'private diagnostic native PAD on slot 0; no OS input or foreground changes'}

def inventory(root):
    return [{'path':p.relative_to(root).as_posix(),'bytes':p.stat().st_size,'sha256':sha256(p)}
            for p in sorted(root.rglob('*')) if p.is_file()]

def assert_inventory(root, files):
    if {p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file()}!={e['path'] for e in files}:
        raise ValueError('Shader pack file set changed')
    for entry in files:
        path=(root/entry['path']).resolve()
        if root.resolve() not in path.parents or not path.is_file() or sha256(path)!=entry['sha256']:
            raise ValueError('Payload identity changed: '+str(path))

def disjoint_output(output,protected):
    output=Path(output).resolve();protected=Path(protected).resolve()
    if output==protected or output in protected.parents or protected in output.parents:
        raise ValueError('Writable path overlaps preserved baseline: '+str(output))

def validate_stock_settings(data):
    """Reject saved F10 overrides that would invalidate the stock comparison."""
    allowed={'resolution':{'default','3840x2160'},'upscaler':{'default','dlss'},
             'upscaler_mode':{'default','performance'},'frame_generation':{'default','off'},
             'first_person':{'default','off'}}
    found=[]
    for path in sorted(data.glob('*/settings.ini')):
        ini=configparser.ConfigParser(interpolation=None);ini.read(path,encoding='utf-8-sig')
        for section in ini.sections():
            for key,value in ini[section].items():
                value=value.strip().lower()
                if value!='default' and not(section=='picture' and key in allowed and value in allowed[key]):
                    raise ValueError(f'Stock comparison settings required: {path} [{section}] {key}={value}')
        found.append({'path':path.relative_to(data).as_posix(),'sha256':sha256(path)})
    return found

def saved_settings(data,profile):
    policy=profile.get('settings_policy','stock')
    if policy=='stock':return validate_stock_settings(data)
    if policy!='user':raise ValueError('Unknown settings policy')
    # LARP validates its own menu values. Preserve settings edited in F10;
    # the stock-comparison allowlist is not a general user-settings policy.
    files=sorted(data.glob('*/settings.ini'))
    if len(files)>128:raise ValueError('Too many settings files')
    rows=[]
    for path in files:
        if path.stat().st_size>1024*1024:raise ValueError('Settings file exceeds size limit')
        rows.append({'path':path.relative_to(data).as_posix(),'sha256':sha256(path)})
    return rows

def vodka_engine(executable):
    """VODKA-based engines embed their build identity (`VODKA_BUILD_ID`)."""
    return VODKA_MARKER in Path(executable).read_bytes()

def prepare(*,package,executable,executable_sha,game,cache,baseline_cache,stage,auto_start=False,release='v1.1.6',release_archive=None,shader_policy='replacement-pack',shader_pack=None):
    policy=resolve_shader_policy({'shader_policy':shader_policy})
    use_pack=policy=='replacement-pack'
    reviewed=get_release(release)
    # Preserve the original v116 public constant for existing callers/tests.
    expected_sha=RELEASE_SHA if reviewed.name=='v1.1.6' else reviewed.executable_sha256
    package=Path(package).resolve();executable=Path(executable).resolve();game=Path(game).resolve()
    cache=private_path(cache);baseline_cache=Path(baseline_cache).resolve();stage=private_path(stage)
    if cache==baseline_cache or baseline_cache in cache.parents or cache in baseline_cache.parents:
        raise ValueError('Candidate cache must be separate from the preserved baseline cache')
    for writable in (cache,stage):
        for protected in (package,baseline_cache):disjoint_output(writable,protected)
    if stage.exists():raise ValueError('A new empty private stage is required')
    if not (game/'game_scarlett_master.exe').is_file():raise ValueError('Game executable absent')
    if not executable.is_file() or sha256(executable)!=executable_sha:raise ValueError('Engine executable SHA mismatch')
    original=package/'bin/larp.exe'
    if not original.is_file() or sha256(original)!=expected_sha:
        raise ValueError('Expected exact original '+reviewed.name+' release executable')
    archive_verified=False
    verified_archive_sha=None
    if release_archive is not None:
        verified_archive_sha=sha256(Path(release_archive))
        if verified_archive_sha not in (reviewed.archive_sha256,reviewed.update_archive_sha256):
            raise ValueError('Release archive SHA does not match reviewed package')
        archive_verified=True
    # A VODKA-based engine reads VODKA's replacement contract (promotion sidecars,
    # nvidia-od variant); a stock LARP release pack does not match it.
    vodka=vodka_engine(executable)
    if vodka and use_pack and shader_pack is None:
        raise ValueError('A VODKA-based engine needs the replacement pack of its own build (--shader-pack); the stock release pack does not match')
    source_data=package/'data';source_pack=Path(shader_pack).resolve() if shader_pack is not None else package/'bin/shader-replace'
    if shader_pack is not None:
        if not use_pack:raise ValueError('--shader-pack applies only to the replacement-pack policy')
        for protected in (stage,cache):disjoint_output(protected,source_pack)
    if use_pack and not source_pack.is_dir():raise ValueError('External shader pack required')
    if source_data.exists() and not source_data.is_dir():raise ValueError('Release data path is not a directory')
    bundled_data=source_data.is_dir()
    if use_pack and vodka:
        for name in (BAD_SHADOW,'nvidia-od/'+BAD_SHADOW):
            if not (source_pack/name).is_file():raise ValueError('VODKA replacement pack is incomplete: '+name)
    elif use_pack and reviewed.complete_nvidia_shadow_pack:
        for name in (BAD_SHADOW,'heap-2097152/'+BAD_SHADOW,
                     'nvidia-od/'+BAD_SHADOW,'nvidia-od/heap-2097152/'+BAD_SHADOW):
            if not (source_pack/name).is_file():raise ValueError(reviewed.name+' requires the complete NVIDIA shadow pack, including Blackwell -Od sidecars: '+name)
    validate_stock_settings(source_data)
    for dependency in ('dlss','fsr'):
        if not (package/'bin'/dependency).is_dir():raise ValueError('Missing release dependency folder: '+dependency)
    stage.mkdir(parents=True)
    if bundled_data:shutil.copytree(source_data,stage/'data')
    else:(stage/'data').mkdir()
    retained=[];omitted=[]
    for src in sorted(source_pack.rglob('*')) if use_pack else []:
        if not src.is_file():continue
        relative=src.relative_to(source_pack)
        if '.vodka-build' in relative.parts:continue
        if not vodka and not reviewed.complete_nvidia_shadow_pack and relative.as_posix() in (BAD_SHADOW,'heap-2097152/'+BAD_SHADOW):
            omitted.append({'path':relative.as_posix(),'sha256':sha256(src),'reason':'PR452 NVIDIA616.x compiler OOM: use original translation'})
            continue
        dst=stage/'shader-replace'/relative;dst.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(src,dst)
        retained.append({'path':relative.as_posix(),'sha256':sha256(dst),'bytes':dst.stat().st_size})
    if use_pack and not retained:raise ValueError('No external replacement files retained')
    profile={
        'version':1,'release':reviewed.name,'backend':reviewed.backend,'source_revision':reviewed.revision,
        'engine':{'path':str(executable),'sha256':executable_sha},
        'original_release':{'path':str(original),'sha256':expected_sha},
        'release_archive':{'expected_sha256':reviewed.archive_sha256,'verified':archive_verified,'verified_archive_sha256':verified_archive_sha},
        'package':str(package),'game':str(game),'cache':str(cache),'baseline_cache':str(baseline_cache),
        'data':str(stage/'data'),'shader_policy':policy,'shader_pack':str(stage/'shader-replace') if use_pack else None,
        'engine_base':'vodka' if vodka else 'larp','shader_pack_source':str(source_pack) if use_pack else None,
        'shader_files':retained,'omitted_shadow_files':omitted,
        'initial_data_files':inventory(stage/'data'),'settings':validate_stock_settings(stage/'data'),
        'save_provenance':('Full original stock LARP data copy, including its accepted setup and saves. No legacy Mandy save overlay performed.'
            if bundled_data else 'Release contains no user data; an empty private data directory was prepared. No bundled save or private checkpoint is required.'),
        'effective_intent':{'console':'series-x','output':'3840x2160 stock default','upscaler':'DLSS on NVIDIA when ready','upscaler_scale':0.5,'frame_generation':'off stock default','ray_tracing':'stock automatic, unmodified'},
        'capabilities':planned_capabilities({},reviewed),
        'auto_start':bool(auto_start),
        'native_extension_requirement':'PROJECTMANDY_SKIP_START_V1 required when auto_start is true; stock v1.1.6 does not implement it',
    }
    path=stage/'larp-profile.private.json';write_json(path,profile)
    return path,profile

def plan(profile,mode='play',inherited=None,*,catalog_pending=False):
    if mode not in ('play','preload','metadata'):raise ValueError('Unsupported mode')
    if mode=='metadata' and (not profile.get('_metadata_preparation') or not isinstance(profile.get('projectmandy_addon'),dict) or profile['projectmandy_addon'].get('enabled')is not False):
        raise ValueError('Metadata bootstrap requires an explicit preparation job and disabled addons')
    if profile.get('version')!=1:
        raise ValueError('Unsupported backend/profile identity')
    reviewed=profile_release(profile)
    flush_budget=preload_flush_budget(profile,reviewed)
    expected_sha=RELEASE_SHA if reviewed.name=='v1.1.6' else reviewed.executable_sha256
    original=profile.get('original_release',{})
    if original.get('sha256')!=expected_sha or sha256(Path(original['path']))!=expected_sha:
        raise ValueError('Original release identity changed or mismatched')
    exe=Path(profile['engine']['path']).resolve()
    if sha256(exe)!=profile['engine']['sha256']:raise ValueError('Engine SHA changed')
    package=Path(profile['package']).resolve();cache=private_path(profile['cache']);data=private_path(profile['data'])
    policy=resolve_shader_policy(profile)
    baseline=Path(profile['baseline_cache']).resolve();pack=private_path(profile['shader_pack']) if policy=='replacement-pack' else None
    for writable in (cache,data)+((pack,) if pack else ()):
        for protected in (package,baseline):disjoint_output(writable,protected)
    if cache==baseline or baseline in cache.parents or cache in baseline.parents:raise ValueError('Baseline cache is read-only')
    if pack:assert_inventory(pack,profile['shader_files'])
    # A user may edit settings in F10 after launch. Recheck before a comparison.
    settings=saved_settings(data,profile)
    selected=launch_settings.validate(profile.get('launcher_settings',{}))
    env=clean_environment(os.environ if inherited is None else inherited)
    explicit={'LARP_CACHE_DIR':str(cache),'LARP_DATA_DIR':str(data),'LARP_FRAME_RATE':'60',
              'LARP_DLSS_PATH':str(package/'bin/dlss'),'LARP_FSR_PATH':str(package/'bin/fsr'),
              'LARP_DS_TRIGGERS':'1','LARP_PROMPTS':'auto',
              'LARP_SHADER_REPLACE':str(pack) if pack else '0','LARP_LOG':'info','LARP_NO_MODS':'1',
              'LARP_WEATHER_FIX':'1'}
    if policy=='translated-only':
        # Continued otherwise seeds bindings.ini beside the executable, breaking
        # public package verification on the next launch. Use its per-user fallback.
        explicit['LARP_MNK_BINDINGS']=str(data/'larp'/'bindings.ini')
    if profile.get('settings_policy')=='user':
        # "Keep saved" must not silently restore the comparison's forced
        # 60-fps cap, prompt style or controller-trigger choice.
        for key in ('LARP_FRAME_RATE','LARP_PROMPTS','LARP_DS_TRIGGERS'):explicit.pop(key,None)
    explicit.update(launch_settings.environment(selected))
    startup=profile.get('pipeline_startup','recorded')
    if startup not in ('recorded','selective'):
        raise ValueError('Unknown pipeline startup policy')
    # Continued queues compute and prior draws at creation in selective mode.
    # The ordinary compiler drain and the catalog handoff still gate input.
    if (startup=='selective' and mode=='play' and not profile.get('_persistent_preload')
            and not profile.get('_full_preload')):
        explicit['LARP_LAZY_PIPELINES']='1'
    persistent=profile.get('_persistent_preparation') is True
    continuing_preload=profile.get('_persistent_preload') is True
    if persistent or continuing_preload:
        image=exe.read_bytes()
        required=b'PROJECTMANDY_PREPARE_CONTINUE' if persistent else b'PROJECTMANDY_PRELOAD_CONTINUE'
        if required not in image:raise ValueError('Update ProjectMandy runtime: single-process preparation is not supported by this executable')
    if mode=='play' and profile.get('display_catalog'):
        from shipped_catalog import GENERATION
        if (profile['display_catalog']!=GENERATION or persistent or profile.get('_metadata_preparation') is not None
                or profile.get('_catalog_preparation') is not None):
            raise ValueError('Portable catalog version or launch mode differs. Reopen the launcher.')
        block=profile.get('projectmandy_addon') or {}
        if block.get('enabled') and block.get('environment',{}).get('PROJECTMANDY_CATALOG_MODE')!='prepared':
            raise ValueError('Portable trainer is missing its staged catalog')
        explicit['PROJECTMANDY_SKIP_START']='1'
    if mode=='preload' or continuing_preload:
        explicit['LARP_PRELOAD']='1'
        if reviewed.reports_writer_backlog:explicit['LARP_PRELOAD_FLUSH_S']=str(flush_budget)
        if continuing_preload:explicit['PROJECTMANDY_PRELOAD_CONTINUE']='1'
    elif not profile.get('_single_process') and (profile.get('auto_start') is True or mode=='metadata'):explicit['PROJECTMANDY_SKIP_START']='1'
    metadata=profile.get('_metadata_preparation')
    if metadata is not None:
        if mode not in ('preload','metadata') and not (mode=='play' and persistent):raise ValueError('Metadata preparation is only permitted in noninteractive preload or explicit persistent bootstrap')
        if not isinstance(metadata,dict) or set(metadata)!={'directory','nonce'} or not re.fullmatch('[0-9a-f]{32}',str(metadata.get('nonce'))):
            raise ValueError('Invalid metadata preparation job')
        directory=private_output(metadata['directory'])
        if not directory.is_dir():raise ValueError('Metadata preparation directory must already exist')
        for protected in (package,baseline,cache)+((pack,) if pack else ()):disjoint_output(directory,protected)
        if directory==data or data in directory.parents:raise ValueError('Metadata files must not be written into saved-game data')
        explicit.update(PROJECTMANDY_METADATA_PREPARE_DIR=str(directory),PROJECTMANDY_METADATA_PREPARE_NONCE=metadata['nonce'])
        if persistent:
            explicit.update(PROJECTMANDY_PREPARE_CONTINUE='1',PROJECTMANDY_METADATA_BOOTSTRAP='1')
            if profile.get('_catalog_only')is True:
                if b'PROJECTMANDY_CATALOG_ONLY'not in exe.read_bytes():raise ValueError('Update ProjectMandy runtime: install-only catalog handoff is unsupported')
                explicit['PROJECTMANDY_CATALOG_ONLY']='1'
        if mode=='metadata':
            # These are our own runtime's implementation markers, not game
            # contents. An older host must never interpret this as normal play.
            image=exe.read_bytes()
            if b'PROJECTMANDY_METADATA_BOOTSTRAP'not in image or b'metadata bootstrap: exported, leaving'not in image:
                raise ValueError('This runtime does not support protected metadata bootstrap; update the ProjectMandy runtime')
            explicit['PROJECTMANDY_METADATA_BOOTSTRAP']='1'
    if 'skin_trace' in profile and type(profile['skin_trace']) is not bool:raise ValueError('Skin trace must be boolean')
    if mode=='play' and profile.get('skin_trace') is True:explicit['PROJECTMANDY_SKIN_TRACE']='1'
    if 'root_write_effects' in profile:
        if type(profile['root_write_effects'])is not bool:raise ValueError('Root-write effects switch must be boolean')
        explicit['PROJECTMANDY_ROOT_WRITE_EFFECTS']='1' if profile['root_write_effects'] else '0'
    if 'native_ui_trace' in profile:
        if type(profile['native_ui_trace']) is not bool:raise ValueError('Native UI trace must be boolean')
        if mode=='play':explicit['PROJECTMANDY_NATIVE_UI_TRACE']='1' if profile['native_ui_trace'] else '0'
    if 'native_submenu_prototype' in profile:
        if type(profile['native_submenu_prototype']) is not bool:raise ValueError('Native submenu prototype must be boolean')
        if mode=='play':explicit['PROJECTMANDY_NATIVE_SUBMENU_PROTOTYPE']='1' if profile['native_submenu_prototype'] else '0'
    if 'preload_pipeline_diagnostics' in profile:
        if type(profile['preload_pipeline_diagnostics']) is not bool:raise ValueError('Preload pipeline diagnostics must be boolean')
        if mode=='preload' and profile['preload_pipeline_diagnostics']:
            explicit['LARP_LOG']='info,larp_gpu::pipeline=debug'
    addon_env,addon_receipt=addon_environment(profile,mode,catalog_pending=catalog_pending)
    explicit.update(addon_env)
    capture=None
    if mode=='play' and profile.get('capture_directory') is not None:
        value=profile['capture_directory']
        if not isinstance(value,str) or '\0' in value or not Path(value).is_absolute():raise ValueError('Capture directory must be an explicit absolute private path')
        capture=private_output(value)
        if capture.exists() and not capture.is_dir():raise ValueError('Capture output is not a directory')
        for protected in (package,baseline,data,cache)+((pack,) if pack else ()):disjoint_output(capture,protected)
        explicit['LARP_CAPTURE']=str(capture)
    replay=diagnostic_input_script(profile,mode,explicit)
    if replay:
        explicit['LARP_INPUT_SCRIPT']=replay['path']
        explicit['LARP_LOG']+=',larp_hle::modules::gameinput::script=debug'
    live=diagnostic_live_input(profile,mode,explicit)
    if live:
        explicit['LARP_INPUT_LIVE']=live['path']
        if 'gameinput::script' not in explicit['LARP_LOG']:explicit['LARP_LOG']+=',larp_hle::modules::gameinput::script=debug'
    env.update(explicit)
    game=Path(profile['game'])/'game_scarlett_master.exe'
    if not game.is_file():raise ValueError('Game executable absent')
    argv=[str(exe),'run',str(game),'--execute']
    argv.extend(launch_settings.arguments(selected))
    argv.extend(['--','-skipToIIS'])
    warnings=shader_policy_warnings(policy)
    binding_preparation=profile.get('native_binding_preparation')
    if isinstance(binding_preparation,dict) and binding_preparation.get('coverage')=='reviewed-source-contract-subset':
        warnings.append('Locally generated native bindings are a partial reviewed subset; unsupported trainer/appearance actions remain unavailable.')
    return {'version':1,'backend':reviewed.backend,'release':reviewed.name,'mode':mode,
            'argv':argv,'launcher_settings':selected,
            'cwd':str(package),'env':env,'explicit_env':explicit,'settings':settings,
            'diagnostic_input_script':replay,'diagnostic_live_input':live,
            'capabilities':planned_capabilities(profile,reviewed),'engine':profile['engine'],
            'native_extension_required':profile.get('auto_start') is True and mode=='play',
            'addon':addon_receipt,'persistent_preparation':persistent,'persistent_preload':continuing_preload,
            'capture':{'enabled':True,'directory':str(capture),'performance_qualification':'diagnostic interval; do not compare against uncaptured FPS'} if capture else {'enabled':False},
            'cache':str(cache),'data':str(data),'shader_policy':policy,'shader_pack':str(pack) if pack else None,'warnings':warnings}

def progress(text,release='v1.1.6'):
    reviewed=get_release(release)
    text=re.sub(r'\x1b\[[0-9;]*m','',text[-2*1024*1024:])
    matches=list(re.finditer(r'([0-9.]+) fps, ([0-9.]+) ms/frame.*?([0-9.,]+) draws/frame;.*?\(([0-9,]+) being made\)',text))
    last=matches[-1] if matches else None
    released=text.rfind('every queued one is made, the title gets its input')
    pending=int(last[4].replace(',','')) if last else None
    if released>=0 and (last is None or released>=last.end()):pending=0
    backlog=list(re.finditer(r'blobs_not_written\s*=\s*(\d+)',text))
    result={'version':1,'backend':reviewed.backend,'native_fps':float(last[1]) if last else None,
            'frame_ms':float(last[2]) if last else None,'draws_per_frame':float(last[3].replace(',','')) if last else None,
            'pending_psos_at_last_sample':pending,
            'sdk_generated_fps':None,
            'startup_input_hold_released':released>=0,
            'compilation_finished':released>=0 and pending==0,
            'preload_exit_marker':'pipelines: preload done, leaving' in text,
            'blobs_not_written':int(backlog[-1][1]) if backlog else None,
            'durable_cache_qualification':'not established by startup marker or writer queue report',
            'native_auto_start':False,
            'native_auto_start_scope':'stock capability only; an optional integrated extension is requested by the private profile'}
    result['state']='preload-exit-marker' if result['preload_exit_marker'] else ('startup-hold-released' if result['startup_input_hold_released'] else 'startup-or-compiling')
    return result


def preload_message(state):
    if state.get('compilation_finished'):return 'Finalizing pipeline cache on disk'
    pending=state.get('pending_psos_at_last_sample')
    return f'Preparing pipelines · {pending:,} remaining'if pending is not None else None

def preparation_stage(emit,stage,state,message,**counts):
    value=dict(stage=stage,state=state,message=message)
    for key in ('completed','total'):
        if key in counts and type(counts[key])is int and counts[key]>=0:value[key]=counts[key]
    emit('LARP_STAGE '+json.dumps(value,separators=(',',':')),flush=True)


def catalog_completion_message(prepared):
    """Preparation completion is not evidence that every menu has choices."""
    if not isinstance(prepared,dict):return 'No addon catalogs requested'
    counts=prepared.get('browser_counts')
    if isinstance(counts,dict) and all(type(counts.get(key))is int and counts[key]>=0
                                      for key in ('wardrobe','weapons','vehicles','models')):
        labels=(('wardrobe','clothing'),('weapons','weapons'),('vehicles','vehicles'),('models','models'))
        summary=', '.join(f'{counts[key]:,} {label}' for key,label in labels)
        missing=[label for key,label in labels if not counts[key]]
        suffix='; unavailable: '+', '.join(missing) if missing else '; current-player checks still required'
        return ('Partial catalogs: ' if prepared.get('trainer_ready')is not True or missing else 'Catalog choices: ')+summary+suffix
    if prepared.get('mode')=='legacy':return 'Diagnostic metadata prepared; installation coverage not qualified'
    if prepared.get('trainer_ready')is not True:return 'Partial metadata prepared; usable menu counts not established. See preparation report'
    return 'Metadata validated; usable menu counts not established'


def wait_preload(child,receipt,run,emit=print,sleeper=time.sleep):
    """Observe the exact child and its native flush marker, without resending."""
    shown=None
    while child.poll()is None:
        state=progress(log_tail(run/'stdout.log')+'\n'+log_tail(run/'stderr.log'),receipt['release'])
        message=preload_message(state)
        if message is not None and message!=shown:
            preparation_stage(emit,'pipelines','running',message);shown=message
        sleeper(1)
    state=progress(log_tail(run/'stdout.log')+'\n'+log_tail(run/'stderr.log'),receipt['release'])
    if child.poll()!=0 or not state['preload_exit_marker'] or state.get('blobs_not_written')!=0:
        raise RuntimeError('Pipeline preparation did not finish with a clean native writer flush; see '+str(run))
    return state


def prepare_metadata_runtime(profile,jobdir,nonce,*,pipeline_ready=False,emit=print):
    """Own one noninteractive title solely for a bounded static metadata export."""
    from metadata_preparation import read_only_prepare
    jobdir=private_output(jobdir)
    if active_titles():raise ValueError('A game is alive; preparation cannot start another title')
    data=jobdir/'runtime-data'
    shutil.copytree(Path(profile['data']),data)
    selected=dict(profile,data=str(data),auto_start=False,projectmandy_addon={'enabled':False})
    selected.pop('_catalog_preparation',None)
    launch_settings.apply_graphics(selected)
    if not pipeline_ready:
        preparation_stage(emit,'pipelines','running','Preparing recorded pipelines before item catalogs')
        warm=jobdir/'pipeline-preload';child,receipt=_start(selected,'preload',warm)
        try:wait_preload(child,receipt,warm,emit)
        finally:
            if child.poll()is None:
                child.terminate()
                try:child.wait(timeout=5)
                except subprocess.TimeoutExpired:child.kill();child.wait()
        preparation_stage(emit,'pipelines','ready','Pipelines ready')
    selected['_metadata_preparation']={'directory':str(jobdir),'nonce':nonce}
    run=jobdir/'preparation-runtime'
    child,receipt=_start(selected,'metadata',run)
    preparation_stage(emit,'catalogs','running','Initializing item databases · player input remains blocked')
    try:
        # Cold pipeline preparation can legitimately outlast the short metadata
        # snapshot deadline. The child starts its120s hold only after flushing
        # pipelines; do not kill a healthy cold prewarm after100s.
        deadline=time.monotonic()+7200;shown=None
        while not (jobdir/'ready.json').is_file():
            if child.poll()is not None:raise RuntimeError('Metadata preload exited before its readiness handshake')
            if time.monotonic()>=deadline:raise TimeoutError('Metadata preload exceeded its two-hour pipeline deadline; see its retained logs')
            pending=progress(log_tail(run/'stdout.log')+'\n'+log_tail(run/'stderr.log'),receipt['release'])['pending_psos_at_last_sample']
            if pending!=shown:
                print(f'LARP_PROGRESS Preparing catalogs: {pending} recorded pipelines pending before metadata export.',flush=True);shown=pending
            time.sleep(1)
        result=read_only_prepare(receipt,jobdir,nonce,Path(profile['game'])/'game_scarlett_master.exe',run_directory=run,emit=emit,locale=profile.get('catalog_locale','en-US'))
        code=child.wait(timeout=30)
        state=progress(log_tail(run/'stdout.log')+'\n'+log_tail(run/'stderr.log'),receipt['release'])
        console=log_tail(run/'stdout.log')+'\n'+log_tail(run/'stderr.log')
        if code!=0 or 'metadata bootstrap: exported, leaving'not in console or state.get('blobs_not_written')!=0:
            raise RuntimeError('Metadata bootstrap did not finish its export and writer flush cleanly; gameplay was not started')
        return result
    finally:
        if child.poll()is None:
            child.terminate()
            try:child.wait(timeout=5)
            except subprocess.TimeoutExpired:child.kill();child.wait()


class LaunchReceiptError(RuntimeError):
    """Retain the exact live child even if its on-disk receipt could not publish."""
    def __init__(self,error,process,receipt):
        super().__init__('Game started but its ownership receipt could not be published: '+str(error))
        self.process=process;self.receipt=receipt


def _start(profile,mode,run_dir):
    """Explicit root/launcher action, never used by preparation or tests."""
    if active_titles():raise ValueError('Another native title process is alive')
    # Only session() owns preparation. A low-level start must never create a
    # disposable preload/bootstrap child behind the caller's back.
    prepared=profile.get('_catalog_preparation')
    if mode=='play' and prepared is not None and (profile.get('projectmandy_addon')or{}).get('enabled'):
        profile=stage_prepared_metadata(profile,prepared)
    shipped=mode=='play' and bool(profile.get('display_catalog'))
    if shipped and (profile.get('projectmandy_addon') or {}).get('enabled'):
        from shipped_catalog import preparation
        prepared=preparation()
    deferred=profile.get('_persistent_preparation') is True
    spec=plan(profile,mode,catalog_pending=deferred);run_dir=private_path(run_dir)
    home_receipt=None
    if mode=='play' and profile.get('manage_addon_home') is True and (profile.get('projectmandy_addon')or{}).get('enabled') is True:
        from shvi_home import ensure_home
        home_receipt=ensure_home(profile['game'],profile['projectmandy_addon']['home'],profile['addon_home_state_root'],
            allow_recognized_migration=profile.get('allow_owned_home_migration')is True)
    if run_dir.exists():raise ValueError('New run directory required')
    run_dir.mkdir(parents=True);Path(spec['cache']).mkdir(parents=True,exist_ok=True)
    if spec['capture']['enabled']:Path(spec['capture']['directory']).mkdir(parents=True,exist_ok=True)
    if spec.get('diagnostic_input_script'):diagnostic_input_script(profile,mode,spec['explicit_env'])
    if spec.get('diagnostic_live_input'):
        live=Path(diagnostic_live_input(profile,mode,spec['explicit_env'])['path'])
        live.parent.mkdir(parents=True,exist_ok=True);live.touch(exist_ok=True)
    with (run_dir/'stdout.log').open('wb') as out,(run_dir/'stderr.log').open('wb') as err:
        process=subprocess.Popen(spec['argv'],cwd=spec['cwd'],env=spec['env'],stdout=out,stderr=err)
    receipt={k:v for k,v in spec.items() if k!='env'}
    receipt.update(pid=process.pid,identity=None)
    try:
        receipt.update(pid=process.pid,identity=identity(process.pid),started_utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),catalog_preparation=prepared)
        if home_receipt is not None:receipt['addon_home']=home_receipt
        write_json(run_dir/'launch.private.json',receipt)
        if deferred:
            receipt.update(qualification=None,catalog_service=None,catalog_readiness='pending')
        else:
            receipt['qualification']=start_addon_qualification(receipt)
            # The trainer reads its three display files directly. Keep fresh
            # process qualification, without a discovery or indexing service.
            receipt['catalog_service']=None if shipped else catalog_preparation.start(receipt,prepared)
        write_json(run_dir/'launch.private.json',receipt)
    except BaseException as error:
        # Preserve the exact handle through a public startup error. The caller
        # can report/reconcile this child without killing or launching another.
        if profile.get('_single_process'):
            raise LaunchReceiptError(error,process,receipt) from error
        # Explicit diagnostics still clean up only their own Popen handle.
        if process.poll() is None and not profile.get('_single_process'):
            process.terminate()
            try:process.wait(timeout=5)
            except subprocess.TimeoutExpired:process.kill();process.wait()
        raise
    return process,receipt

def run_profile(profile,mode,run_dir):
    result=session(profile,run_dir,preload_only=mode=='preload')
    return result['receipts'][-1]

def log_tail(path,limit=128*1024):
    try:
        with Path(path).open('rb') as stream:
            stream.seek(0,2);stream.seek(max(0,stream.tell()-limit));return stream.read(limit).decode('utf-8',errors='replace')
    except FileNotFoundError:return ''

def diagnostic_session(profile,run_dir,*,preload=False,preload_only=False,emit=print,starter=None,sleep=time.sleep,catalog_preparer=None):
    """One supervised frontend task; the helper remains alive through play."""
    native=starter is None
    starter=_start if native else starter
    run_dir=private_path(run_dir)
    if run_dir.exists():raise ValueError('New session directory required')
    # Validate before a child exists, without writing its source profile.
    spec=plan(profile,'preload' if preload or preload_only else 'play')
    if not preload_only and preload:plan(profile,'play')
    if native and active_titles():raise ValueError('Another native title process is alive; settings were not changed')
    changed=launch_settings.apply_graphics(profile)
    if changed:
        spec=plan(profile,'preload' if preload or preload_only else 'play')
        emit('LARP_PROGRESS Saved selected graphics choices; unrelated settings and saves retained.',flush=True)
    emit('LARP_PROGRESS '+launch_settings.description(profile.get('launcher_settings',{}))+'; selections apply to this launch. Runtime initialization still required.',flush=True)
    for warning in spec['warnings']:emit('LARP_PROGRESS '+warning,flush=True)
    if profile.get('auto_start') is True:
        emit('LARP_PROGRESS Optional integrated native auto-start extension requested by profile (not a stock LARP capability).',flush=True)
    modes=(['preload'] if preload or preload_only else [])+([] if preload_only else ['play'])
    receipts=[];catalog_done=False;pipeline_done=False;prepared=None
    def prepare_catalogs():
        nonlocal profile,catalog_done,prepared
        if catalog_done:return
        if native or catalog_preparer is not None:
            if pipeline_done or profile.get('catalog_mode')=='legacy' or (profile.get('projectmandy_addon')or{}).get('enabled')is not True:
                preparation_stage(emit,'catalogs','running','Preparing clothing, weapons and vehicle catalogs')
            def catalog_runtime_progress(line,**kwargs):
                # A direct Launch can need pipeline work inside the preparation
                # helper. Keep this nested work in the active catalog stage:
                # the frontend correctly rejects delayed earlier-stage events.
                if line.startswith('LARP_STAGE '):
                    event=json.loads(line[len('LARP_STAGE '):])
                    if event.get('stage')=='pipelines':
                        event.update(stage='catalogs',state='failed'if event.get('state')=='failed'else'running',
                                     message='Catalog runtime: '+event.get('message',''))
                        line='LARP_STAGE '+json.dumps(event,separators=(',',':'))
                emit(line,**kwargs)
            callback=lambda selected,job,nonce:prepare_metadata_runtime(selected,job,nonce,pipeline_ready=pipeline_done,emit=catalog_runtime_progress)
            try:
                profile,prepared=(catalog_preparer or catalog_preparation.prepare_profile)(profile,emit=emit,runtime_prepare=callback)
            except BaseException as error:
                preparation_stage(emit,'catalogs','failed',str(error));raise
            preparation_stage(emit,'catalogs','ready',catalog_completion_message(prepared))
        catalog_done=True
    for mode in modes:
        if mode=='play':
            prepare_catalogs()
            preparation_stage(emit,'launch','running','Launching the game')
        else:preparation_stage(emit,'pipelines','running','Preparing recorded shaders and pipelines')
        at=run_dir/mode
        process,receipt=starter(profile,mode,at);receipts.append(receipt)
        if mode=='play':preparation_stage(emit,'launch','ready','Game launched · loading continues in the game window')
        emit('LARP_PROGRESS '+('Preloading recorded LARP pipelines…' if mode=='preload' else 'LARP is running. F3/F9 performance / F4 trainer / F10 graphics and controls.'),flush=True)
        last=None;state={}
        while True:
            state=progress(log_tail(at/'stdout.log')+'\n'+log_tail(at/'stderr.log'),spec['release'])
            shown=(state['native_fps'],state['pending_psos_at_last_sample'],state['preload_exit_marker'],state['compilation_finished'])
            if shown!=last:
                pending=state['pending_psos_at_last_sample'];fps=state['native_fps']
                if mode=='preload' and state['compilation_finished']:
                    emit('LARP_PROGRESS Finalizing pipeline cache on disk',flush=True)
                    preparation_stage(emit,'pipelines','running','Finalizing pipeline cache on disk')
                elif pending is not None:
                    emit(f'LARP_PROGRESS {mode.title()}: {pending} pipelines pending'+(f'; {fps:.1f} native FPS' if fps is not None else ''),flush=True)
                    if mode=='preload':preparation_stage(emit,'pipelines','running',f'Preparing pipelines · {pending:,} remaining')
                last=shown
            code=process.poll()
            if code is not None:break
            sleep(1)
        if code!=0:
            preparation_stage(emit,'pipelines'if mode=='preload'else'launch','failed',f'The {mode} process exited {code}; see {at}')
            raise RuntimeError(f'LARP {mode} exited {code}; see {at}')
        # The final marker can be written between the last tail read and the
        # exit-code observation. Re-read after exit before deciding readiness.
        state=progress(log_tail(at/'stdout.log')+'\n'+log_tail(at/'stderr.log'),spec['release'])
        if mode=='preload' and not state['preload_exit_marker']:
            raise RuntimeError('LARP exited without its native preload completion marker; play was not started')
        if mode=='preload' and get_release(spec['release']).reports_writer_backlog and state['blobs_not_written']!=0:
            raise RuntimeError('LARP preload writer backlog was nonzero or unavailable; play was not started')
        if mode=='preload':
            pipeline_done=True;preparation_stage(emit,'pipelines','ready','Pipelines ready')
            emit('LARP_PROGRESS Native preload exited successfully; cache durability is not independently verified.',flush=True)
            prepare_catalogs()
    if not catalog_done:prepare_catalogs()
    return {'version':1,'backend':spec['backend'],'release':spec['release'],'state':'completed','receipts':receipts,
            'profile_settings':spec['settings'],'catalog_preparation':prepared,'cache_durability':'not established by startup markers'}

def session(profile,run_dir,*,preload=False,preload_only=False,emit=print,starter=None,sleep=time.sleep,catalog_preparer=None):
    """Prepare and play in one owned process; successful preparation never exits it.

    The separate diagnostic_session retains the explicit exit-after-preload
    reproducer. It is not used by the public Preload or Launch buttons.
    """
    from metadata_preparation import read_only_prepare,wait_ready,wait_prepared,continue_prepared
    import catalog_handoff as handoff
    native=starter is None;starter=_start if native else starter
    run_dir=private_path(run_dir)
    if run_dir.exists():raise ValueError('New session directory required')
    if native and active_titles():raise ValueError('Another native title process is alive; settings were not changed')
    profile=dict(profile,_single_process=True,auto_start=False,_full_preload=bool(preload or preload_only))
    spec=plan(profile,'play',catalog_pending=True)
    # Payload identity is checked now. Display readiness is explicitly deferred,
    # never substituted with an empty index or mutation qualification.
    launch_settings.apply_graphics(profile)
    emit('LARP_PROGRESS '+launch_settings.description(profile.get('launcher_settings',{}))+'; one game process for preparation and play.',flush=True)
    for warning in spec['warnings']:emit('LARP_PROGRESS '+warning,flush=True)
    owned={};prepared=None;publisher=None

    def catalog_progress(line,**kwargs):
        # Before an engine exists this is installation-file inspection. Keep
        # its reader counts, but do not advance the frontend past pipelines
        # before runtime_snapshot has even started the owned process.
        if not owned and line.startswith('LARP_STAGE '):
            event=json.loads(line[len('LARP_STAGE '):])
            if event.get('stage')=='catalogs':
                event['stage']='files'
                line='LARP_STAGE '+json.dumps(event,separators=(',',':'))
        if owned and line.startswith('LARP_STAGE '):
            event=json.loads(line[len('LARP_STAGE '):])
            if event.get('stage')=='files':
                event['stage']='catalogs';line='LARP_STAGE '+json.dumps(event,separators=(',',':'))
        if publisher is not None:publisher.observe(line)
        emit(line,**kwargs)

    def record():
        if owned.get('receipt') is not None:write_json(owned['run']/'launch.private.json',owned['receipt'])

    def start_once(selected,*,pending=False):
        if owned:raise ValueError('This launch chain already owns a game process')
        at=run_dir/'play'
        try:child,receipt=starter(selected,'play',at)
        except LaunchReceiptError as error:
            owned.update(child=error.process,receipt=error.receipt,run=at,profile=selected)
            metadata=selected.get('_metadata_preparation')
            if metadata:owned.update(job=Path(metadata['directory']),nonce=metadata['nonce'])
            raise
        owned.update(child=child,receipt=receipt,run=at,profile=selected)
        return child,receipt

    def runtime_snapshot(selected,jobdir,nonce):
        # The mapper's placeholder job is never granted process authority. The
        # launch chain already owns its one immutable rendezvous and nonce.
        if not owned or owned.get('catalog_only'):
            raise ValueError('Cached catalog validation required discovery; this install-only launch cannot export or restart')
        directory=owned['job'];nonce=owned['nonce'];receipt=owned['receipt']
        preparation_stage(catalog_progress,'catalogs','running','Preparing installed item metadata')
        # Static archive discovery has completed. Initialize only the local
        # profile required for live registration. This cannot authorize release.
        write_json(directory/'initialize.json',dict(schema='ProjectMandy.MetadataPreparation',
            version=1,pid=receipt['pid'],nonce=nonce,state='initialize'))
        result=read_only_prepare(receipt,directory,nonce,Path(profile['game'])/'game_scarlett_master.exe',
            run_directory=owned['run'],registration_timeout=CATALOG_PREPARATION_SECONDS,emit=catalog_progress,locale=profile.get('catalog_locale','en-US'),
            catalog_mode=selected.get('catalog_mode','installation'))
        wait_prepared(receipt,directory,nonce)
        publisher.update('mapping','Resolving installed item relationships')
        owned['continue_deadline']=time.monotonic()+CATALOG_PREPARATION_SECONDS
        return result

    try:
        preparation_stage(emit,'files','running','Checking launch files')
        addon_enabled=isinstance(profile.get('projectmandy_addon'),dict)and profile['projectmandy_addon'].get('enabled')is True
        # A portable starts with a complete display projection already staged.
        # Neither Launch nor Preload can enter the runtime metadata gate. The
        # game-only path likewise needs no catalog or idle service.
        if profile.get('display_catalog') or not addon_enabled:
            preparation_stage(emit,'files','ready','Portable files verified' if addon_enabled else 'Game settings verified')
            if preload or preload_only:
                profile['_persistent_preload']=True
            preparation_stage(emit,'pipelines','running','Preparing recorded pipelines')
            child,receipt=start_once(profile)
            prepared=receipt.get('catalog_preparation')
            if preload or preload_only:
                deadline=time.monotonic()+7200
                while True:
                    text=log_tail(owned['run']/'stdout.log')+'\n'+log_tail(owned['run']/'stderr.log')
                    state=progress(text,spec['release'])
                    if 'pipelines: preload done, continuing in same process'in text and state.get('blobs_not_written')==0:break
                    if child.poll()is not None:raise RuntimeError('Game exited before persistent pipeline preparation completed; no restart was attempted')
                    if time.monotonic()>=deadline:raise TimeoutError('Pipeline preparation exceeded its deadline; game was left running')
                    sleep(1)
            preparation_stage(emit,'pipelines','ready','Recorded startup in the game window')
            preparation_stage(emit,'catalogs','ready','Using bundled display tables' if addon_enabled else 'Trainer disabled')
        else:
            # Metadata bootstrap already owns the post-pipeline rendezvous;
            # combining it with the separate preload continuation is invalid.
            profile.pop('_persistent_preload',None)
            cached=handoff.cached_generation_available(profile)
            directory=private_output(run_dir/'catalog-install');directory.mkdir(parents=True)
            nonce=uuid.uuid4().hex
            block=profile['projectmandy_addon']
            profile=dict(profile,projectmandy_addon=dict(block,environment=dict(block.get('environment',{}),
                PROJECTMANDY_CATALOG_MODE=profile.get('catalog_mode','installation'),PROJECTMANDY_NATIVE_TRAINER='0')),
                _persistent_preparation=True,_catalog_only=cached,
                _metadata_preparation={'directory':str(directory),'nonce':nonce})
            preparation_stage(emit,'files','ready','Catalog identity checked; complete preparation follows pipelines in the game window')
            preparation_stage(emit,'pipelines','running','Preparing pipelines in the game window')
            child,receipt=start_once(profile,pending=True)
            receipt['persistent_preparation']=True;owned.update(job=directory,nonce=nonce,catalog_only=cached)
            publisher=handoff.ProgressPublisher(receipt,directory,nonce).start()
            publisher.update('pipelines','Preparing recorded pipelines')
            record();deadline=time.monotonic()+7200;shown=None
            while not (directory/'ready.json').is_file():
                if child.poll()is not None:raise RuntimeError('Game exited before catalog preparation readiness; no restart was attempted')
                if time.monotonic()>=deadline:raise TimeoutError('In-game pipeline preparation exceeded its two-hour deadline; game was left running')
                state=progress(log_tail(owned['run']/'stdout.log')+'\n'+log_tail(owned['run']/'stderr.log'),spec['release'])
                message=preload_message(state)
                if message and message!=shown:preparation_stage(emit,'pipelines','running',message);shown=message
                sleep(.25)
            wait_ready(receipt,directory,nonce)
            preparation_stage(emit,'pipelines','ready','Recorded pipelines prepared; the same game process continues')
            preparation_stage(catalog_progress,'catalogs','running','Validating cached catalogs'if cached else'Resolving installed catalogs')
            receipt['qualification']=start_addon_qualification(receipt);receipt['qualification_started']=True;record()
            profile,prepared=(catalog_preparer or catalog_preparation.prepare_profile)(profile,emit=catalog_progress,runtime_prepare=runtime_snapshot)
            publisher.update('staging','Installing prepared catalog files')
            profile=stage_prepared_metadata(profile,prepared)
            validated=plan(profile,'play');receipt=owned['receipt']
            if receipt.get('explicit_env')is not None and receipt['explicit_env']!=validated['explicit_env']:
                raise ValueError('Prepared profile would change the running environment; continuation refused')
            receipt['startup_addon']=receipt.get('addon')
            receipt.update(addon=validated['addon'],catalog_preparation=prepared,catalog_readiness='awaiting-native-install')
            receipt['catalog_service']=catalog_preparation.start(receipt,prepared);record()
            counts=handoff.staged_counts(profile)
            publisher.update('installing','Waiting for the in-game catalog installation',completed=0,total=sum(counts.values()))
            if owned['catalog_only']:handoff.authorize_install_only(receipt,directory,nonce)
            else:
                if 'continue_deadline'not in owned:
                    raise ValueError('Cold catalog preparation did not produce a correlated runtime export')
                if time.monotonic()>=owned['continue_deadline']:raise TimeoutError('Catalog finalization exceeded the native continuation deadline')
                continue_prepared(receipt,directory,nonce)
            receipt['preparation_state']='continued';record()
            handoff.release_staged(receipt,directory,nonce)
            publisher.update('installed','Catalogs staged; the trainer installs them as the game loads',completed=sum(counts.values()),total=sum(counts.values()))
            receipt['preparation_state']='released';record()
            home=(receipt.get('addon')or{}).get('home')
            started=handoff.LogMarker(Path(home)/'shvi.log')if owned['catalog_only']and home else None
            def observe_installation():
                try:
                    handoff.wait_installed(receipt,directory,nonce,counts,started=started)
                    receipt.update(catalog_readiness='validated',catalog_installation=dict(state='installed',counts=counts))
                except (ValueError,OSError,TimeoutError)as error:
                    receipt.update(catalog_readiness='failed',catalog_installation=dict(state='failed',reason=str(error)[:512]))
                try:record()
                except OSError:pass
            owned['installation']=threading.Thread(target=observe_installation,name='catalog-installation',daemon=True)
            owned['installation'].start()
            preparation_stage(emit,'catalogs','ready',catalog_completion_message(prepared))
        preparation_stage(emit,'launch','running','Returning to the same game window')
        preparation_stage(emit,'launch','ready','Game is running · preparation did not close or restart it')
        emit('LARP_PROGRESS F3/F9 performance / F4 trainer / F10 graphics and controls. Startup preparation complete.',flush=True)
    except BaseException as error:
        if publisher is not None:
            try:publisher.update('catalogs',str(error),failed=True)
            except (ValueError,OSError):pass
        if owned:
            receipt=owned['receipt'];receipt.update(preparation_state='failed',preparation_error=str(error))
            if owned.get('job') is not None and owned['child'].poll() is None:
                try:continue_prepared(receipt,owned['job'],owned['nonce'],failed=True)
                except (ValueError,OSError):pass
            try:record()
            except OSError:pass
        preparation_stage(emit,'catalogs'if owned else'files','failed',str(error))
        # Failure never publishes release: preparation input remains blocked. It
        # never terminates/relaunches the player's process or reports success.
        raise
    finally:
        if publisher is not None:publisher.close()
    while owned['child'].poll() is None:sleep(1)
    if owned.get('installation') is not None:owned['installation'].join(timeout=5)
    code=owned['child'].poll()
    if code!=0:raise RuntimeError(f'Game exited {code}; see {owned["run"]}')
    return {'version':1,'backend':spec['backend'],'release':spec['release'],'state':'completed',
        'single_process':True,'receipts':[owned['receipt']],'profile_settings':spec['settings'],
        'catalog_preparation':prepared,'cache_durability':'not established by startup markers'}


def main():
    # The native frontend reads UTF-8 lines. A hidden Windows child otherwise
    # defaults to cp1252, whose ellipsis byte makes Rust stop draining its pipe.
    for stream in (sys.stdout,sys.stderr):
        if hasattr(stream,'reconfigure'):stream.reconfigure(encoding='utf-8',errors='replace')
    parser=argparse.ArgumentParser(description=__doc__);sub=parser.add_subparsers(dest='command',required=True)
    create=sub.add_parser('prepare')
    for key in ('package','executable','executable-sha','game','cache','baseline-cache','stage'):create.add_argument('--'+key,required=True)
    create.add_argument('--auto-start',action='store_true',help='Requires integrated PROJECTMANDY_SKIP_START_V1 native extension; unsupported by stock v1.1.6')
    create.add_argument('--release',choices=sorted(set(release_registry.RELEASES)|set(release_registry.ALIASES)),default='v1.1.6')
    create.add_argument('--shader-policy',choices=SHADER_POLICIES,default='replacement-pack',help='Explicit translated-only runs without external replacement files; fidelity/performance unqualified')
    create.add_argument('--release-archive',help='Optional acquisition archive to verify against the pinned package SHA')
    create.add_argument('--shader-pack',help='Replacement pack staged by the engine build (build receipt replacement_pack); required for VODKA-based engines')
    for action in ('plan','run'):
        command=sub.add_parser(action);command.add_argument('--profile',required=True);command.add_argument('--mode',choices=('play','preload'),default='play')
        if action=='run':command.add_argument('--run-dir',required=True)
    supervised=sub.add_parser('session');supervised.add_argument('--profile',required=True);supervised.add_argument('--run-dir',required=True)
    supervised.add_argument('--settings',help='Typed next-launch choices JSON; source profile remains unchanged')
    supervised.add_argument('--preload',action='store_true');supervised.add_argument('--preload-only',action='store_true')
    status=sub.add_parser('status');status.add_argument('--log',required=True);status.add_argument('--release',default='v1.1.6')
    args=parser.parse_args()
    if args.command=='prepare':
        path,profile=prepare(**{k:v for k,v in vars(args).items() if k!='command'});result={'profile':str(path),'backend':profile['backend'],'capabilities':profile['capabilities']}
    elif args.command=='status':result=progress(log_tail(args.log),args.release)
    elif args.command=='session':
        profile=read_json(args.profile)
        if args.settings:
            source=Path(args.settings)
            if source.stat().st_size>65536:raise ValueError('Launcher settings exceed size limit')
            profile=launch_settings.derive(profile,read_json(source))
            destination=private_path(args.run_dir).with_name(Path(args.run_dir).name+'-profile.private.json')
            if destination.resolve()==Path(args.profile).resolve() or destination.exists():raise ValueError('New derived profile path required')
            # Verify all identities/settings before writing or starting a child.
            plan(profile,'play',catalog_pending=True)
            write_json(destination,profile)
        result=session(profile,args.run_dir,preload=args.preload,preload_only=args.preload_only)
    elif args.command=='plan':
        result=plan(read_json(args.profile),args.mode);result.pop('env')
    else:result=run_profile(read_json(args.profile),args.mode,args.run_dir)
    print(json.dumps(result,indent=2));return 0

if __name__=='__main__':raise SystemExit(main())
