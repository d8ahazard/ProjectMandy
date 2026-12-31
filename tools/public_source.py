"""Export/verify an explicitly reviewed source framework, never private history.

The source boundary and hashes supplement content/license review. They cannot
prove legal immunity, universal compatibility, or gameplay qualification.
"""
from __future__ import annotations
import argparse
import posixpath
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import zipfile
from package_source import SECRET_PATTERNS, PackageError,BUNDLED_MAPPING_FILES,BUNDLED_MAPPING_LIMIT,MSI_SOURCES,validate_bundled_mapping

REVIEW = 'distribution/public-source-files.json'
MARKER = 'source-publication.json'
MAX_FILE = 1024 * 1024
MAX_TOTAL = 28 * 1024 * 1024
# Explicitly reviewed AI-generated branding, never arbitrary binary payloads.
BRANDING_ASSETS = {'assets/launcher/launcher-icon.ico':'673bb7c389f2959b02404b3188e699005b53925e91cb9893c16ddd23e19c0bcc','assets/game/launcher-icon.ico':'dd131b2475cd3fcef30e1e42ead199a8aa021b52db3caf79bd9913d54d8b135e','assets/projectmandy-banner.png': '90c286773210177d3f0b3853058f5eb19083e470d214794fd8e54d2c55257d8b','assets/projectmandy-icon.png':'efd1faec343d23912b20c7e3dbf4569509337d3b56cdb1403291c9c2f64895ce'}
# Approved README gallery captures; pinned so no other capture can be exported.
SCREENSHOT_ASSETS = {'assets/screenshots/'+name:h for name,h in {
    'australian-shepherd.png':'0ae1c12f366576e9fea66c5e5c1bae48fca47e5b1353c2796972f9a2dea2be8b',
    'colossus-suit.png':'ed82f70cf0e508d7d52c3caf9e4494aa0f94d613ebf6cd6f0438146333210051',
    'bald-eagle-flight.png':'b57ad6f24f7942a2b58388c6ba998f9baf79191df00c140421e05c97c4ba30ec',
    'mandy-flight-downtown.png':'9d52b334dd50369bb56f2c2c42309a7c285c20c803a78cf9696abb6957c44dad',
    'mandy-night-flight.png':'ccfb58a68f1b97f28fb8d2e1e019bffbe456ec4cbaa81f0ff1226704baf4fcf9',
    'mandy-portrait.png':'18fc1d251ade6a06ff4d3cb97a1f6a0a98df3a5bb40ab5094353d00f0e563a15',
    'mandy-rooftop-canal.png':'d9476c808c47716d7ee76c6d8978c7781fc6d3f163b4e646225939a369d41d11',
    'mandy-spawned-vehicle.png':'e39900f945df91ebbc52edcdb2d6bcf42eb1d0d3f133920facfeaccfa2d944bb',
    'vicki-rooftop.png':'34a710fc8471a2635c48111b0aaeb849c4e488765529adce1a4af4030537c365'}.items()}
BRANDING_ASSETS.update(SCREENSHOT_ASSETS)
ROOT_FILES = {'README.md','README.txt','CONTRIBUTING.md','LICENSE','NOTICE.txt','.gitignore','.gitattributes'}
SITE_FILES = {'site/index.html','site/styles.css','site/app.js','site/build.py',
              'site/compose.yaml','site/nginx.conf','site/README.md'}
DOCS = {'docs/GTAMCP.md','docs/LIVE_CONSOLE.md','docs/GETTING_STARTED.md','docs/KNOWN_ISSUES.md','docs/FEATURE_STATUS.md','docs/PLAYER_MODEL_TRANSFORM.md','docs/PED_MODEL_CATALOG.md','docs/PORTABLE.md',
        'docs/NATIVE_BINDING_PREPARATION.md','docs/TRANSLATED_SHADER_POLICY.md','docs/PUBLIC_PORTABLE_PACKAGE.md',
        'docs/NAMED_PLAYER_MODELS.md','docs/SANDBOX_OBSERVATION.md','docs/LIVE_TEST_TOOLS.md','docs/TELEKINESIS_TARGETING.md','docs/ANIMAL_BROWSER_REVIEW.md',
        'docs/LOCAL_MODEL_QUALIFICATION.md','docs/TRAINER_MENU_ORGANIZATION.md','docs/SAVE_CONTAINER_SIZE_CONTRACT.md','docs/SAVE_IMPORT.md',
        'docs/SCHEDULED_PLAYER_HANDOFF.md','docs/AIR_DASH.md','docs/AIR_STEERING.md','docs/TRAINER_POWERS_VEHICLE_INTEGRATION.md','docs/FORCE_BLAST.md','docs/SANDBOX_CONTROLS.md','docs/TELEKINESIS.md','docs/VEHICLE_HOP_AND_VITALS.md','docs/BODY_SHAPE.md'}
