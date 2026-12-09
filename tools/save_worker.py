"""Project Mandy save worker: one JSON request/reply per input line."""
from pathlib import Path
import argparse
import json
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_save.worker import dispatch


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--request', help='Process one JSON request instead of standard input')
    args = parser.parse_args()
    lines = [args.request] if args.request is not None else sys.stdin
    for line in lines:
        if not line.strip():
            continue
        try:
            request = json.loads(line)
            if not isinstance(request, dict):
                raise ValueError('Request must be a JSON object')
            reply = dispatch(request)
        except Exception as error:
            reply = {'id': None, 'ok': False, 'result': None,
                     'error': {'type': type(error).__name__, 'message': str(error)}}
        print(json.dumps(reply, ensure_ascii=True, allow_nan=False), flush=True)


if __name__ == '__main__':
    main()
