"""Assemble a relocatable application; never package saves or generated indexes."""
from __future__ import annotations
import argparse
import datetime
import hashlib
import json
import re
from pathlib import Path
import shutil
import subprocess
from package_source import BUNDLED_MAPPING_FILES,validate_bundled_mapping

from portable_launch import digest,load,member,verify,write,resolve_shader_policy,shader_policy_warnings,resolve_native_bindings_policy,NATIVE_BINDING_POLICIES,FRONTEND,RUNTIME

# Reviewed helper entry points plus their local-import/subprocess closure.
# This is deliberately an explicit allowlist, not a tools-directory copy.
HELPERS=tuple('tools/'+name+'.py' for name in '''native_binding_preparation shipped_catalog appearance_active_probe appearance_live_probe
benchmark_qualification benchmark_reference catalog_preparation installation_catalog installation_mapping metadata_preparation ped_model_metadata installed_weapon_names clothing_audit weapon_audit weapon_qualification feature_catalogue
feature_vehicle_registry input_profile larp_launch_settings larp_release_registry cached_qualification_catalog
navigation_qualification vehicle_hop_qualification vehicle_controls_qualification player_transform_qualification physics_impulse_qualification ped_physics_preparation_qualification ped_detach_qualification prop_activation_qualification nearby_doors_qualification story_stats_qualification power_contact_qualification animal_attack_qualification animal_loadout_qualification pm_addon_qualification pm_larp_addon pm_larp_backend pm_runtime
portable_launch project_mandy qualify_features qualify_trainer spawn_qualification sandbox_qualification reload_edit research_broker shvi_home
save_worker import_save install_save_import savegarage_import save_sources start_feature_qualifier trainer_cheat_qualification ui_preferences wardrobe_broker
wardrobe_catalog_export wardrobe_owned_broker wardrobe_owned_export weapon_names_probe weapon_swap_qualification'''.split())
HELPERS += ('tools/wardrobe_names_probe.py','tools/catalog_handoff.py',
    'tools/native_prompt_qualification.py','tools/animal_combat_qualification.py',
    'tools/power_crime_qualification.py','tools/reticle_vehicle_entry_qualification.py',
    'tools/camera_aim_qualification.py','tools/lightning_qualification.py','tools/candidate_pair_qualification.py','tools/player_handoff_vm_qualification.py')
PYTHON_PACKAGES=tuple('python/'+name for name in '''projectmandy_paths.py projectmandy_save/__init__.py
projectmandy_save/codec.py projectmandy_save/worker.py projectmandy_save/import_stage.py projectmandy_save/install_stage.py projectmandy_save/discovery.py projectmandy_wardrobe/__init__.py
projectmandy_wardrobe/index.py projectmandy_wardrobe/paths.py projectmandy_wardrobe/registry.py projectmandy_wardrobe/service.py
projectmandy_wardrobe/installation.py projectmandy_catalog/__init__.py projectmandy_catalog/garments.py
projectmandy_catalog/itemdb.py projectmandy_catalog/text_table.py projectmandy_catalog/cached_text.py projectmandy_catalog/weapons.py
projectmandy_catalog/vehicles.py projectmandy_catalog/pedtype.py projectmandy_catalog/model_names.py projectmandy_catalog/prepared_names.py projectmandy_catalog/ped_models.py projectmandy_catalog/ped_names.py'''.split())
# Original creator tools only; no user packages or generated catalogs.
HELPERS += ('tools/gtamcp.py','tools/live_console.py','tools/live_game.py','tools/input_action_registry.py')
HELPERS += ('tools/test_pc_start.py','tools/mandy.py','tools/menu.py','tools/sdk_session.py')
PYTHON_PACKAGES += ('python/projectmandy_packages/__init__.py', 'python/projectmandy_packages/archive.py', 'python/projectmandy_packages/manifest.py', 'python/projectmandy_packages/store.py', 'python/projectmandy_sdk/__init__.py', 'python/projectmandy_sdk/client.py', 'python/projectmandy_sdk/errors.py', 'python/projectmandy_sdk/recipes.py', 'python/projectmandy_sdk/registry.py', 'python/projectmandy_simulator/__init__.py', 'python/projectmandy_simulator/host.py', 'python/projectmandy_simulator/world.py')
PYTHON_PACKAGES += ('python/projectmandy_host/__init__.py','python/projectmandy_host/host.py')
PYTHON_PACKAGES += ('python/projectmandy_catalog/prepared_garment_names.py',)
PYTHON_PACKAGES += ('python/projectmandy_catalog/bundled.py',)
BUNDLED_MAPPINGS=tuple(sorted(BUNDLED_MAPPING_FILES))
CREATOR_DOCUMENTS = ('docs/sdk/LIVE_ADAPTER.md',) + ('docs/sdk/CREATOR_QUICKSTART.md', 'docs/sdk/PACKAGE_FORMAT.md', 'examples/creator-starter/README.md', 'examples/creator-starter/mandy.project.json', 'examples/creator-starter/recipe.json', 'sdk/API_REFERENCE.md', 'sdk/README.md', 'sdk/mod-manifest.schema.json')
PAYLOAD_RELATIVE={'core':'addon/shvi_core.dll','host_dll':'addon/ProjectMandyHost.dll','trainer':'shvi/plugins/project_mandy.asi'}