UI_NAMES = {'launcher.rs'} | {'launcher/'+name for name in (
    'artwork.rs','artwork_layout.rs','control_paint.rs','graphics_catalog.rs','hardware.rs','inspection.rs','log_panel.rs',
    'preparation_progress.rs','creator_tools.rs','presets.rs','save_import.rs','save_sources.rs','profile_bridge.py','saved_config.rs','settings_choices.rs',
    'settings_model.rs','tab_strip.rs','ui_panels.rs','window_layout.rs','test_profile_bridge.py')}
RUNTIME_FILES = {'runtime/apps/victory/src/'+name for name in UI_NAMES} | {
    'runtime/Cargo.toml','runtime/LICENSE','runtime/.victory-root','runtime/victory.example.toml',
    'runtime/crates/victory-core/Cargo.toml'}
READER_NOTICES = {'tools/catalog_reader/LICENSE.forge9','tools/catalog_reader/LICENSE.sixng','tools/catalog_reader/NOTICE.md'}
SPECIAL = {REVIEW,'distribution/public-runtime.Cargo.toml','distribution/public.gitattributes','tools/larp_settings_catalog.json','assets/project-mandy-mark.svg',
           'marketing/scripts/README.md','marketing/scripts/demo_session.py','marketing/scripts/caption_capture.py','assets/BRANDING.md'} | set(BRANDING_ASSETS) | MSI_SOURCES
CREATOR_FILES = {
    'docs/sdk/LIVE_ADAPTER.md',
    'docs/sdk/CREATOR_QUICKSTART.md',
    'docs/sdk/PACKAGE_FORMAT.md',
    'examples/creator-starter/README.md',
    'examples/creator-starter/mandy.project.json',
    'examples/creator-starter/recipe.json',
    'python/projectmandy_packages/__init__.py',
    'python/projectmandy_packages/archive.py',
    'python/projectmandy_packages/manifest.py',
    'python/projectmandy_packages/store.py',
    'python/projectmandy_sdk/__init__.py',
    'python/projectmandy_sdk/client.py',
    'python/projectmandy_sdk/errors.py',
    'python/projectmandy_sdk/recipes.py',
    'python/projectmandy_sdk/registry.py',
    'python/projectmandy_simulator/__init__.py',
    'python/projectmandy_simulator/host.py',
    'python/projectmandy_simulator/world.py',
    'sdk/API_REFERENCE.md',
    'sdk/README.md',
    'sdk/mod-manifest.schema.json',
}
COMMUNITY = {'.github/ISSUE_TEMPLATE/bug_report.yml','.github/ISSUE_TEMPLATE/config.yml','.github/ISSUE_TEMPLATE/feature_request.yml'}
FORBIDDEN = {'.git','integration','private','profiles','natives','vendor','deps','build','dist','runs',
             'screenshots','captures','__pycache__'}
PRIVATE_ONLY_TOOLS = {'tools/package.py','tools/build_runtime.py','tools/larp_refresh.py','tools/larp_import_manifest.py',
    'tools/appearance_script_probe.py','tools/save_failure_probe.py','tools/save_perschar_probe.py',
    'tools/feature_inventory_armor_expansion.py','tools/feature_inventory_probe.py','tools/feature_owner_probe.py'}
