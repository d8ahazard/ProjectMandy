"""Project Mandy wardrobe metadata: newline-delimited JSON request/reply."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_wardrobe.service import dispatch


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--request')
    args = parser.parse_args()
    for line in ([args.request] if args.request is not None else sys.stdin):
        if not line.strip(): continue
        try:
            request = json.loads(line)
            if not isinstance(request, dict): raise ValueError('Request must be a JSON object')
            result = dispatch(request)
        except Exception as error:
            result = {'id': None, 'ok': False, 'result': None,
                      'error': {'type': type(error).__name__, 'message': str(error)}}
        print(json.dumps(result, allow_nan=False), flush=True)


if __name__ == '__main__': main()