def python_package_files(source):
    """A listed package ships whole: a missing sibling module only fails at import time on a user's machine."""
    packages={Path(name).parts[1] for name in PYTHON_PACKAGES if len(Path(name).parts)>2}
    found={path.relative_to(source).as_posix() for package in packages for path in (Path(source)/'python'/package).glob('*.py')}
    return tuple(sorted(set(PYTHON_PACKAGES)|found))


def copy(source,destination,sha=None):
    source=Path(source);destination=Path(destination)
    if source.is_symlink() or not source.is_file():raise ValueError('Regular input required: '+str(source))
    identity=digest(source)
    if sha and identity!=sha:raise ValueError('Artifact hash differs: '+str(source))
    destination.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,destination)
    if digest(destination)!=identity:raise ValueError('Package copy differs: '+str(destination))
    return {'path':str(destination),'sha256':identity,'bytes':destination.stat().st_size}


def python_files(home):
    """CPython Windows install or embeddable directory; no third-party packages."""
    home=Path(home)
    if not (home/'python.exe').is_file():raise ValueError('Python runtime needs python.exe')
    result=[]
    for p in sorted(home.rglob('*')):
        if not p.is_file():continue
        rel=p.relative_to(home);parts=[n.lower() for n in rel.parts]
        if any(n in ('site-packages','__pycache__','test','tests','idlelib','tkinter','ensurepip','turtledemo') for n in parts):continue
        include=(len(parts)==1 and (p.suffix.lower() in ('.exe','.dll','.zip','._pth') or p.name=='LICENSE.txt'))
        include|=(parts[0]=='lib' and p.suffix=='.py')
        include|=(parts[0]=='dlls' and p.suffix.lower() in ('.pyd','.dll'))
        if include:
            if p.is_symlink():raise ValueError('Python runtime symlink not accepted')
            result.append((p,rel))
    if not any(str(rel).lower()=='license.txt' for _,rel in result):raise ValueError('Python distribution license required')
    if not any(rel.parts[0].lower()=='lib' or rel.suffix=='.zip' for _,rel in result):raise ValueError('Python standard library missing')
    return result


PATH_SETTINGS={'game_directory','state_root','cache_directory','data_directory','frontend_cache_directory',
               'native_bindings','replacement_profile','wardrobe_context','wardrobe_label_input','menu_layout',
               'qualification_catalog_manifest','prepared_catalog_manifest','user_models'}


# Readonly semantic projection, not an extracted table checked into this project.
# Runtime catalogue PID/creation fields remain historical provenance only; no
# process addresses, live receipts, queued requests or session authority survive.
METADATA_FIELDS=set("""schema version status read_only no_native_calls property_key guard_sha256 ancestor_union nearest_override disabled title_sha256 pid identity created registry_owner
registered_registry_complete game_catalog_complete rows key category parent state_keys state_sources
pedtype_values pedtype_policy ancestry_complete qualifier_lookup_verified key0 index who slots
included_kits state definition_key definition_category selected_state label name item_hash hash
item_name_text runtime_text_verified label_scope native_binding_verified native_owner native_item_id
item_qualifier_verified qualifier_text qualifier_label_type qualifier_label_key binding_status
row_count count body qualifier_records inheritance name_hash model outfit items label_key
source kind text value values flags type mode includes excludes lookup inherited inherited_from
proof verified body_match body_policy qualifiers category_key definition_state native_key family
""".split())


