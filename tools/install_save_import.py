"""Explicitly install or roll back a staged story save while the game is closed."""
from pathlib import Path
import argparse
import json
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_save.install_stage import install_import, rollback_import


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='operation', required=True)
    install = commands.add_parser('install', help='Back up the selected slot and install a new local version')
    install.add_argument('staging', help='Directory produced by tools/import_save.py')
    install.add_argument('--target-version', required=True, help='Exact current local saves/account/scid/slot/vN folder')
    install.add_argument('--backup', required=True, help='NEW directory outside source and runtime saves/storage')
    rollback = commands.add_parser('rollback', help='Restore the backed-up slot through a new version')
    rollback.add_argument('backup', help='Backup directory from the installation receipt')
    rollback.add_argument('--target-version', required=True, help='Exact installed version recorded by that receipt')
    args = parser.parse_args()
    try:
        result = (install_import(args.staging, args.target_version, args.backup) if args.operation == 'install'
                  else rollback_import(args.backup, args.target_version))
        reply = {'ok': True, 'result': result}
    except (OSError, ValueError, KeyError) as error:
        reply = {'ok': False, 'error': str(error)}
    print(json.dumps(reply, ensure_ascii=True, allow_nan=False))
    return 0 if reply['ok'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
