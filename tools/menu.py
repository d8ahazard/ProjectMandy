"""Send a supported action to the owned Project Mandy in-game menu."""
import argparse
import json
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

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=('open','close','page','select','activate','up','down','left','right','back','status','set'))
    parser.add_argument('value',nargs='?',default='')
    parser.add_argument('--number',type=float)
    parser.add_argument('--state',default=str(PRIVATE/'latest.json'))
    parser.add_argument('--timeout',type=float,default=10)
    args=parser.parse_args()
    state=read_json(args.state)
    if identity(state['pid'])!=state['identity']:raise SystemExit('Owned game is not running')
    home=Path(state['native_environment']['SHVI_HOME'])
    pending=home/'ui_request.json'
    if pending.exists():raise SystemExit('A previous UI request is still pending')
    request={'id':uuid.uuid4().hex,'action':args.action,'value':args.value}
    if args.number is not None:request['number']=args.number
    write_json(pending,request)
    end=time.monotonic()+max(.1,min(args.timeout,30))
    initial=None
    reply_file='wardrobe_gameplay_reply.json'
    while time.monotonic()<end:
        if identity(state['pid'])!=state['identity']:raise SystemExit('Game ended before the reply')
        try:
            if initial is None:
                reply=read_json(home/'ui_reply.json')
                if reply.get('id')==request['id']:
                    if not gameplay_job(reply,args.action,args.value):
                        print(json.dumps(reply,indent=2));return 2 if reply.get('pending') else 0 if reply.get('ok') else 1
                    initial=reply
                    if (reply.get('result',{}).get('feature_gameplay') or {}).get('id')==gameplay_job(reply,args.action,args.value):
                        reply_file='feature_gameplay_reply.json'
            else:
                final=read_json(home/reply_file)
                try:status=read_json(home/'ui_status.json')
                except (FileNotFoundError,PermissionError,ValueError):status=None
                reply=completed_reply(initial,final,status)
                if reply:
                    print(json.dumps(reply,indent=2));return 0 if reply.get('ok') else 1
        except (FileNotFoundError,PermissionError,ValueError):pass
        time.sleep(.1)
    print(json.dumps(initial or {'id':request['id'],'pending':True,'message':'Waiting for game-ready script; request was not resubmitted'}))
    return 2

if __name__=='__main__':raise SystemExit(main())
