"""Build the independent frontend from committed main without relinking the renderer."""
from pathlib import Path
import argparse
import datetime
import os
import shutil
import subprocess

from check_integration import ROOT, check, git
from pm_runtime import PRIVATE, active_titles, private_path, sha256, write_json


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--expected-commit', help='Required for private integration; optional for a reviewed public source export')
    parser.add_argument('--target-dir', type=Path, default=PRIVATE/'build-cache/launcher-target')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--tests',action='store_true',help='Run the frontend CPU regression tests after a successful build')
    parser.add_argument('--vs-devcmd', type=Path)
    parser.add_argument('--asset-dir',type=Path,help='Explicit external launcher artwork and icon directory')
    args = parser.parse_args()
    head = check()
    public=(ROOT/'source-publication.json').is_file()
    if not public and not args.expected_commit:parser.error('--expected-commit is required for private integration')
    if args.expected_commit and head != git('rev-parse', args.expected_commit+'^{commit}'):
        parser.error('main differs from the requested integration commit')
    if active_titles():
        parser.error('A game is alive; host builds are deferred')
    if not 1 <= args.jobs <= 64:
        parser.error('--jobs must be between 1 and 64')
    target = private_path(args.target_dir)
    dev = args.vs_devcmd or Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)'))/'Microsoft Visual Studio/2022/BuildTools/Common7/Tools/VsDevCmd.bat'
    if not dev.is_file() or '"' in str(dev):
        parser.error('Pass a valid --vs-devcmd path')
    captured = subprocess.run(
        f'cmd.exe /d /s /c ""{dev}" -no_logo -arch=x64 -host_arch=x64 >nul && set"',
        capture_output=True, text=True, encoding='utf-8', errors='replace', check=True)
    env = dict(os.environ)
    if public:env.pop('PROJECTMANDY_LAUNCHER_ASSET_DIR',None)
    env.update(line.split('=', 1) for line in captured.stdout.splitlines() if '=' in line and not line.startswith('='))
    temp = PRIVATE/'temp'
    temp.mkdir(parents=True, exist_ok=True)
    env.update(CARGO_TARGET_DIR=str(target), TEMP=str(temp), TMP=str(temp), RUST_MIN_STACK='16777216')
    # The top-level executable must open on a fresh Windows installation; its
    # CRT cannot be a loose DLL beside the single app + Data package layout.
    if env.get('CARGO_ENCODED_RUSTFLAGS'):
        env['CARGO_ENCODED_RUSTFLAGS']+='\x1f-C\x1ftarget-feature=+crt-static'
    else:env['RUSTFLAGS']=(env.get('RUSTFLAGS','')+' -C target-feature=+crt-static').strip()
    assets={};resource_compiler=None
    if args.asset_dir:
        directory=private_path(args.asset_dir)
        if not any((directory/name).is_file() for name in ('Mandylineart.ico','launcher-icon.ico')):parser.error('External asset directory requires Mandylineart.ico or launcher-icon.ico')
        env['PROJECTMANDY_LAUNCHER_ASSET_DIR']=str(directory)
        compiler=shutil.which(env.get('RC','rc.exe'),path=env.get('PATH'))
        if not compiler:
            kit=Path(env.get('ProgramFiles(x86)','C:/Program Files (x86)'))/'Windows Kits/10/bin'
            choices=sorted(kit.glob('*/x64/rc.exe'))
            compiler=str(choices[-1]) if choices else None
        if not compiler:parser.error('The requested application icon requires the Windows SDK resource compiler')
        compiler=Path(compiler).resolve();env['RC']=str(compiler)
        resource_compiler={'path':str(compiler),'sha256':sha256(compiler)}
        for name in ('launcher-background.png','launcher-icon.ico','Mandylineart.ico','stencil-portrait.png','vehicle-poster.png'):
            path=directory/name
            if path.is_file():assets[name]={'path':str(path),'sha256':sha256(path),'bytes':path.stat().st_size}
    command = ['cargo', '+1.98.1', 'build', '--locked', '--release', '--manifest-path',
               'launcher/Cargo.toml', '--jobs', str(args.jobs)]
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
    evidence = target.parent/('launcher-build-'+stamp)
    evidence.mkdir(parents=True)
    # Shared frontend files are intentional dependencies, not a second UI copy.
    paths = sorted(set(git('ls-files', 'launcher', 'runtime/Cargo.toml','runtime/apps/victory/src/launcher.rs',
                           'runtime/apps/victory/src/launcher', 'runtime/crates/victory-core').splitlines()))
    inputs = {name: sha256(ROOT/name) for name in paths if (ROOT/name).is_file()}
    record = dict(source_commit=head, repository=str(ROOT), component='standalone-launcher',
                  inputs=inputs, external_assets=assets, resource_compiler=resource_compiler, static_crt=True, rustflags=env.get('CARGO_ENCODED_RUSTFLAGS',env.get('RUSTFLAGS')), command=command, started_utc=stamp, command_completed=False,
                  windows_sdk_version=env.get('WindowsSDKVersion'))
    if public:
        from public_source import verify
        record['public_source']=verify(ROOT,pinned=False)
    receipt = evidence/'receipt.json'
    write_json(receipt, record)
    print('Building frontend from main', head, 'receipt', receipt, flush=True)
    with (evidence/'cargo.log').open('wb') as log:
        result = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
    if result.returncode==0 and args.tests:
        tests=command.copy();tests[2]='test';record['tests_command']=tests
        with (evidence/'tests.log').open('wb') as log:
            checked=subprocess.run(tests,cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT)
        record['tests_exit_code']=checked.returncode
        if checked.returncode:result=checked
    record.update(exit_code=result.returncode, command_completed=True,
                  ended_utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                  source_unchanged=check() == head)
    app = target/'release/projectmandy-launcher.exe'
    if result.returncode == 0 and app.is_file():
        record['app'] = dict(path=str(app), bytes=app.stat().st_size, sha256=sha256(app))
    write_json(receipt, record)
    print('Frontend build exit', result.returncode, 'receipt', receipt, flush=True)
    return result.returncode or int(not record['source_unchanged'] or 'app' not in record)


if __name__ == '__main__':
    raise SystemExit(main())