ADAPTER_MAP = {
    'runtime/engines/larp/apps/larp/src/projectmandy_host.rs':'adapters/larp/projectmandy_host.rs',
    'runtime/engines/larp/crates/larp-hle/src/modules/gameinput/mod_capture.rs':'adapters/larp/mod_capture.rs',
    'runtime/engines/larp/crates/larp-hle/src/modules/gameinput/addon_pad.rs':'adapters/larp/addon_pad.rs',
}
ADAPTER_FILES = set(ADAPTER_MAP.values())|{'adapters/larp/README.md','adapters/larp/Cargo.toml','adapters/larp/Cargo.lock','adapters/larp/lib.rs'}
MANDATORY = {REVIEW,'README.md','LICENSE','NOTICE.txt','tools/public_source.py','tools/package_source.py','tools/check_integration.py'}


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def boundary(name,*,source=False):
    if not isinstance(name,str) or not name or '\\' in name or ':' in name or any(ord(c)<32 for c in name):return False
    p=PurePosixPath(name)
    if p.is_absolute() or any(x in ('','.','..')for x in name.split('/')):return False
    if name in SCREENSHOT_ASSETS:return True
    if any(x.lower()in FORBIDDEN for x in p.parts)or '.private.'in name.lower()or p.name=='AGENTS.md':return False
    if name in PRIVATE_ONLY_TOOLS:return False
    if name in ADAPTER_MAP:return source
    if name in ADAPTER_FILES:return True
    if name in ROOT_FILES|DOCS|SPECIAL|RUNTIME_FILES|READER_NOTICES|COMMUNITY|CREATOR_FILES|SITE_FILES|BUNDLED_MAPPING_FILES or name=='licenses/scripthook-vi/LICENSE':return True
    if name.startswith('runtime/crates/victory-core/src/'):
        return len(p.parts)==5 and p.suffix=='.rs'
    if name.startswith('launcher/'):
        return name in {'launcher/Cargo.toml','launcher/Cargo.lock','launcher/build.rs','launcher/rust-toolchain.toml'}or(len(p.parts)==3 and p.parts[1]=='src'and p.suffix=='.rs')
    if name.startswith('tools/catalog_reader/'):
        return name in {'tools/catalog_reader/Cargo.toml','tools/catalog_reader/Cargo.lock','tools/catalog_reader/.cargo/config.toml'}or(name.startswith('tools/catalog_reader/src/')and p.suffix=='.rs')
    return p.parts[0]in {'src','python','tools','tests'}and (p.suffix in {'.py','.cpp','.hpp','.h'}or p.name=='CMakeLists.txt')


def review(root):
    path=Path(root)/REVIEW
    if path.is_symlink()or not path.is_file()or not 0<path.stat().st_size<=256*1024:raise PackageError('A bounded public source review is required')
    doc=json.loads(path.read_text(encoding='utf-8-sig'))
    if doc.get('schema')!='ProjectMandy.PublicSourceReview'or doc.get('version')!=1:raise PackageError('Unsupported public source review')
    rows=doc.get('files')
    if not isinstance(rows,list)or not 1<=len(rows)<=4096:raise PackageError('Public source review has no bounded file list')
    outputs=set()
    for row in rows:
        if not isinstance(row,dict)or set(row)!={'source','path'}or not boundary(row['source'],source=True)or not boundary(row['path']):raise PackageError('Public review cannot override source boundaries')
        allowed_rewrites=set(ADAPTER_MAP.items())|{('distribution/public-runtime.Cargo.toml','runtime/Cargo.toml'),('distribution/public.gitattributes','.gitattributes')}
        if row['source']!=row['path']and (row['source'],row['path'])not in allowed_rewrites:raise PackageError('Unreviewed source path rewrite')
        if row['path'].casefold()in outputs:raise PackageError('Duplicate public output path')
        outputs.add(row['path'].casefold())
    if not MANDATORY<=set(row['path']for row in rows):raise PackageError('Public review omits notices, exporter or build gate')
    return rows


def read_source(root,name,*,source=False):
    if not boundary(name,source=source):raise PackageError('Forbidden public source path: '+name)
    root=Path(root).resolve();path=root.joinpath(*PurePosixPath(name).parts)
    if path.is_symlink()or not path.is_file()or not path.resolve().is_relative_to(root):raise PackageError('Public source must be a regular contained file: '+name)
    raw=path.read_bytes()
    if name in BRANDING_ASSETS:
        valid_header=raw.startswith(b'\x00\x00\x01\x00') if name.endswith('.ico') else raw.startswith(b'\x89PNG\r\n\x1a\n')
        if len(raw)>4*1024*1024 or not valid_header or digest(raw)!=BRANDING_ASSETS[name]:
            raise PackageError('Branding image differs from the reviewed original: '+name)
        return raw
    if len(raw)>(BUNDLED_MAPPING_LIMIT if name in BUNDLED_MAPPING_FILES else MAX_FILE) or b'\0'in raw:raise PackageError('Binary or oversized public source: '+name)
    try:text=raw.decode('utf-8-sig')
    except UnicodeError as e:raise PackageError('Public source must be UTF-8: '+name)from e
    if any(pattern.search(text)for pattern in SECRET_PATTERNS):raise PackageError('Potential secret in public source: '+name)
    if name in BUNDLED_MAPPING_FILES:validate_bundled_mapping(root,name,raw)
    if name.endswith('.svg')and re.search(r'<(?:image|script|foreignObject)\b|(?:href|src)\s*=',text,re.I):raise PackageError('Public SVG must be self-contained original vectors')
    return raw


