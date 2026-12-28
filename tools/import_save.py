"""Inspect an external save export, or stage one decoded save without deployment."""
from pathlib import Path
import argparse
import json
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_save.import_stage import inspect_export, stage_import


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', help='Save Garage decoded file, plain ASAV, container folder or export ZIP')
    parser.add_argument('--template', help='Local known-good plain story-slot version folder (0, 1, manifest)')
    parser.add_argument('--output', help='NEW private staging directory outside runtime saves/storage')
    parser.add_argument('--slot', help='Explicit SARCnnnn source/template slot when the ZIP has several saves')
    args = parser.parse_args()
    if bool(args.template) != bool(args.output):
        parser.error('--template and --output must be supplied together')
    try:
        result = (stage_import(args.source, args.template, args.output, args.slot)
                  if args.template else inspect_export(args.source))
        reply = {'ok': True, 'result': result}
    except (OSError, ValueError) as error:
        reply = {'ok': False, 'error': str(error)}
    print(json.dumps(reply, ensure_ascii=True, allow_nan=False))
    return 0 if reply['ok'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
