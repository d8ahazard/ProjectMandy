"""Request and verify a fresh native frame from one owned diagnostic session."""
import argparse
import datetime
from pathlib import Path
import time

from pm_runtime import PRIVATE, identity, read_json, sha256, write_json


def capture(state, timeout=20, mode='legacy'):
    run = Path(state['run']).resolve()
    folder = Path(state['native_environment'].get('VICTORY_CAPTURE', '')).resolve()
    if folder != run / 'presented' or not folder.is_dir():
        raise ValueError('This session has no native diagnostic capture folder')
    if identity(state['pid']) != state['identity']:
        raise ValueError('Owned session ended')
    if sha256(state['binary']) != state['binary_sha256']:
        raise ValueError('Diagnostic executable changed')
    marker = folder / ('now' if mode == 'legacy' else 'next-frame.request')
    before = {p.name: (p.stat().st_mtime_ns, p.stat().st_size)
              for p in folder.glob('frame-*.png')}
    # The legacy request is supported directly by the capture backend. Some
    # hosts expose the queued setting without consuming its queue marker.
    with marker.open('xb') as stream:
        stream.write(b'Project Mandy identity-bound capture request\n')
    deadline = time.monotonic() + max(.1, min(timeout, 30))
    while time.monotonic() < deadline:
        if identity(state['pid']) != state['identity']:
            raise ValueError('Owned session ended while awaiting its frame')
        if not marker.exists():
            candidates = [p for p in folder.glob('frame-*.png')
                          if before.get(p.name) != (p.stat().st_mtime_ns, p.stat().st_size)]
            if candidates:
                frame = max(candidates, key=lambda p: p.stat().st_mtime_ns)
                signature = (frame.stat().st_mtime_ns, frame.stat().st_size)
                time.sleep(.2)
                if signature == (frame.stat().st_mtime_ns, frame.stat().st_size) and signature[1]:
                    return {'fresh': True, 'frame': str(frame), 'sha256': sha256(frame),
                            'pid': state['pid'], 'identity': state['identity'], 'mode': mode,
                            'utc': datetime.datetime.now(datetime.timezone.utc).isoformat(),
                            'scope': 'Native frame; excludes addon overlay and FPS timing'}
        time.sleep(.1)
    return {'fresh': False, 'pid': state['pid'], 'mode': mode,
            'message': 'No fresh native frame verified; request was not resubmitted'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, default=PRIVATE / 'latest.json')
    parser.add_argument('--timeout', type=float, default=20)
    parser.add_argument('--mode', choices=('legacy', 'queued'), default='legacy')
    args = parser.parse_args()
    state = read_json(args.state)
    result = capture(state, args.timeout, args.mode)
    receipt = Path(state['run']) / ('capture-' + str(time.time_ns()) + '.private.json')
    write_json(receipt, result)
    import json
    print(json.dumps({**result, 'receipt': str(receipt)}))
    return 0 if result['fresh'] else 2


if __name__ == '__main__':
    raise SystemExit(main())