def readonly_metadata(value):
    if isinstance(value,list):return [readonly_metadata(item) for item in value]
    if not isinstance(value,dict):return value
    result={}
    for key,item in value.items():
        # Exact hash-key maps (state_sources, etc.) are metadata, not pointers.
        hashed=isinstance(key,str) and key.startswith('0x') and len(key)<=18
        if key in METADATA_FIELDS or hashed:result[key]=readonly_metadata(item)
    return result


def bundle_private_inputs(data, supplied, profile):
    """Explicit private metadata only. Never include saves, scenes or authority."""
    if not isinstance(supplied,dict):raise ValueError('Private inputs must be an object')
    out={};folder=data/'setup';folder.mkdir(exist_ok=True)
    def put(key,path,expected=None,limit=16<<20,project=False):
        path=Path(path)
        if not path.is_file() or path.is_symlink() or not 0<path.stat().st_size<=limit:
            raise ValueError('Invalid bounded private input: '+key)
        if path.suffix.lower()!='.json':raise ValueError('Private prerequisites must be JSON metadata')
        value=load(path) # Fail on an executable or opaque asset disguised as metadata.
        if expected and digest(path)!=expected:raise ValueError('Private input fingerprint differs: '+key)
        target=folder/(key+'.json')
        if project:
            write(target,readonly_metadata(value))
            row={'path':str(target),'sha256':digest(target),'bytes':target.stat().st_size}
        else:row=copy(path,target,expected)
        row.update(path=target.relative_to(data).as_posix(),classification='private-local-metadata',redistributable=False)
        return row
    bindings=supplied.get('native_bindings') or profile['projectmandy_addon']['payloads']['native_bindings']['path']
    out['native_bindings']=put('native_bindings',bindings,profile['projectmandy_addon']['payloads']['native_bindings']['sha256'],64<<20)
    context_path=supplied.get('wardrobe_context') or profile.get('wardrobe_context')
    if context_path:
        context_path=Path(context_path)
        if context_path.is_symlink() or not context_path.is_file() or context_path.stat().st_size>1<<20:raise ValueError('Invalid bounded wardrobe context')
        context=load(context_path)
        reports=context.get('catalog_inputs',[])
        if not isinstance(reports,list) or len(reports)>8:raise ValueError('Private wardrobe context exceeds eight reports')
        clean={'catalog_inputs':[],'owner':context.get('owner','lucia')}
        for i,name in enumerate(reports):
            path=Path(name);path=path if path.is_absolute() else context_path.parent/path
            row=put('wardrobe-catalog-'+str(i),path,project=True);clean['catalog_inputs'].append(Path(row['path']).name)
        label=supplied.get('wardrobe_label_input') or context.get('label_input') or profile.get('wardrobe_label_input')
        if label:
            path=Path(label);path=path if path.is_absolute() else context_path.parent/path
            row=put('wardrobe-labels',path,supplied.get('wardrobe_label_input_sha256') or context.get('label_input_sha256'),project=True)
            clean.update(label_input=Path(row['path']).name,label_input_sha256=row['sha256'])
        # Historical process fields within read-only reports are provenance, not
        # authority. Scene snapshots, saves, bindings receipts and jobs are omitted.
        target=folder/'wardrobe-context.json';write(target,clean)
        out['wardrobe_context']={'path':target.relative_to(data).as_posix(),'sha256':digest(target),'bytes':target.stat().st_size,
            'classification':'private-local-metadata','redistributable':False}
    for name in ('replacement_profile','menu_layout','user_models'):
        if supplied.get(name):out[name]=put(name,supplied[name],limit=(1<<20) if name=='user_models' else 16384 if name=='replacement_profile' else 4096)
    return out


PUBLIC_BINARY_SUFFIXES={'.exe','.dll','.pyd','.asi','.dxil'}


