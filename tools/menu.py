"""Send a supported action to the owned Project Mandy in-game menu."""
import argparse
import json
import os
from pathlib import Path
import time
import uuid
from pm_runtime import PRIVATE, identity, read_json, write_json

GAMEPLAY_ACTIONS={'wardrobe.preview','wardrobe.apply','wardrobe.restore','wardrobe.reset','wardrobe.clear','armor.apply'}
FEATURE_ACTIONS={'weapons.give','weapons.giveall','weapons.audit','weapons.replace','weapons.equip','weapons.setselectedammo','vehicle.spawn','vehicle.fix','vehicle.clean','vehicle.controls.stop','vehicle.controls.boost','vehicle.controls.upright','armor.equip','armor.profile'}

def gameplay_job(reply, action, value):
    result=reply.get('result') or {}
    selected=value or result.get('selected')
    clothing_choice=isinstance(selected,str) and selected.startswith(('wardrobe.wear.','wardrobe.pick.'))
    weapon_choice=isinstance(selected,str) and selected.startswith(('weapons.select.','vehicle.select.'))
    if action!='activate' or (selected not in GAMEPLAY_ACTIONS|FEATURE_ACTIONS and not clothing_choice and not weapon_choice) or not reply.get('ok') or not reply.get('pending'):
        return None
    group='feature_gameplay' if selected in FEATURE_ACTIONS or weapon_choice else 'wardrobe_gameplay'
    job=(result.get(group) or {}).get('id')
    return job if isinstance(job,str) and job else None

def completed_reply(initial, final, status=None):
    initial_result=initial.get('result') or {}
    group=next((name for name in ('wardrobe_gameplay','feature_gameplay')
                if (initial_result.get(name) or {}).get('pending') is True and initial_result[name].get('id')==final.get('id')),None)
    if group is None or final.get('completed') is not True:
        return None
    job=initial_result[group]['id']
    result=initial.get('result') or {}
    if status and (status.get(group) or {}).get('id')==job and not status[group].get('pending'):
        result=status
    else:
        result={**result,group:{**(result.get(group) or {}),
                'pending':False,'verified':bool(final.get('verified',final.get('ok'))),
                'stage':'states-confirmed' if final.get('verified',final.get('ok')) else 'completed-without-verification',
                'message':final.get('message',''),'confirmed':final.get('confirmed',0)}}
        # The immutable job result can arrive before the next status commit.
        # Do not present the initial workflow/body snapshot as its final state.
        if group=='wardrobe_gameplay':
            result.pop('wardrobe_flow',None)
            result.pop('body_detail',None)
        else:
            result.pop('catalogue_features',None)
            result.pop('owned_armor',None)
            result.pop('armor_profile',None)
        result['status_refresh_required']=True
    return {**final,'id':initial['id'],'job_id':job,'pending':False,'result':result}

def _owned_home(state):
    if identity(state['pid']) != state['identity']:
        raise ValueError('Owned game is not running')
    environment = state.get('native_environment') or state.get('explicit_env') or {}
    return Path(environment['SHVI_HOME'])


def _read_reply(path):
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError('Menu reply exceeds its size limit')
    return read_json(path)


def poll(state, request_id, action, value='', timeout=0):
    """Observe only this request. A pending result never submits another action."""
    home = _owned_home(state)
    end = time.monotonic() + max(0, min(float(timeout), 30))
    initial = None
    while True:
        _owned_home(state)
        try:
            reply = _read_reply(home / 'ui_reply.json')
            if reply.get('id') == request_id:
                job = gameplay_job(reply, action, value)
                if not job:
                    return reply
                initial = reply
                group = 'feature_gameplay' if (reply.get('result', {}).get('feature_gameplay') or {}).get('id') == job else 'wardrobe_gameplay'
                final = _read_reply(home / (group + '_reply.json'))
                try:
                    status = _read_reply(home / 'ui_status.json')
                except (FileNotFoundError, PermissionError, ValueError):
                    status = None
                completed = completed_reply(initial, final, status)
                if completed:
                    return completed
        except (FileNotFoundError, PermissionError, ValueError):
            pass
        if time.monotonic() >= end:
            return initial or {'id': request_id, 'pending': True, 'message': 'Waiting for game-ready script; request was not resubmitted'}
        time.sleep(min(.1, max(0, end - time.monotonic())))


def call(state, action, value='', *, number=None, timeout=10, request_id=None, expected_actor=None):
    """Submit once using an exclusive atomic publish, then follow the same ID."""
    if action not in ('open','close','page','select','activate','up','down','left','right','back','status','set','search'):
        raise ValueError('Unsupported menu action')
    home = _owned_home(state)
    request_id = request_id or uuid.uuid4().hex
    if not isinstance(request_id, str) or not 1 <= len(request_id) <= 128 or not all(c.isalnum() or c in '-_' for c in request_id):
        raise ValueError('Invalid request identity')
    request = {'id': request_id, 'action': action, 'value': value}
    if number is not None:
        request['number'] = number
    if expected_actor is not None:
        if action != 'activate' or value != 'player.heal' or not isinstance(expected_actor, dict) or set(expected_actor) != {'low', 'high', 'revision'}:
            raise ValueError('Unsupported actor precondition')
        if not all(isinstance(v, str) and v.isascii() and v.isdecimal() and len(v) <= 20 for v in expected_actor.values()):
            raise ValueError('Invalid actor precondition')
        request['expected_actor'] = dict(expected_actor)
    pending = home / 'ui_request.json'
    temporary = home / ('.ui-' + uuid.uuid4().hex + '.tmp')
    try:
        with temporary.open('x', encoding='utf-8') as stream:
            json.dump(request, stream, allow_nan=False)
            stream.flush()
            os.fsync(stream.fileno())
        _owned_home(state)
        try:
            # Hard-link publication is exclusive and does not expose a partial JSON file.
            os.link(temporary, pending)
        except FileExistsError as error:
            raise ValueError('A previous UI request is still pending') from error
    finally:
        temporary.unlink(missing_ok=True)
    return poll(state, request_id, action, value, timeout)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=('open','close','page','select','activate','up','down','left','right','back','status','set','search'))
    parser.add_argument('value',nargs='?',default='')
    parser.add_argument('--number',type=float)
    parser.add_argument('--state',default=str(PRIVATE/'latest.json'))
    parser.add_argument('--timeout',type=float,default=10)
    parser.add_argument('--request-id', help='Correlate one submission; use poll() to observe pending work')
    args=parser.parse_args()
    state=read_json(args.state)
    try:
        reply=call(state,args.action,args.value,number=args.number,timeout=args.timeout,request_id=args.request_id)
    except (ValueError,OSError) as error:
        raise SystemExit(str(error)) from error
    print(json.dumps(reply,indent=2))
    return 2 if reply.get('pending') else 0 if reply.get('ok') else 1

if __name__=='__main__':raise SystemExit(main())
