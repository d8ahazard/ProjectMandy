"""Authenticated local launcher API client; no window/input automation."""
from __future__ import annotations
import argparse, ipaddress, json, socket, uuid
from pathlib import Path
from pm_runtime import identity, read_json

LIMIT = 65536
ACTIONS = ('status','settings.get','settings.set','gtamcp.set','preload.start','launch.start','cancel','logs','close','ui.inspect','ui.page','ui.capture','preset.apply','saves.discover','saves.import')

def call(session, action, parameters=None, request_id=None, timeout=6.0):
    receipt = read_json(session)
    if receipt.get('version') != 1 or receipt.get('transport') != 'tcp-loopback':
        raise ValueError('Unsupported launcher session protocol')
    owner = identity(receipt['pid'])
    if not owner or owner['created'] != receipt['created']:
        raise ValueError('Launcher PID/creation identity changed; select its current session receipt')
    host, port = receipt['address'].rsplit(':', 1)
    if not ipaddress.ip_address(host).is_loopback or not 0 < int(port) < 65536:
        raise ValueError('Launcher endpoint must be loopback')
    if action not in ACTIONS: raise ValueError('Unsupported launcher action')
    parameters = {} if parameters is None else parameters
    if not isinstance(parameters, dict) or {'version','token','id','action'} & parameters.keys():
        raise ValueError('Parameters must be an object without reserved protocol fields')
    request_id = request_id or uuid.uuid4().hex
    if not request_id or len(request_id) > 64 or any(not(c.isascii() and (c.isalnum() or c in '_-')) for c in request_id):
        raise ValueError('Request id must contain1-64 ASCII letters, digits, underscore or dash')
    request = dict(parameters, version=1, token=receipt['token'], id=request_id, action=action)
    frame = json.dumps(request, separators=(',',':')).encode() + b'\n'
    if len(frame) > LIMIT: raise ValueError('Launcher request exceeds64KiB')
    try:
        with socket.create_connection((host,int(port)), timeout=timeout) as stream:
            stream.settimeout(timeout); stream.sendall(frame)
            data = bytearray()
            while len(data) < LIMIT:
                block = stream.recv(min(4096,LIMIT-len(data)))
                if not block: raise ConnectionError('Launcher closed connection before reply')
                data.extend(block)
                if b'\n' in data: break
            else: raise ValueError('Launcher response exceeds64KiB')
        response = json.loads(bytes(data).split(b'\n',1)[0])
        if response.get('version') != 1: raise ValueError('Reply protocol mismatch')
        if response.get('state') != 'rejected' and response.get('id') != request_id:
            raise ValueError('Reply request identity mismatch')
        return response
    except (OSError, ConnectionError) as error:
        # The UI may have executed the action already. Never resend on timeout,
        # EOF or connection loss. The caller queries this id with status.lookup.
        return {'version':1,'id':request_id,'state':'pending','client_error':str(error),
                'next_action':'status with lookup set to this request id; do not resend the mutation'}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--session',required=True); parser.add_argument('--request-id')
    parser.add_argument('--timeout',type=float,default=6.0)
    parser.add_argument('action',choices=ACTIONS); parser.add_argument('--json',default='{}')
    args=parser.parse_args()
    result=call(Path(args.session),args.action,json.loads(args.json),args.request_id,args.timeout)
    print(json.dumps(result,indent=2))
    return 0 if result.get('state') == 'completed' else 2

if __name__=='__main__':
    try: raise SystemExit(main())
    except (ValueError,KeyError) as error: raise SystemExit(str(error))