def bundle_public_components(data,review):
    if not isinstance(review,dict)or set(review)-{'components','product_version','display_catalog_directory'}:raise ValueError('Unknown public release review field')
    components=review.get('components')
    if not isinstance(components,list)or not components or len(components)>64:raise ValueError('Bounded public component review required')
    result=[];names=set()
    import re
    for component in components:
        if not isinstance(component,dict):raise ValueError('Public component must be an object')
        name=component.get('name');license=component.get('license');source=component.get('source');payloads=component.get('payloads')
        if not isinstance(name,str)or not re.fullmatch('[a-zA-Z0-9_.-]{1,80}',name)or name in names:raise ValueError('Unique component name required')
        names.add(name)
        if not isinstance(license,str)or not 0<len(license)<=128:raise ValueError('Component license required')
        if component.get('redistributable')is not True:raise ValueError('Explicit reviewed redistribution permission required: '+name)
        if not isinstance(payloads,list)or not payloads:raise ValueError('Component payload coverage required: '+name)
        for prefix in payloads:member(data,prefix.rstrip('/'))
        if not isinstance(source,dict)or not isinstance(source.get('url'),str)or not source['url'].startswith('https://')or not isinstance(source.get('revision'),str)or not source['revision']:raise ValueError('Matching source/distribution reference required: '+name)
        notice=component.get('notice',{})
        if not isinstance(notice,dict)or not isinstance(notice.get('sha256'),str)or not re.fullmatch('[0-9a-f]{64}',notice['sha256']):raise ValueError('Pinned component notice required: '+name)
        target=data/'licenses'/name/'NOTICE.txt'
        copied=copy(notice.get('path',''),target,notice.get('sha256'))
        row={'name':name,'license':license,'redistributable':True,'notice':{'path':target.relative_to(data).as_posix(),'sha256':copied['sha256'],'bytes':copied['bytes']},'source':source,'payloads':payloads}
        archive=component.get('source_archive')
        if archive:
            archive_name=Path(archive.get('path','')).name
            if Path(archive_name).suffix.lower()not in ('.zip','.gz','.xz','.zst'):raise ValueError('Source archive format required')
            destination=data/'licenses'/name/archive_name
            receipt=copy(archive['path'],destination,archive.get('sha256'));receipt['path']=destination.relative_to(data).as_posix();row['source_archive']=receipt
        result.append(row)
    write(data/'licenses/components.json',{'schema':'ProjectMandy.ReleaseComponents','version':1,'components':result})
    return result


def validate_public_payloads(manifest):
    prefixes=[prefix for component in manifest['components']for prefix in component['payloads']]
    for row in manifest['files']:
        path=row['path']
        if Path(path).suffix.lower()in PUBLIC_BINARY_SUFFIXES and not any(path==prefix.rstrip('/')or path.startswith(prefix.rstrip('/')+'/')for prefix in prefixes):
            raise ValueError('Public executable payload lacks reviewed license/source coverage: '+path)
    if not any(FRONTEND==prefix for prefix in prefixes):raise ValueError('Frontend license/source coverage required: list '+FRONTEND)


def validate_helper_contracts(helpers=None):
    from native_binding_preparation import CONTRACT_FILES
    present=set(HELPERS if helpers is None else helpers)
    missing=sorted('tools/'+name for name in CONTRACT_FILES if 'tools/'+name not in present)
    if missing:raise ValueError('Portable lacks native qualification helpers: '+', '.join(missing))


