"""Run-scoped bridge between the in-game menu and the private save worker."""
from __future__ import annotations
import argparse
import datetime
import json
import re
from pathlib import Path
import subprocess
import sys
import time
from pm_runtime import identity, private_path, read_json, snapshot, write_json

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', required=True)
    args = parser.parse_args()
    state = read_json(args.state)
    run = Path(state['run'])
    shvi = Path(state['native_environment']['SHVI_HOME'])
    pending, response = shvi / 'research_request.json', shvi / 'research_reply.json'
    latest = None
    snapshot_data = None
    last_edit = None
    handled = set()
    while identity(state['pid']) == state['identity']:
        if pending.exists():
            request_id = None
            try:
                request = read_json(pending)
                pending.unlink()
                request_id = str(request['id'])
                if not re.fullmatch(r'[A-Za-z0-9_-]{1,64}', request_id):
                    raise ValueError('Invalid research request identifier')
                if request_id in handled:
                    continue
                handled.add(request_id)
                op = request.get('op')
                if op == 'apply_on_reload':
                    if not last_edit or not latest or not snapshot_data:
                        raise ValueError('Stage an edit before requesting a reload')
                    write_json(response, {'id':request_id,'ok':True,'result':{'summary':['Reloading a NEW edited test profile.','Original checkpoint and saves remain preserved.']},'error':None})
                    command=[sys.executable,str(Path(__file__).with_name('reload_edit.py')),'--state',args.state,
                             '--snapshot-data',str(snapshot_data),'--input-save',str(latest),'--edit-dir',str(last_edit)]
                    with (run/'reload.log').open('ab') as log:
                        subprocess.Popen(command,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
                    return
                if op == 'snapshot' or latest is None:
                    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
                    captured = snapshot(state['data_dir'], run / 'snapshots' / stamp)
                    snapshot_data = Path(captured['data'])
                    last_edit = None
                    candidates = list(Path(captured['data']).glob('*/saves/*/*/SARC*/v*/0'))
                    if not candidates:
                        raise ValueError('No committed story-save container found')
                    # Prefer an explicitly selected slot; otherwise inspect newest on-disk state.
                    slot = request.get('slot')
                    if slot:
                        candidates = [p for p in candidates if p.parents[1].name.split('~')[0] == slot]
                    if not candidates:
                        raise ValueError('Selected save slot is absent')
                    latest = max(candidates, key=lambda p: p.stat().st_mtime_ns)
                worker_request = {'id': request_id, 'op': 'inspect', 'input': str(latest)}
                if last_edit:
                    worker_request['input'] = str(last_edit / 'container/0')
                edit_dir = run / 'edits' / request_id
                if op == 'edit_health':
                    value = float(request['value'])
                    if not 1 <= value <= 250:
                        raise ValueError('Health must be between 1 and 250')
                    worker_request.update(op='edit', output_dir=str(private_path(edit_dir)), edits={'world': {'health': value}})
                elif op in ('edit_money','edit_ammo'):
                    worker_request.update(op=op,output_dir=str(private_path(edit_dir)),value=int(request['value']),owner=request.get('owner','lucia'))
                    if op=='edit_money':worker_request['account']=request.get('account','cash')
                    else:worker_request['ammo_index']=int(request.get('ammo_index',0))
                elif op == 'edit_add_outfit':
                    worker_request.update(op=op, output_dir=str(private_path(edit_dir)), preset=str(request.get('preset', '')))
                elif op not in ('snapshot', 'inspect'):
                    raise ValueError('Unsupported research operation')
                worker = Path(__file__).with_name('save_worker.py')
                result = subprocess.run([sys.executable, str(worker)], input=json.dumps(worker_request)+'\n',
                                        text=True, capture_output=True, timeout=90, creationflags=subprocess.CREATE_NO_WINDOW)
                if result.returncode or not result.stdout.strip():
                    raise ValueError('Save worker failed: ' + result.stderr[-300:])
                reply = json.loads(result.stdout.strip().splitlines()[-1])
                if not reply.get('ok'):
                    raise ValueError(str(reply.get('error', 'Save worker refused this layout')))
                summary = ['On-disk checkpoint captured; unsaved play is excluded.', latest.parents[1].name.split('~')[0]]
                details = reply.get('result', {})
                summary.extend(str(x)[:120] for x in details.get('summary_lines',[]))
                for key in ('summary', 'display', 'health', 'cash', 'bank'):
                    if key in details:
                        summary.append(str(key)+': '+str(details[key])[:100])
                if op in ('edit_health','edit_money','edit_ammo','edit_add_outfit'):
                    last_edit = edit_dir
                    summary = ['Edit staged in a separate copy.', 'Use Apply staged edit ON RELOAD to test it.'] + list(details.get('summary_lines',[]))
                write_json(response, {'id': request_id, 'ok': True, 'result': {'summary': summary, 'worker': details}, 'error': None})
                write_json(run / 'last-research.json', {'request': request, 'reply': reply, 'snapshot_input': str(latest)})
            except Exception as exc:
                write_json(response, {'id': request_id, 'ok': False, 'result': {}, 'error': str(exc)[:350]})
        time.sleep(0.5)

if __name__ == '__main__':
    main()
