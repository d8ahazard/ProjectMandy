"""Build/test the original appearance hook against a synthetic native function."""
from pathlib import Path
import argparse,datetime,hashlib,json,os,subprocess

ROOT=Path(__file__).resolve().parents[1]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--minhook',type=Path,default=Path('D:/XValkyrie-cache/20261129-trainer-integration-1/deps/minhook'))
    p.add_argument('--minhook-lib',type=Path,default=Path('D:/XValkyrie-cache/20261129-trainer-integration-1/build-2/Release/minhook.lib'))
    p.add_argument('--msvc',type=Path,default=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.42.34433'))
    p.add_argument('--sdk-version',default='10.0.22621.0')
    args=p.parse_args()
    from pm_runtime import active_titles
    if active_titles():raise SystemExit('A title is alive; appearance build deferred')
    out=args.out.resolve()
    if out==ROOT or ROOT in out.parents:raise SystemExit('Build artifacts must stay outside repository')
    out.mkdir(parents=True,exist_ok=False)
    kit=Path('C:/Program Files (x86)/Windows Kits/10');vc=args.msvc
    env=os.environ.copy()
    env['INCLUDE']=';'.join(str(x) for x in (vc/'include',kit/'Include'/args.sdk_version/'ucrt',kit/'Include'/args.sdk_version/'shared',kit/'Include'/args.sdk_version/'um'))
    env['LIB']=';'.join(str(x) for x in (vc/'lib/x64',kit/'Lib'/args.sdk_version/'ucrt/x64',kit/'Lib'/args.sdk_version/'um/x64'))
    env['PATH']=str(vc/'bin/Hostx64/x64')+';'+env.get('PATH','')
    common=[str(vc/'bin/Hostx64/x64/cl.exe'),'/nologo','/std:c++20','/EHsc','/W4','/WX','/MT','/O2','/utf-8',f'/I{ROOT/"src"}',f'/I{args.minhook/"include"}']
    commands=[common+['/c',str(ROOT/'src/appearance/appearance.cpp'),'/Fo:appearance-production.obj'],
        common+['/DPM_APPEARANCE_TEST',str(ROOT/'src/appearance/appearance.cpp'),str(ROOT/'src/appearance/transient.cpp'),
                str(ROOT/'src/appearance/wardrobe_bridge.cpp'),str(ROOT/'tests/appearance_wardrobe_native.cpp'),
                str(ROOT/'src/appearance/recipe_bridge.cpp'),str(ROOT/'tests/appearance_recipe_native.cpp'),
                str(ROOT/'src/appearance/composition_bridge.cpp'),str(ROOT/'src/appearance/clothing_leaf_bridge.cpp'),str(ROOT/'src/appearance/clothing_leaf_native.cpp'),str(ROOT/'src/appearance/clothing_remove_bridge.cpp'),str(ROOT/'tests/appearance_composition_native.cpp'),
                str(ROOT/'tests/appearance_native.cpp'),str(ROOT/'tests/appearance_transient_native.cpp'),
                '/Fe:appearance_native.exe','/link',str(args.minhook_lib),'kernel32.lib','bcrypt.lib'],
        common+[str(ROOT/'tests/appearance_tls_lock_profile_tests.cpp'),'/Fe:tls_lock_profile_tests.exe']]
    results=[]
    for i,argv in enumerate(commands):
        result=subprocess.run(argv,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/f'compile-{i}.log').write_bytes(result.stdout)
        results.append(dict(argv=argv,exit_code=result.returncode))
        if result.returncode:print(result.stdout.decode(errors='replace'));break
    if len(results)==3 and all(x['exit_code']==0 for x in results):
        for executable,log in [('appearance_native.exe','test.log'),('tls_lock_profile_tests.exe','tls-lock-tests.log')]:
            result=subprocess.run([str(out/executable)],cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            (out/log).write_bytes(result.stdout);print(result.stdout.decode(errors='replace'))
            results.append(dict(argv=[str(out/executable)],exit_code=result.returncode))
            if result.returncode:break
    passed=len(results)==5 and all(x['exit_code']==0 for x in results)
    sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
    from build_host import local_headers
    compiled={Path(arg).resolve() for command in commands for arg in command
              if str(arg).endswith('.cpp') and Path(arg).is_file()
              and Path(arg).resolve().is_relative_to(ROOT)}
    inputs=compiled|set(local_headers(compiled))|{Path(__file__).resolve(),ROOT/'tools/build_host.py'}
    receipt=dict(utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),passed=passed,
        scope='Original authored CPU fixture and real MinHook only; no game/GPU/wardrobe qualification',commands=results,
        source={str(p.relative_to(ROOT)):sha(p) for p in sorted(inputs)},
        artifacts={p.name:dict(bytes=p.stat().st_size,sha256=sha(p))for p in out.iterdir()if p.is_file()})
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    raise SystemExit(0 if passed else 1)

if __name__=='__main__':main()
