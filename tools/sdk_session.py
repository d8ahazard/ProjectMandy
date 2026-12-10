"""Inspect an explicit owned SDK session; refill only with an explicit action."""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_sdk import Client, SDKError
from projectmandy_host import LiveHost


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--session', required=True, help='Immutable launch receipt from your own running app')
    parser.add_argument('--action', choices=('describe', 'health', 'refill'), default='describe')
    parser.add_argument('--timeout', type=float, default=5)
    args = parser.parse_args(argv)
    if not 0 <= args.timeout <= 30:
        parser.error('Timeout must be between zero and 30 seconds')
    permissions = ['character.read']
    if args.action == 'refill':
        permissions.append('character.modify')
    client = None
    report = {'schema': 'ProjectMandy.SDKSessionReport', 'version': 1, 'receipts': []}
    code = 0
    try:
        host = LiveHost(args.session, allowed_permissions=permissions)
        client = Client(host, permissions=permissions)
        report.update(session=client.describe(), capabilities=client.capabilities())
        if args.action != 'describe':
            receipt = client.execute('character.health.read')
            receipt = client.wait(receipt.id, timeout=args.timeout)
            report['receipts'].append(receipt.to_dict())
            if receipt.pending:
                code = 3
            elif not receipt.ok:
                code = 2
            elif args.action == 'refill':
                client.refresh_session()
                receipt = client.execute('character.health.refill')
                receipt = client.wait(receipt.id, timeout=args.timeout)
                report['receipts'].append(receipt.to_dict())
                code = 3 if receipt.pending else 0 if receipt.ok else 2
    except (SDKError, OSError, ValueError, KeyError) as error:
        report['error'] = {'code': getattr(error, 'code', 'SESSION_UNAVAILABLE'),
                           'message': str(error) if isinstance(error, SDKError) else 'Owned session unavailable; check its current launch receipt.'}
        code = 2
    finally:
        if client:
            report['cleanup'] = client.close()
            if report['cleanup'].get('closed') is not True or report['cleanup'].get('cleanup') not in ('complete', 'not-required'):
                code = 3
    report['ok'] = code == 0
    print(json.dumps(report, indent=2, allow_nan=False))
    return code


if __name__ == '__main__':
    raise SystemExit(main())
