"""Serve bounded wardrobe metadata requests for one owned Project Mandy session."""
from __future__ import annotations
import argparse
import os
import json
from pathlib import Path
import re
import subprocess
import sys
import time
import threading
import uuid

from pm_runtime import REPO, identity, read_json, write_json
from wardrobe_owned_broker import context_lock
sys.path.insert(0, str(REPO / 'python'))
from projectmandy_wardrobe.service import dispatch

FIELDS = {'op', 'source', 'body', 'category', 'offset', 'limit'}
CONTEXT = {'scene_input', 'catalog_inputs', 'save_input', 'owner', 'label_input',
           'label_input_sha256', 'expected_pid', 'expected_creation', 'scene_origin','catalog_index','catalog_index_fingerprint',
           'installation_catalog', 'game_identity', 'catalog_mode', 'qualification_session', 'disposable_data'}

def bounded_status(path):
    with Path(path).open('rb')as stream:raw=stream.read(65537)
    if len(raw)>65536:raise ValueError('Browse status exceeds its bound')
    value=json.loads(raw.decode('utf-8-sig'))
    if not isinstance(value,dict):raise ValueError('Browse status must be an object')
    return value


class BrowseCadence:
    """Fast startup metadata delivery, quiet idle; never schedules mutations."""
    def __init__(self,state,home,*,clock=time.monotonic,reader=bounded_status):
        self.state=state;self.home=Path(home);self.clock=clock;self.reader=reader;self.next_read=0;self.ready=False

    def interval(self):
        tick=self.clock()
        if tick>=self.next_read:
            self.next_read=tick+.5;self.ready=False
            try:
                status=self.reader(self.home/'catalog_status.json')
                browse=self.reader(self.home/'wardrobe_browse_status.json')
                expected=str(self.state['identity']['created'])
                def owned(value):
                    return type(value.get('pid'))is int and value['pid']==self.state['pid'] and type(value.get('creation_filetime'))is str and value['creation_filetime']==expected
                epoch=status.get('epoch')
                self.ready=(owned(status)and owned(browse)and status.get('available')is True and
                    isinstance(epoch,str)and 0<len(epoch)<=256 and browse.get('epoch')==epoch and browse.get('browse_ready')is True)
            except (OSError,ValueError,TypeError,KeyError):pass
        return .5 if self.ready else .025


def load_context(path, fallback=None):
    with context_lock(path):
        return read_json(path) if Path(path).exists() else dict(fallback or {})


def publish_scene_context(path, capture):
    """Keep a concurrently refreshed mapping pair while installing the scene."""
    fields = {'scene_input', 'expected_pid', 'expected_creation', 'scene_origin'}
    with context_lock(path):
        current = read_json(path) if Path(path).exists() else {}
        current.update({key: capture[key] for key in fields if key in capture})
        write_json(path, current)
        return current

