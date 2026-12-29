"""Local test launch with a separate profile and an offline integrity check."""
import argparse
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--game-only', action='store_true')
    parser.add_argument('--game-directory', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    sys.path[:0] = [str(root/'tools'), str(root/'python')]
    local = Path(os.environ.get('LOCALAPPDATA', ''))
    if not local.is_absolute():
        raise ValueError('Windows LocalAppData is unavailable.')
    # Isolate old installation settings without deleting or migrating any saves.
    state = local/'ProjectMandyTest'/('GameOnly' if args.game_only else 'Trainer')
    state.mkdir(parents=True, exist_ok=True)
    log = state/'startup.txt'
    print('Local startup report:', log)
    with log.open('w', encoding='utf-8') as output:
        def report(line):
            print(line, flush=True)
            print(line, file=output, flush=True)
        try:
            import ssl
            import sqlite3
            import ctypes
            import portable_launch as portable
            if os.name != 'nt' or sys.maxsize <= 2**32:
                raise ValueError('This package needs 64-bit Windows.')
            report(f'Windows {platform.version()} {platform.machine()}, bundled Python {platform.python_version()}')
            for name in list(os.environ):
                if name.upper().startswith(('LARP_', 'PROJECTMANDY_', 'PROJECT_MANDY_', 'VICTORY_', 'SHVI_', 'PYTHON')):
                    del os.environ[name]
            os.environ.update(PROJECTMANDY_DATA_DIR=str(state), PROJECTMANDY_SAVE_PICKUP='0',
                              PYTHONNOUSERSITE='1', PYTHONDONTWRITEBYTECODE='1')
            portable.external(state, root)
            with tempfile.TemporaryFile(dir=state) as stream:
                stream.write(b'check')
            report(f'Free space on profile drive {shutil.disk_usage(state).free // 2**20} MiB')
            m = portable.verify(root)
            report(f'Checked launcher and {len(m["files"])} files, build {m["provenance"]["assembly_commit"][:12]}')
            for dll in ('dxgi.dll', 'd3d12.dll', 'd3dcompiler_47.dll', 'xinput1_4.dll'):
                ctypes.WinDLL(dll, winmode=0x800)
            report('Windows graphics and input libraries loaded. GPU compatibility still requires gameplay.')
            config, path = portable.preferences(root)
            config['enable_addon'] = not args.game_only
            if args.game_only:
                saved = portable.load(path) if path.exists() else {}
                if saved.get('enable_addon') is not False:
                    portable.write(path, dict(saved, enable_addon=False))
            if args.check:
                folder = args.game_directory or config.get('game_directory')
                if not folder:
                    report('Game folder not selected yet. Run Start Test, choose the installed game and run Check PC again.')
                else:
                    report('Checking the selected game and preparing the trainer. Initial preparation needs internet.')
                    spec = portable.prepare(root, config, game_directory=str(folder), pickup_saves=False, emit_notice=False)
                    report('Game and profile prepared. No game was started.')
                    report(spec['setup']['full_graphics_choices'])
                return 0
            report('Opening the launcher with the game only.' if args.game_only else 'Opening the launcher with the trainer.')
            proc = subprocess.Popen([str(root.parent/portable.FRONTEND)], cwd=root.parent)
            try:
                code = proc.wait(timeout=4)
            except subprocess.TimeoutExpired:
                report('Launcher started. Check the launcher if game preparation reports an error.')
                return 0
            if code:
                raise RuntimeError(f'Launcher exited early with Windows status 0x{code & 0xffffffff:08X}.')
            report('Launcher closed or handed control to an existing instance.')
            return 0
        except Exception as exc:
            report(f'FAILED ({type(exc).__name__}) {exc}')
            report('Extract the entire ZIP to a new local folder. Keep Data beside the launcher. Check the game folder and internet access.')
            return 1


if __name__ == '__main__':
    raise SystemExit(main())
