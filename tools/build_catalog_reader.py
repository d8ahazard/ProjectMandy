"""Build the original read-only metadata helper from committed central main."""
from __future__ import annotations
import argparse
import datetime
import os
from pathlib import Path
import subprocess
from check_integration import ROOT, check
from pm_runtime import PRIVATE, private_path, sha256, write_json


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--expected-commit',help='Required for private integration; optional for a reviewed public source export')
    parser.add_argument('--jobs',type=int,default=3)
    parser.add_argument('--target-dir',type=Path)
    parser.add_argument('--vs-devcmd',type=Path)
    args=parser.parse_args();head=check()
    if not (ROOT/'source-publication.json').is_file()and not args.expected_commit:parser.error('--expected-commit is required for private integration')
    if args.expected_commit and head!=args.expected_commit:parser.error('Expected clean source commit differs')
    if not 1<=args.jobs<=16:parser.error('Use 1..16 metadata build workers')
    source=ROOT/'tools/catalog_reader';target=private_path(args.target_dir or PRIVATE/'build-cache/catalog-reader-target')
    dev=args.vs_devcmd or Path(os.environ.get('ProgramFiles(x86)','C:/Program Files (x86)'))/'Microsoft Visual Studio/2022/BuildTools/Common7/Tools/VsDevCmd.bat'
    if not dev.is_file()or'"'in str(dev):parser.error('A valid Visual Studio developer-command setup is required')
    # A terminal may inherit a different/incomplete VS installation. Its
    # VSCMD markers can make VsDevCmd skip initialization while LIB still
    # points at that other toolchain. Start a fresh dependency environment.
    clean={key:value for key,value in os.environ.items()
        if not key.startswith(('VSCMD_','__VSCMD_'))and key.upper()not in ('LIB','LIBPATH','INCLUDE','VCINSTALLDIR','VCTOOLSINSTALLDIR')}
    raw=subprocess.check_output(f'cmd.exe /d /s /c ""{dev}" -no_logo -arch=x64 -host_arch=x64 >nul && set"',env=clean,text=True,encoding='utf-8',errors='replace')
    env=dict(clean);env.update(line.split('=',1)for line in raw.splitlines()if'='in line and not line.startswith('='))
    temporary=PRIVATE/'temp';temporary.mkdir(parents=True,exist_ok=True)
    env.update(CARGO_TARGET_DIR=str(target),TEMP=str(temporary),TMP=str(temporary))
    inputs={str(path.relative_to(ROOT)):sha256(path)for path in sorted(source.rglob('*'))if path.is_file()}
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%fZ');out=target.parent/('catalog-reader-build-'+stamp);out.mkdir(parents=True)
    argv=['cargo','build','--release','--locked','--jobs',str(args.jobs)]
    receipt=dict(source_commit=head,component='installation-catalog-reader',repository=str(ROOT),inputs=inputs,
        scope='Independent CPU-only metadata tool; not a game, renderer, GPU preload or gameplay acceptance',
        rustc=subprocess.check_output(['rustc','--version'],cwd=source,env=env,text=True).strip(),command=argv,completed=False)
    if (ROOT/'source-publication.json').is_file():
        from public_source import verify
        receipt['public_source']=verify(ROOT,pinned=False)
    write_json(out/'receipt.json',receipt)
    with(out/'cargo.log').open('wb')as log:result=subprocess.run(argv,cwd=source,env=env,stdout=log,stderr=subprocess.STDOUT)
    receipt.update(completed=True,exit_code=result.returncode,source_unchanged=check()==head)
    if not result.returncode:
        artifact=target/'release/projectmandy-catalog-reader.exe'
        receipt['reader']=dict(path=str(artifact),sha256=sha256(artifact),bytes=artifact.stat().st_size)
    write_json(out/'receipt.json',receipt);print('Metadata reader build exit',result.returncode,'receipt',out/'receipt.json')
    return result.returncode or int(not receipt['source_unchanged'])


if __name__=='__main__':raise SystemExit(main())