def payloads(root,*,exported=False):
    rows=review(root);result=[];total=0
    for row in rows:
        name=row['path']if exported else row['source'];raw=read_source(root,name,source=not exported)
        if not exported and name not in BRANDING_ASSETS:raw=raw.replace(b'\r\n',b'\n')
        total+=len(raw)
        if total>MAX_TOTAL:raise PackageError('Public source total exceeds its bound')
        result.append((row['path'],raw,row['source']))
    validate_local_dependencies(result)
    return result


def validate_local_dependencies(rows):
    """Fail on omitted local C++ headers/Rust modules/include files.

    This supplements locked Cargo metadata and compiler tests. It intentionally
    does not pretend arbitrary dynamic Python loading or generated code can be
    proved complete by a regular expression.
    """
    names={name for name,_,_ in rows}
    for name,raw,_ in rows:
        if name in BRANDING_ASSETS:continue
        text=raw.decode('utf-8-sig');references=[]
        if name.endswith(('.cpp','.hpp','.h')):
            references=re.findall(r'^\s*#include\s*"([^"]+)"',text,re.M)
        elif name.endswith('.rs'):
            overrides=dict((module,path)for path,module in re.findall(r'#\[path\s*=\s*"([^"]+)"\]\s*(?:pub(?:\([^)]*\))?\s+)?mod\s+(\w+)\s*;',text))
            references=list(overrides.values())+re.findall(r'include_(?:str|bytes)!\(\s*"([^"]+)"\s*\)',text)
            for module in re.findall(r'^\s*(?:pub(?:\([^)]*\))?\s+)?mod\s+(\w+)\s*;',text,re.M):
                if module not in overrides:
                    simple=module+'.rs';nested=module+'/mod.rs';parent=posixpath.dirname(name)
                    references.append(simple if posixpath.join(parent,simple)in names else nested)
        for reference in references:
            if reference=='MinHook.h':continue # Explicit external build input.
            resolved=posixpath.normpath(posixpath.join(posixpath.dirname(name),reference.replace('\\','/')))
            if resolved not in names and name.endswith(('.cpp','.hpp','.h')):
                included=posixpath.normpath('src/'+reference.replace('\\','/'))
                if included in names:resolved=included
            if resolved not in names:raise PackageError('Reviewed source dependency is missing: '+name+' -> '+resolved)


def is_export(root):
    return (Path(root)/MARKER).is_file()


def verify(root,*,pinned=True):
    root=Path(root).resolve()
    if (root/'integration/workers.json').exists()or(root/'runtime/engines').exists():raise PackageError('A public marker cannot bypass private integration')
    marker=root/MARKER
    if marker.is_symlink()or not marker.is_file()or not 0<marker.stat().st_size<=1024*1024:raise PackageError('A bounded source export marker is required')
    value=json.loads(marker.read_text(encoding='utf-8-sig'))
    if value.get('schema')!='ProjectMandy.SourceExport'or value.get('version')!=1 or not re.fullmatch('[0-9a-f]{40,64}',value.get('source_commit','')):raise PackageError('Unsupported source export marker')
    actual=payloads(root,exported=True)
    expected=value.get('files')
    if not isinstance(expected,list)or len(expected)>4096:raise PackageError('Invalid export file receipt')
    baseline={r.get('path'):r for r in expected if isinstance(r,dict)}
    names={name for name,_,_ in actual}
    if len(baseline)!=len(expected):raise PackageError('Duplicate source receipt path')
    # Public developers can change reviewed source and commit it. Such builds
    # are identified by their new clean Git HEAD, never original qualification.
    modified=names!=set(baseline)
    for name,raw,_ in actual:
        old=baseline.get(name,{})
        if old.get('sha256')!=digest(raw)or old.get('bytes')!=len(raw):modified=True
    if pinned and modified:raise PackageError('Source differs from the pinned export; commit changes and use the documented development build gate')
    for path in root.rglob('*'):
        if {'.git','__pycache__'}&set(path.relative_to(root).parts):continue
        if path.is_symlink():raise PackageError('Public source tree contains a symlink')
        if path.is_file()and path.relative_to(root).as_posix()not in names|{MARKER}:raise PackageError('Unreviewed file in public source tree: '+path.relative_to(root).as_posix())
    return {'schema':'ProjectMandy.SourceVerification','version':1,'files':len(actual),'modified_from_export':modified,
            'original_source_commit':value['source_commit'],'content_sha256':digest(b''.join(name.encode()+b'\0'+hashlib.sha256(raw).digest()for name,raw,_ in sorted(actual))),
            'gameplay_qualification':False}