def capture_scene(state, state_path, context, request_id):
    """Capture current selected states through the qualified read-only probe."""
    destination = Path(state['run']) / 'wardrobe' / (request_id + '-selected.json')
    result = subprocess.run([sys.executable, str(REPO/'tools/appearance_active_probe.py'),
                             '--state', str(state_path), '--exe',str(state.get('game_executable') or Path(state['native_environment']['VICTORY_GAME_DIR'])/'game_scarlett_master.exe'), '--out', str(destination)],
                            capture_output=True, text=True, timeout=5,
                            creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
    if result.returncode:
        raise ValueError('Current scene snapshot refused: ' + result.stdout[-250:])
    report = read_json(destination)
    if (report.get('status') != 'snapshot' or report.get('read_only') is not True or
            report.get('pid') != state['pid'] or report.get('identity') != state['identity']):
        raise ValueError('Current scene snapshot identity differs from this session')
    current = dict(context)
    current.update(scene_input=str(destination), expected_pid=state['pid'],
                   expected_creation=str(state['identity']['created']),
                   scene_origin='Current player selected outfit, captured in this owned session')
    return current

def serve(request, context, run):
    request_id = request.get('id')
    if not isinstance(request_id, str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,96}', request_id):
        raise ValueError('Invalid wardrobe request identifier')
    if request.get('op') not in {'catalog', 'scene_snapshot', 'capabilities'}:
        raise ValueError('Wardrobe mutation backend is not qualified')
    if request.get('op') == 'scene_snapshot' and request.get('source', 'scene') != 'scene':
        raise ValueError('Choose the Scene source before capturing its outfit')
    query = {key: value for key, value in request.items() if key in FIELDS}
    query.update({key: value for key, value in context.items() if key in CONTEXT})
    if request.get('source', 'scene') == 'owned':
        # The plugin supplies the qualified logical player persona. Its model,
        # body filter and the frozen context's default owner are independent.
        # Older local clients may omit the field; preserve their trusted
        # context owner. An explicitly unknown persona never falls back.
        owner = request.get('owner', query.get('owner'))
        if owner not in ('lucia', 'jason'):
            raise ValueError('Owned wardrobe requires the active Lucia or Jason persona')
        query['owner'] = owner
    query['id'] = request_id
    query['limit'] = min(50, int(query.get('limit', 50)))
    if query['op'] == 'scene_snapshot':
        query['output_dir'] = str(Path(run) / 'wardrobe' / request_id)
    result = dispatch(query)
    if len(json.dumps(result, ensure_ascii=True).encode('utf-8')) > 1<<20:
        raise ValueError('Wardrobe reply exceeds the bounded metadata transport')
    return result


class ReadOnlyJob:
    """One bounded metadata request; its timeout cannot authorize a mutation."""
    def __init__(self, request_id, operation, *, clock=time.monotonic):
        self.request_id=request_id;self.clock=clock;self.deadline=clock()+5
        self.done=threading.Event();self.reply=None;self.expired=False;self.completed_at=None
        def work():
            try:self.reply=operation()
            except PermissionError as error:
                self.reply={'id':request_id,'ok':False,'result':{},'error':'Wardrobe metadata could not be read; close and reopen this category after preparation recovers. '+str(error)[:200]}
            except Exception as error:
                self.reply={'id':request_id,'ok':False,'result':{},'error':str(error)[:350]}
            finally:self.completed_at=self.clock();self.done.set()
        self.thread=threading.Thread(target=work,daemon=True);self.thread.start()

    def poll(self):
        if self.expired:return None
        if self.done.is_set() and self.completed_at<self.deadline:return self.reply
        if self.clock()>=self.deadline:
            self.expired=True
            return {'id':self.request_id,'ok':False,'result':{},
                    'error':'Read-only metadata request exceeded five seconds; no gameplay operation was submitted or repeated.'}
        return None


def read_only_request(request, state, state_path, context_path, context, run):
    current=load_context(context_path,context)
    if request.get('op')=='scene_snapshot':
        if request.get('source','scene')!='scene':raise ValueError('Choose the Scene source before capturing its outfit')
        captured=capture_scene(state,state_path,current,request['id'])
        current=publish_scene_context(context_path,captured)
    return serve(request,current,run)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', required=True)
    parser.add_argument('--context')
    args = parser.parse_args()
    state = read_json(args.state)
    run = Path(state['run'])
    context_path = Path(args.context) if args.context else run / 'wardrobe-context.json'
    context = load_context(context_path)
    home = Path(state['native_environment']['SHVI_HOME'])
    pending, outgoing = home / 'wardrobe_request.json', home / 'wardrobe_reply.json'
    cadence=BrowseCadence(state,home)
    handled = set()
    reply = None;job=None;stop_after_reply=False
    heartbeat_at=0
    def heartbeat():
        write_json(home/'wardrobe_broker_status.json',{'schema':'ProjectMandy.WardrobeBroker','version':1,
            'pid':state['pid'],'identity':state['identity'],'broker_pid':os.getpid(),'updated_ns':time.time_ns(),
            'creation_filetime':str(state['identity']['created']),
            'ready':True,'read_only':True})
    if identity(state['pid'])!=state['identity']:
        raise ValueError('Wardrobe broker requires its exact live game before readiness')
    heartbeat()
    while identity(state['pid']) == state['identity']:
        if time.monotonic()>=heartbeat_at:heartbeat();heartbeat_at=time.monotonic()+1
        if reply is not None:
            try:
                write_json(outgoing, reply)
                reply = None
                if stop_after_reply:raise TimeoutError('Read-only broker worker exceeded its request deadline')
            except PermissionError:
                time.sleep(.05)
                continue
        if job is not None:
            reply=job.poll()
            if reply is not None:stop_after_reply=job.expired;job=None
        if job is None and reply is None and not stop_after_reply and pending.exists():
            request_id = None
            try:
                if pending.stat().st_size > 65536:
                    raise ValueError('Wardrobe request exceeds transport budget')
                request = read_json(pending)
                request_id = request.get('id')
                if isinstance(request_id,str) and not request_id.startswith(str(state['pid'])+'-wardrobe-'):
                    # A previous play's read-only request cannot become current
                    # just because the private addon directory was reused.
                    pending.rename(pending.with_name('stale-'+uuid.uuid4().hex+'.private.json'))
                    continue
                pending.unlink()
                if request_id in handled:
                    continue
                handled.add(request_id)
                if not isinstance(request_id,str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,96}',request_id):
                    raise ValueError('Invalid wardrobe request identifier')
                # Heartbeats and the deadline must continue even while a file,
                # context lock or SQLite query stalls. No gameplay mutations
                # are supported on this worker or replayed by its supervisor.
                job=ReadOnlyJob(request_id,lambda request=request:read_only_request(request,state,args.state,context_path,context,run))
            except PermissionError as error:
                # Once claimed, the request must reach the correlated outbox.
                # A denied context/index read used to discard it silently and
                # leave the client waiting until its five-second timeout.
                if request_id in handled:
                    reply = {'id': request_id, 'ok': False, 'result': {},
                             'error': 'Wardrobe metadata could not be read; close and reopen this category after preparation recovers. ' + str(error)[:200]}
            except Exception as error:
                reply = {'id': request_id, 'ok': False, 'result': {}, 'error': str(error)[:350]}
        # Publish a completed read-only reply promptly even after idle. Native
        # mutation transport is separate and is never delayed or retried here.
        time.sleep(.025 if reply is not None else cadence.interval())

if __name__ == '__main__':
    main()
