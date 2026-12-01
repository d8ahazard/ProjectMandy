"""Package only authored addon code/binaries and permitted dependency notices."""
import argparse
import datetime
from pathlib import Path
import shutil
import zipfile
from pm_runtime import PRIVATE, REPO, private_path, read_json, sha256, write_json

def addon_payloads(profile):
    """Package the exact configured addon, never a stale default build folder."""
    binaries={}
    for key,name in (('host_dll','ProjectMandyHost.dll'),('trainer','project_mandy.asi')):
        row=profile['payloads'][key]
        path=Path(row['path'])
        if not path.is_file() or sha256(path)!=row['sha256']:
            raise ValueError('Configured addon changed: '+key)
        binaries[name]=path
    return binaries

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name',default='ProjectMandy-0.1.0-local-preview')
    parser.add_argument('--profile',default=str(PRIVATE/'profiles/victory.json'))
    args=parser.parse_args()
    if not args.name or any(c not in 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._' for c in args.name):
        raise SystemExit('Invalid package name')
    profile=read_json(args.profile)
    binaries=addon_payloads(profile)
    out=private_path(PRIVATE/'packages'/args.name)
    out.mkdir(parents=True,exist_ok=False)
    allowed={'.py','.cpp','.hpp','.h','.txt','.json','.cmd','.ps1','.patch','.md'}
    for source in REPO.rglob('*'):
        rel=source.relative_to(REPO)
        if any(p in ('.git','__pycache__','build','dist','private','vendor') for p in rel.parts):continue
        if source.name.endswith('.private.json'):continue
        if not source.is_file() or (source.suffix not in allowed and source.name not in ('LICENSE','.gitignore','.gitattributes')):continue
        if source.stat().st_size>640*1024:raise ValueError('Source package file unexpectedly large: '+str(rel))
        dst=out/rel;dst.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,dst)
    for name,path in binaries.items():
        dst=out/'addon'/name;dst.parent.mkdir(exist_ok=True);shutil.copy2(path,dst)
    license_path=Path('D:/XValkyrie-cache/20261129-trainer-integration-1/deps/minhook/LICENSE.txt')
    (out/'licenses').mkdir(exist_ok=True)
    shutil.copy2(license_path,out/'licenses/MinHook.txt')
    rows=[{'path':p.relative_to(out).as_posix(),'bytes':p.stat().st_size,'sha256':sha256(p)} for p in sorted(out.rglob('*')) if p.is_file()]
    manifest={'version':'0.1.0-local-preview','utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
              'phase1_release_ready':False,'host_runtime_dependencies':'External user-installed Victory/ScriptHook; local configured checkpoint',
              'contains_game_data':False,'contains_personal_save':False,'files':rows,
              'addon_source_commit':profile.get('addon_source_commit'),
              'source_profile_sha256':sha256(Path(args.profile))}
    write_json(out/'package-manifest.json',manifest)
    archive=out.with_suffix('.zip')
    if archive.exists():raise ValueError('Archive already exists')
    with zipfile.ZipFile(archive,'x',zipfile.ZIP_DEFLATED,compresslevel=6)as z:
        for p in sorted(out.rglob('*')):
            if p.is_file():z.write(p,args.name+'/'+p.relative_to(out).as_posix())
    with zipfile.ZipFile(archive)as z:
        if z.testzip() is not None:raise ValueError('Package integrity check failed')
    write_json(PRIVATE/'packages/latest.json',{'folder':str(out),'archive':str(archive),'bytes':archive.stat().st_size,'sha256':sha256(archive),'release_ready':False})
    print(archive)

if __name__=='__main__':main()