def build_check(root):
    root=Path(root).resolve();report=verify(root,pinned=False)
    def git(*args):return subprocess.check_output(['git','-C',str(root),*args],stderr=subprocess.PIPE,text=True).strip()
    if Path(git('rev-parse','--show-toplevel')).resolve()!=root:raise PackageError('Initialize and commit the exported source in its own Git repository')
    if git('status','--porcelain','--untracked-files=all'):raise PackageError('Commit the public source changes before building; keep outputs outside source')
    # The current HEAD, not the private source commit or baseline qualification.
    return git('rev-parse','HEAD'),report


def create_export(root,destination,commit,*,existing_public_root=None):
    root=Path(root).resolve();destination=Path(destination).resolve()
    if destination==root or destination.is_relative_to(root):raise PackageError('Public export must stay outside the private source tree')
    if not re.fullmatch('[0-9a-f]{40,64}',commit):raise PackageError('A full source commit is required')
    rows=payloads(root)
    # Retain the already published r8 gallery entry without importing media
    # into the development repository. Only its exact reviewed bytes qualify.
    retained='assets/screenshots/colossus-suit.png'
    if existing_public_root is not None and not any(name==retained for name,_,_ in rows):
        raw=read_source(Path(existing_public_root),retained)
        for index,(name,body,source) in enumerate(rows):
            if name==REVIEW:
                doc=json.loads(body)
                doc['files'].append({'source':retained,'path':retained})
                rows[index]=(name,(json.dumps(doc,indent=2,ensure_ascii=False)+'\n').encode(),source)
                break
        rows.append((retained,raw,retained))
    destination.mkdir(parents=True,exist_ok=False)
    for name,raw,_ in rows:
        path=destination/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(raw)
    marker={'schema':'ProjectMandy.SourceExport','version':1,'source_commit':commit,
            'scope':'Experimental single-player framework with a supported LARP adapter; no universal compatibility claim',
            'text_policy':'Canonical LF source output, pinned by public Git attributes; input paths retained as provenance',
            'gameplay_qualification':False,'private_history_included':False,
            'files':[{'path':name,'source':source,'bytes':len(raw),'sha256':digest(raw)}for name,raw,source in sorted(rows)]}
    (destination/MARKER).write_text(json.dumps(marker,sort_keys=True,indent=2)+'\n',encoding='utf-8',newline='\n')
    verify(destination)
    return marker


def archive(root,path):
    root=Path(root).resolve();verify(root)
    path=Path(path).resolve()
    if path.is_relative_to(root):raise PackageError('Archive must be outside exported source')
    with zipfile.ZipFile(path,'x',zipfile.ZIP_DEFLATED,compresslevel=6)as z:
        for name in sorted({row['path']for row in review(root)}|{MARKER}):
            source=root/name
            info=zipfile.ZipInfo(source.relative_to(root).as_posix(),date_time=(1980,1,1,0,0,0));info.create_system=3;info.external_attr=0o100644<<16;info.compress_type=zipfile.ZIP_DEFLATED
            z.writestr(info,source.read_bytes(),compresslevel=6)
    with zipfile.ZipFile(path)as z:
        if z.testzip()is not None:raise PackageError('Public source archive integrity failed')
    return {'archive':str(path),'sha256':digest(path.read_bytes()),'bytes':path.stat().st_size}


def main():
    parser=argparse.ArgumentParser(description=__doc__);sub=parser.add_subparsers(dest='action',required=True)
    e=sub.add_parser('export');e.add_argument('--source-root',type=Path,required=True);e.add_argument('--destination',type=Path,required=True);e.add_argument('--archive',type=Path)
    e.add_argument('--existing-public-root',type=Path,help='Retain the hash-pinned r8 gallery item from the prior public tree')
    v=sub.add_parser('verify');v.add_argument('--root',type=Path,default=Path.cwd());v.add_argument('--development',action='store_true')
    args=parser.parse_args()
    if args.action=='verify':result=build_check(args.root)[1]if args.development else verify(args.root)
    else:
        from package_source import git_snapshot
        commit,tracked=git_snapshot(args.source_root)
        if not {r['source']for r in review(args.source_root)}<=set(tracked):raise PackageError('Public sources must be committed before export')
        result=create_export(args.source_root,args.destination,commit,existing_public_root=args.existing_public_root)
        if git_snapshot(args.source_root)!=(commit,tracked):raise PackageError('Private source changed during export; discard this candidate')
        result={'directory':str(args.destination),'files':len(result['files']),'source_commit':commit}
        if args.archive:result.update(archive(args.destination,args.archive))
    print(json.dumps(result,indent=2))


if __name__=='__main__':
    try:main()
    except(PackageError,OSError,ValueError,subprocess.CalledProcessError)as error:raise SystemExit(str(error))
