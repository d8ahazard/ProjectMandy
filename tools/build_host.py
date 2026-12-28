"""Build only Project Mandy's independent host DLL; no host/game rebuild."""
from pathlib import Path
import argparse
import datetime
import os
import re
import shutil
import subprocess
from pm_runtime import PRIVATE, REPO, active_titles, sha256, write_json

def local_headers(sources):
    pending=list(sources);seen=set(pending);headers=set()
    while pending:
        source=pending.pop()
        for name in re.findall(r'^\s*#include\s*"([^"]+)"',source.read_text(encoding='utf-8-sig'),re.MULTILINE):
            child=(source.parent/name).resolve()
            if not child.is_file() or not child.is_relative_to(REPO) or child in seen:continue
            seen.add(child);headers.add(child);pending.append(child)
    return sorted(headers)

def main():
    from check_integration import check
    head=check()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', default=str(PRIVATE / 'host'))
    parser.add_argument('--minhook-include',type=Path,help='External MinHook include directory (required for public source builds)')
    parser.add_argument('--minhook-library',type=Path,help='External x64 static MinHook library (required for public source builds)')
    parser.add_argument('--msvc-dir',type=Path,help='MSVC tools version directory; otherwise use cl.exe from the developer shell')
    parser.add_argument('--windows-sdk',type=Path,help='Windows Kits/10 directory')
    parser.add_argument('--sdk-version',help='Installed Windows SDK version')
    args = parser.parse_args()
    if active_titles():
        raise SystemExit('A title is alive; build deferred')
    out = Path(args.output).resolve()
    if out.is_relative_to(REPO):parser.error('Host build output must remain outside source')
    out.mkdir(parents=True, exist_ok=True)
    public=(REPO/'source-publication.json').is_file()
    compiler=shutil.which('cl.exe')
    if public and not args.msvc_dir and not compiler:parser.error('Run from an x64 MSVC developer shell or supply --msvc-dir')
    vc=args.msvc_dir or (Path(compiler).parents[3]if public else Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.42.34433'))
    kit=args.windows_sdk or Path('C:/Program Files (x86)/Windows Kits/10')
    available=sorted((p.name for p in (kit/'Include').iterdir()if (kit/'Lib'/p.name/'um/x64').is_dir()),key=lambda s:tuple(map(int,s.split('.'))))
    version=args.sdk_version or (available[-1]if public and available else '10.0.22621.0')
    include=args.minhook_include or (Path(os.environ['PROJECTMANDY_MINHOOK_INCLUDE'])if os.environ.get('PROJECTMANDY_MINHOOK_INCLUDE')else None)
    library=args.minhook_library or (Path(os.environ['PROJECTMANDY_MINHOOK_LIBRARY'])if os.environ.get('PROJECTMANDY_MINHOOK_LIBRARY')else None)
    if not include or not library or not (include/'MinHook.h').is_file()or not library.is_file():parser.error('Supply --minhook-include containing MinHook.h and --minhook-library with an external x64 static build')
    if include.resolve().is_relative_to(REPO)or library.resolve().is_relative_to(REPO):parser.error('MinHook dependency must remain outside source')
    env = os.environ.copy()
    env['INCLUDE'] = ';'.join(map(str,[vc/'include',kit/'Include'/version/'ucrt',kit/'Include'/version/'shared',kit/'Include'/version/'um']))
    env['LIB'] = ';'.join(map(str,[vc/'lib/x64',kit/'Lib'/version/'ucrt/x64',kit/'Lib'/version/'um/x64']))
    env['PATH'] = str(vc/'bin/Hostx64/x64')+';'+env.get('PATH','')
    sources = [REPO/'src/host/host.cpp',REPO/'src/appearance/appearance.cpp',REPO/'src/appearance/transient.cpp',
               REPO/'src/appearance/wardrobe_bridge.cpp',REPO/'src/appearance/recipe_bridge.cpp',REPO/'src/appearance/composition_bridge.cpp',REPO/'src/appearance/clothing_leaf_bridge.cpp',REPO/'src/appearance/clothing_leaf_native.cpp',REPO/'src/appearance/clothing_remove_bridge.cpp',REPO/'src/features/item_thunk_host.cpp',REPO/'src/features/vehicle_reference_host.cpp',REPO/'src/features/player_handoff_schedule_host.cpp',REPO/'src/features/body_shape_host.cpp',REPO/'src/features/wallet_heat_host.cpp',REPO/'src/features/vehicle_mods_host.cpp']
    command = [str(vc/'bin/Hostx64/x64/cl.exe'),'/nologo','/std:c++20','/EHsc','/W4','/WX','/MT','/O2','/utf-8','/LD',
               '/I'+str(include),*map(str,sources),'/Fe:ProjectMandyHost.dll','/link',str(library),'bcrypt.lib']
    result = subprocess.run(command,cwd=out,env=env,capture_output=True)
    (out/'build.log').write_bytes(result.stdout+result.stderr)
    receipt = dict(utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),source_commit=head,source_unchanged=check()==head,exit_code=result.returncode,command=command,
                   sources={str(p.relative_to(REPO)):sha256(p) for p in sources},minhook_sha256=sha256(library),
                   headers={str(p.relative_to(REPO)):sha256(p) for p in local_headers(sources)},
                   binary=str(out/'ProjectMandyHost.dll'),binary_sha256=sha256(out/'ProjectMandyHost.dll') if result.returncode==0 else None)
    if public:
        from public_source import verify
        receipt['public_source']=verify(REPO,pinned=False)
    write_json(out/'receipt.json',receipt)
    print((result.stdout+result.stderr).decode(errors='replace'))
    raise SystemExit(result.returncode or int(not receipt['source_unchanged']))

if __name__ == '__main__':
    main()