def assemble(*,source,profile,frontend,python_home,output,assembly_commit,config_overrides=None,private_inputs=None,native_bindings_policy=None,public_release=None):
    validate_helper_contracts()
    source=Path(source).resolve();output=Path(output).resolve()
    if output.exists():raise ValueError('Portable destination must be new; preserve the current package')
    if output==source or source in output.parents:raise ValueError('Portable output must stay outside source')
    public=public_release is not None
    if public and private_inputs is not None:raise ValueError('Public release cannot bundle private inputs')
    if public and config_overrides and any(config_overrides.get(key)for key in PATH_SETTINGS):raise ValueError('Public release cannot use private path overrides')
    value=load(profile)
    if public and 'diagnostic_input_script' in value:raise ValueError('Public release cannot include a diagnostic input script')
    if public and 'diagnostic_live_input' in value:raise ValueError('Public release cannot include diagnostic live input')
    policy=resolve_shader_policy(value)
    if public:
        from larp_release_registry import profile_release
        reviewed=profile_release(value)
        product_version=public_release.get('product_version',reviewed.name)
        if not isinstance(product_version,str) or not re.fullmatch(r'v[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9.-]+)?',product_version):
            raise ValueError('Invalid ProjectMandy product version')
        if native_bindings_policy not in (None,'licensed-scripthook-db-v1'):raise ValueError('Public release requires licensed native metadata preparation')
        native_bindings_policy='licensed-scripthook-db-v1'
        if not value.get('installation_catalog_reader'):raise ValueError('Public release requires the installation catalog reader')

    binding_policy=resolve_native_bindings_policy(value if native_bindings_policy is None else {'native_bindings_policy':native_bindings_policy})
    app=Path(value['engine']['path']).resolve().parent.parent
    if not (app/'bin').is_dir():raise ValueError('Profile must reference the assembled app/bin runtime')
    if not Path(frontend).is_file():raise ValueError('Frontend executable required')
    package=output;output=package/'Data';output.mkdir(parents=True)
    provenance={'assembly_commit':assembly_commit,'source_profile_sha256':digest(profile),'runtime_compiled_component':value.get('compiled_component'),
                'addon_compiled_component':value.get('addon_compiled_component'),'frontend_compiled_component':value.get('frontend_compiled_component'),'scope':'Public release with reviewed component notices and corresponding-source references' if public else 'Private user test; external dependencies are not cleared for redistribution'}
    # Avoid developer absolute paths in the relocatable template/provenance.
    provenance={key:({k:v for k,v in item.items() if k in ('compiled_commit','source_commit','sha256','assembly_commit','plugin_sha256','host_compiled_commit','host_sha256','external_core_source_revision','external_core_sha256')} if isinstance(item,dict) else item) for key,item in provenance.items()}
    runtime=copy(value['engine']['path'],output/RUNTIME,value['engine']['sha256'])
    frontend_row=copy(frontend,package/FRONTEND);frontend_row['path']=FRONTEND
    copy(value['original_release']['path'],output/'identity/larp-original.exe',value['original_release']['sha256'])
    for p in sorted((app/'bin').rglob('*.dll')):
        copy(p,output/'app/bin'/p.relative_to(app/'bin'))
    assets=app/'launcher-assets'
    for name in ('launcher-background.png','launcher-icon.ico','stencil-portrait.png','vehicle-poster.png'):
        if (assets/name).is_file():copy(assets/name,output/'app/launcher-assets'/name)
    for name in HELPERS+python_package_files(source)+CREATOR_DOCUMENTS+BUNDLED_MAPPINGS+('tools/larp_settings_catalog.json','LICENSE','NOTICE.txt'):
        if name in BUNDLED_MAPPING_FILES:validate_bundled_mapping(source,name,(source/name).read_bytes())
        copy(source/name,output/name)
    if (source / "src/trainer/trainer_model.hpp").is_file():
        from live_console import source_index
        write(output / "tools/gtamcp-menu.json", source_index(source / "src/trainer"))
    for p,rel in python_files(python_home):copy(p,output/'python-runtime'/rel)
    # An embeddable _pth normally suppresses PYTHONPATH; append only our authored
    # helper paths. site-packages stays disabled, unlike an installed interpreter.
    for p in (output/'python-runtime').glob('*._pth'):
        text=p.read_text(encoding='utf-8');p.write_text(text+'\n../tools\n../python\n',encoding='utf-8')
    block=value.get('projectmandy_addon',{});addon={}
    for name,relative in PAYLOAD_RELATIVE.items():
        row=block['payloads'][name];target=output/'payload/addon'/relative
        copied=copy(row['path'],target,row['sha256']);copied['path']=target.relative_to(output).as_posix();addon[name]=copied
    shader_files=[]
    for row in value['shader_files'] if policy=='replacement-pack' else []:
        rel=row['path'];member(output/'payload/shader-replace',rel)
        if Path(rel).suffix not in ('.dxil','.views','.interface','.cbvs','.srvs','.tsrvs','.tuavs'):raise ValueError('Unexpected external shader pack member')
        target=output/'payload/shader-replace'/rel
        copied=copy(Path(value['shader_pack'])/rel,target,row['sha256'])
        shader_files.append({'path':rel,'sha256':copied['sha256'],'bytes':copied['bytes']})
    # Default package excludes recovered metadata. Private opt-in below is explicit.
    template={key:value[key] for key in ('version','release','backend','source_revision','auto_start','root_write_effects','launcher_settings','catalog_mode','catalog_locale','native_trainer') if key in value}
    template['shader_policy']=policy;template['native_bindings_policy']=binding_policy
    reader=None
    if value.get('installation_catalog_reader'):
        supplied=value['installation_catalog_reader'];target=output/'payload/catalog-reader.exe'
        reader=copy(supplied['path'],target,supplied['sha256']);reader['path']=target.relative_to(output).as_posix()
        for name in ('NOTICE.md','LICENSE.forge9','LICENSE.sixng'):
            copy(source/'tools/catalog_reader'/name,output/'licenses/catalog-reader'/name)
        template.setdefault('catalog_mode','prepared')
        # A disposable diagnostic source profile is not an ordinary portable
        # launch policy. Expose the explicit normal prepared-metadata mode;
        # retain independently selected strict installation/legacy modes.
        if template.get('catalog_mode')=='qualification':template['catalog_mode']='prepared'
        if public:template['catalog_mode']='prepared'
    template['native_trainer']=False
    template['native_ui_trace']=False;template['native_submenu_prototype']=False
    if public:
        template['auto_start']=False
        template['preload_pipeline_diagnostics']=False
        template['skin_trace']=False
    write(output/'profile-template.json',template)
    config={'game_directory':'','state_root':'','cache_directory':'','data_directory':'',
            'enable_addon':True,'native_bindings':'','replacement_profile':'','catalog_mode':template.get('catalog_mode','installation')}
    if config_overrides:
        # Path preferences belong to this installation's UI, not the archive.
        config.update({k:v for k,v in config_overrides.items() if k not in PATH_SETTINGS})
    private_files=bundle_private_inputs(output,private_inputs,value) if private_inputs is not None else {}
    for key,row in private_files.items():config[key]=row['path']
    write(output/'portable-settings.json',config)
    (output/'README.txt').write_text('ProjectMandy private test application\n\nOpen ProjectMandy_Launcher.exe beside Data. Choose your installed game folder in the app.\nAll settings, caches, catalogs, logs and saves default to %LOCALAPPDATA%/ProjectMandy. Set PROJECTMANDY_DATA_DIR to change that one folder. No CMD or system Python is required.\nMoving both ProjectMandy_Launcher.exe and Data together is supported. No save or game executable is included.\nQualified native bindings remain a private prerequisite unless explicitly bundled for this private build.\nA different GPU/driver may require rebuilding pipelines; they are not bundled.\nExternal dependencies and optional local metadata are for private testing only. Do not redistribute.\nF4 opens and closes the trainer.\n',encoding='utf-8')
    if public:
        (output/'README.txt').write_text('ProjectMandy '+product_version+'\n\nOpen ProjectMandy_Launcher.exe beside Data. Select your installed game folder, choose Launch or Preload.\nThe compatibility runtime and Python interpreter are included. No system Python setup is required.\nSettings, native metadata, caches, logs and saves default to %LOCALAPPDATA%/ProjectMandy. PROJECTMANDY_DATA_DIR changes that one storage root.\nThe first launch downloads licensed ScriptHook VI native metadata with attribution. Internet is required for that download. Clothing, hairstyle, character, weapon and vehicle display tables are prebuilt for the supported game version. No game archive scan or manual player confirmation is required. No game installation, save or private profile is included.\nF4 opens the trainer. Experimental features and model compatibility require gameplay qualification; metadata presence does not establish compatibility.\nKeep ProjectMandy_Launcher.exe and Data together. See licenses/components.json for bundled component notices and corresponding source.\n',encoding='utf-8')
    environment={key:item for key,item in block.get('environment',{}).items() if key in ('SHVI_MODEL_LOOKUP_TRACE','SHVI_MODEL_IDENTITY_PROBE','PROJECT_MANDY_APPEARANCE','PROJECT_MANDY_EXPERIMENTAL','PROJECT_MANDY_AUTO_FULL_OUTFIT','PROJECT_MANDY_SCENE_CENSUS','PROJECT_MANDY_REPLACEMENT_AUTOSTART','PROJECT_MANDY_REPLACEMENT_REDIRECT','PROJECT_MANDY_ITEM_VM_THUNK','PROJECT_MANDY_ITEM_VM_ZERO_TAIL','SHVI_EXPERIMENTAL_VEHICLE')}
    manifest={'schema':'ProjectMandy.Portable' if public else 'ProjectMandy.PrivatePortable','version':2,'created_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
              'layout':'app-data','frontend':frontend_row,'private_inputs':private_files,'distribution':'public-release' if public else 'private-only' if private_files else 'external-dependencies-private-test','provenance':provenance,'runtime_sha256':runtime['sha256'],'original_release_sha256':value['original_release']['sha256'],
              'addon_payloads':addon,'addon_environment':environment,'native_bindings_policy':binding_policy,'native_bindings_sha256':block['payloads']['native_bindings']['sha256'] if binding_policy=='required-file' else None,'catalog_reader':reader,
              'shader_policy':policy,'warnings':shader_policy_warnings(policy),'shader_files':shader_files,'shader_fingerprint':hashlib.sha256(json.dumps(shader_files,sort_keys=True).encode()).hexdigest(),
              'excluded':['game installation','saves','assets','process qualifications','captured images','shader/pipeline cache']+([] if private_files else ['generated installation catalogs','localization','native-binding tables']),
              'files':[]}
    if public:
        # The release input is a reusable, reviewed projection. Never discover
        # catalogs at launch or package the source trainer session.
        import shipped_catalog
        from pm_runtime import PRIVATE
        folder=Path(public_release.get('display_catalog_directory', PRIVATE/'catalogs'/'display-v1'))
        for name, _, sha in (*shipped_catalog.FILES.values(), shipped_catalog.SALON):
            copy(folder/name, output/'display'/name, sha)
        manifest['display_catalog']=shipped_catalog.GENERATION
        manifest['release_version']=reviewed.name
        manifest['product_version']=product_version
        manifest['sdk_version']='0.1.0'
        manifest['components']=bundle_public_components(output,public_release)
    for p in sorted(output.rglob('*')):
        if p.is_file() and p.name!='portable-settings.json':
            row={'path':p.relative_to(output).as_posix(),'bytes':p.stat().st_size,'sha256':digest(p)}
            if p.relative_to(output).parts[0]=='setup':row.update(classification='private-local-metadata',redistributable=False)
            manifest['files'].append(row)
    if public:validate_public_payloads(manifest)
    write(output/'portable-manifest.json',manifest);verify(package)
    return manifest


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--profile',required=True);parser.add_argument('--frontend',required=True);parser.add_argument('--python-home',required=True)
    parser.add_argument('--native-bindings-policy',choices=NATIVE_BINDING_POLICIES,help='Explicit reviewed local-generation opt-in; default retains the required-file policy')
    parser.add_argument('--public-release-file',help='Reviewed component notices/source distribution JSON; forbids private prerequisites')
    parser.add_argument('--private-inputs-file',help='Explicit private prerequisite JSON, never public/source data')
    parser.add_argument('--bundle-local-inputs',action='store_true',help='Bundle qualified inputs from the local settings/profile for this PRIVATE build')
    parser.add_argument('--output',required=True);parser.add_argument('--expected-commit',required=True);parser.add_argument('--settings',help='Local external path preferences JSON; never source-controlled')
    args=parser.parse_args()
    from check_integration import ROOT,check
    head=check()
    if head!=args.expected_commit:parser.error('Expected committed main differs')
    settings=load(args.settings) if args.settings else {}
    if args.private_inputs_file and args.bundle_local_inputs:parser.error('Choose one private-input option')
    if args.public_release_file and (args.private_inputs_file or args.bundle_local_inputs):parser.error('Public releases cannot bundle private inputs')
    private=load(args.private_inputs_file) if args.private_inputs_file else dict(settings) if args.bundle_local_inputs else None
    manifest=assemble(source=ROOT,profile=args.profile,frontend=args.frontend,python_home=args.python_home,output=args.output,
                      assembly_commit=head,config_overrides=settings,private_inputs=private,native_bindings_policy=args.native_bindings_policy,public_release=load(args.public_release_file) if args.public_release_file else None)
    print('Portable assembled and payload hashes verified:',args.output,'files:',len(manifest['files']))


if __name__=='__main__':main()
