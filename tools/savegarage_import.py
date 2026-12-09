"""Local Save Garage discovery and explicit backed-up next-launch import."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_save.discovery import discover, import_selected
from projectmandy_save.import_stage import inspect_export


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--profile', help='Current ProjectMandy launch profile, for local destination discovery')
    commands = parser.add_subparsers(dest='command', required=True)
    lookup = commands.add_parser('discover')
    lookup.add_argument('--source', help='Also inspect this explicitly selected local file')
    lookup.add_argument('--json', action='store_true')
    inspect = commands.add_parser('inspect')
    inspect.add_argument('--source', required=True)
    inspect.add_argument('--json', action='store_true')
    install = commands.add_parser('import')
    install.add_argument('--source', required=True)
    install.add_argument('--target-version', required=True)
    install.add_argument('--output-root')
    install.add_argument('--json', action='store_true')
    args = parser.parse_args(argv)
    try:
        if args.command == 'discover':
            result = discover(args.profile, source=args.source)
        elif args.command == 'inspect':
            result = dict(ok=True, result=inspect_export(args.source))
        else:
            if not args.profile:
                raise ValueError('Choose a launch profile before importing a save')
            result = import_selected(args.source, args.profile, args.target_version, args.output_root)
    except (OSError, ValueError, KeyError) as error:
        result = dict(ok=False, error=str(error), live_save_modified=None if args.command == 'import' else False)
    print(json.dumps(result, ensure_ascii=True, allow_nan=False))
    return 0 if result['ok'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
