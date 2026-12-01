"""Build only Project Mandy's independent host DLL; no host/game rebuild."""
from pathlib import Path
import argparse
import datetime
import os
import re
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', default=str(PRIVATE / 'host'))
    args = parser.parse_args()
    if active_titles():
        raise SystemExit('A title is alive; build deferred')
    out = Path(args.output).resolve()
    out.mkdir(parents=True, exist_ok=True)
    vc = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.42.34433')
    kit = Path('C:/Program Files (x86)/Windows Kits/10')
    version = '10.0.22621.0'
    dependency = Path('D:/XValkyrie-cache/20261129-trainer-integration-1/deps/minhook')
    library = Path('D:/XValkyrie-cache/20261129-trainer-integration-1/build-2/Release/minhook.lib')
    env = os.environ.copy()
    env['INCLUDE'] = ';'.join(map(str,[vc/'include',kit/'Include'/version/'ucrt',kit/'Include'/version/'shared',kit/'Include'/version/'um']))
    env['LIB'] = ';'.join(map(str,[vc/'lib/x64',kit/'Lib'/version/'ucrt/x64',kit/'Lib'/version/'um/x64']))
    env['PATH'] = str(vc/'bin/Hostx64/x64')+';'+env.get('PATH','')
    sources = [REPO/'src/host/host.cpp',REPO/'src/appearance/appearance.cpp',REPO/'src/appearance/transient.cpp',
               REPO/'src/appearance/wardrobe_bridge.cpp',REPO/'src/appearance/recipe_bridge.cpp',REPO/'src/appearance/composition_bridge.cpp',REPO/'src/appearance/clothing_leaf_bridge.cpp',REPO/'src/appearance/clothing_leaf_native.cpp',REPO/'src/appearance/clothing_remove_bridge.cpp',REPO/'src/features/item_thunk_host.cpp',REPO/'src/features/vehicle_reference_host.cpp']
    command = [str(vc/'bin/Hostx64/x64/cl.exe'),'/nologo','/std:c++20','/EHsc','/W4','/WX','/MT','/O2','/utf-8','/LD',
               '/I'+str(dependency/'include'),*map(str,sources),'/Fe:ProjectMandyHost.dll','/link',str(library),'bcrypt.lib']
    result = subprocess.run(command,cwd=out,env=env,capture_output=True)
    (out/'build.log').write_bytes(result.stdout+result.stderr)
    receipt = dict(utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),exit_code=result.returncode,command=command,
                   sources={str(p.relative_to(REPO)):sha256(p) for p in sources},minhook_sha256=sha256(library),
                   headers={str(p.relative_to(REPO)):sha256(p) for p in local_headers(sources)},
                   binary=str(out/'ProjectMandyHost.dll'),binary_sha256=sha256(out/'ProjectMandyHost.dll') if result.returncode==0 else None)
    write_json(out/'receipt.json',receipt)
    print((result.stdout+result.stderr).decode(errors='replace'))
    raise SystemExit(result.returncode)

if __name__ == '__main__':
    main()
