"""Explicit, resumable load/equip/name audit; never fires or runs at launch.

Use a disposable checkpoint. Each accepted request is journaled before submission;
timeouts remain pending and are only resolved by that exact UUID on --resume.
No game assets, catalogues, saved coordinates or native tables are included.
"""
from __future__ import annotations
import argparse, hashlib, json, sys, time, uuid
from pathlib import Path
import menu
from pm_runtime import PRIVATE, private_output, identity, read_json, write_json, sha256

TERMINAL={'equipped','invalid','blocked-carry-policy','blocked-carry-conflict','grant-failed','equip-failed','actor-changed'}
class Pending(RuntimeError):pass
class Refused(RuntimeError):pass

def new_report(state,catalogue,catalogue_sha):
    rows=[r for r in catalogue.get('entries',[]) if r.get('kind')=='weapon']
    if catalogue.get('version')!=1 or catalogue.get('build')!=1794606036 or not 0<len(rows)<=4096:raise Refused('Unsupported bounded weapon catalogue')
    keys=[r['key'] for r in rows]
    if len(set(keys))!=len(keys):raise Refused('Duplicate weapon key')
    if any(not isinstance(key,str) or not 0<int(key,0)<=0xffffffff for key in keys):raise Refused('Invalid weapon key')
    return {'schema':'ProjectMandy.WeaponAudit1','process':{'pid':state['pid'],'identity':state['identity']},'catalogue_sha256':catalogue_sha,
            'no_firing':True,'disposable_save_required':True,'pending':None,'inventory':None,'initial_selection':None,'restoration':None,
            'guard_bound':False,
            'reserved_carry_keys':[],
            'rows':[{'key':r['key'],'label':r['label'],'index':i,'phase':'ready','outcome':None,'name':'not-probed'} for i,r in enumerate(rows)]}

def carry_decision(key,owned,qualified,reserved=()):
    if key in owned:return 'owned'
    if key in reserved:return 'blocked-carry-policy'
    if not qualified.get('weapon_swap_static_contract'):return 'blocked-carry-policy'
    rules={int(r['key'],0):r for r in qualified.get('weapon_carry_rules',[])};wanted=rules.get(key)
    if not wanted:return 'blocked-carry-policy'
    if wanted.get('unrestricted') is True:return 'empty-or-unrestricted'
    for old in owned|set(reserved):
        rule=rules.get(old)
        if not rule:return 'blocked-carry-policy'
        if not rule.get('unrestricted') and rule.get('kind')==wanted.get('kind'):
            return 'blocked-carry-conflict'  # Removal is deliberately NOT qualified.
    return 'empty-or-unrestricted'

class AuditTransport:
    def __init__(self,state,home,report,path,clock=time.monotonic,sleep=time.sleep):self.state,self.home,self.report,self.path,self.clock,self.sleep=state,Path(home),report,Path(path),clock,sleep
    def verify(self):
        if identity(self.state['pid'])!=self.state['identity']:raise Refused('Exact process generation changed; audit will not retarget')
    def save(self):write_json(self.path,self.report)
    def begin(self,action,value='',number=None,context=None):
        self.verify()
        if self.report.get('pending'):raise Pending('Resolve the journaled request before another action')
        if (self.home/'ui_request.json').exists():raise Pending('Another menu request is pending; no request submitted')
        request={'id':uuid.uuid4().hex,'action':action,'value':value}
        if number is not None:request['number']=number
        self.report['pending']={'request':request,'context':context or {},'initial':None,'submission':'journaled'};self.save()
        # A crash after this journal write must never authorize automatic resubmit.
        write_json(self.home/'ui_request.json',request)
        self.report['pending']['submission']='submitted';self.save()
    def resolve(self,seconds=60):
        job=self.report.get('pending')
        if not job:return None
        request=job['request'];end=self.clock()+seconds
        while self.clock()<end:
            self.verify()
            if job.get('initial') is None:
                try:reply=read_json(self.home/'ui_reply.json')
                except (OSError,ValueError):reply={}
                if reply.get('id')==request['id']:job['initial']=reply;self.save()
            initial=job.get('initial')
            if initial:
                feature=menu.gameplay_job(initial,request['action'],request.get('value',''))
                if not feature:return initial
                try:final=read_json(self.home/'feature_gameplay_reply.json')
                except (OSError,ValueError):final={}
                complete=menu.completed_reply(initial,final)
                if complete:return {**complete,'audit_feature_result':final}
            self.sleep(.1)
        raise Pending('Exact journaled request remains pending; do not submit it again')

def settle(report,reply):
    pending=report['pending'];context=pending['context'];kind=context.get('kind');result=reply.get('result') or {};final=reply.get('audit_feature_result') or {}
    if kind=='inventory':
        audit=final.get('weapon_audit') or result.get('weapon_audit') or {}
        if not reply.get('ok') or not audit.get('complete') or not audit.get('outcomes'):raise Refused('Complete read-only ownership audit is required')
        report['inventory']=audit
    elif kind=='identify':
        selection=result.get('weapon_selection') or {}
        key=selection.get('key',selection.get('selected_key'));index=selection.get('index',selection.get('selected_index'))
        if reply.get('ok') and key and isinstance(index,int):report['initial_selection']={'key':key,'index':index}
        else:report['initial_selection']={'unavailable':True,'message':reply.get('message','Held weapon not indexed')}
    elif kind=='restore':report['restoration']={'ok':bool(reply.get('ok')),'message':reply.get('message'),'id':reply['id']}
    elif kind=='guard':report['guard_bound']=bool(reply.get('ok')) and context.get('enabled',False)
    elif kind in ('grant','equip'):
        row=next(r for r in report['rows'] if r['key']==context['key']);row.setdefault('receipts',[]).append({'phase':kind,'id':reply['id'],'job_id':reply.get('job_id'),'ok':bool(reply.get('ok')),'message':reply.get('message')})
        row['phase']='equip' if kind=='grant' and reply.get('ok') else 'done'
        if not reply.get('ok'):row['outcome']=kind+'-failed'
        elif kind=='equip':row['outcome']='equipped'
    report['pending']=None

def run(args):
    state=read_json(args.state);home=Path(state['native_environment']['SHVI_HOME']);out=private_output(args.out,root=PRIVATE)
    if identity(state['pid'])!=state['identity'] or sha256(state['binary'])!=state['binary_sha256']:raise Refused('Owned executable identity/hash differs')
    catalogue_path=home/'feature_catalogue.json';catalogue=read_json(catalogue_path);fingerprint=sha256(catalogue_path)
    if args.resume:
        report=read_json(out)
        if report.get('schema')!='ProjectMandy.WeaponAudit1' or report['process']!={'pid':state['pid'],'identity':state['identity']} or report['catalogue_sha256']!=fingerprint:raise Refused('Resume requires the same process and exact catalogue')
    else:
        if out.exists():raise Refused('Choose a new report or --resume')
        report=new_report(state,catalogue,fingerprint);write_json(out,report)
    if not args.execute:return {'report':str(out),'rows':len(report['rows']),'executed':False,'instruction':'Use --resume --execute only with a disposable checkpoint'}
    q=read_json(home/'feature_qualification.json')
    if q.get('pid')!=state['pid'] or str(q.get('creation_filetime'))!=str(state['identity']['created']) or not q.get('qualified'):raise Refused('Fresh process-bound feature qualification required')
    transport=AuditTransport(state,home,report,out)
    def action(action,value='',number=None,context=None):
        transport.begin(action,value,number,context);reply=transport.resolve(args.timeout);settle(report,reply);transport.save()
        if not reply.get('ok') and (context or {}).get('kind') not in ('grant','equip','identify','restore'):raise Refused(reply.get('message','Action refused'))
        return reply
    if report.get('pending'):settle(report,transport.resolve(args.timeout));transport.save()
    if report['inventory'] is None:action('activate','weapons.audit',context={'kind':'inventory'})
    action('activate','weapons.auditbind',context={'kind':'guard','enabled':True})
    if report['initial_selection'] is None:action('activate','weapons.identify',context={'kind':'identify'})
    owned={int(r['key'],0) if isinstance(r['key'],str) and r['key'].startswith('0x') else int(r['key']) for r in report['inventory']['outcomes'] if r.get('state')=='owned'}
    for row in report['rows']:
        if row['outcome'] in TERMINAL and (row['outcome']!='equipped' or row['name'] not in ('not-probed','probing')):continue
        ident=int(row['key'],0)
        if row['phase']=='ready':
            reserved={int(key,0) for key in report.setdefault('reserved_carry_keys',[])}
            decision=carry_decision(ident,owned,q,reserved)
            if decision.startswith('blocked-'):row.update(outcome=decision,phase='done',name='not-probed: carry policy blocked');transport.save();continue
            action('set','weapons.item',row['index'])
            if decision=='owned':row['phase']='equip';transport.save()
            else:
                # Reserve this class BEFORE dispatch: a failed readback can
                # still be followed by late inventory appearance. A later row
                # must not assume that class remains empty.
                report['reserved_carry_keys'].append(row['key']);transport.save()
                action('activate','weapons.give',context={'kind':'grant','key':row['key']})
        if row['phase']=='equip':
            action('set','weapons.item',row['index']);action('activate','weapons.equip',context={'kind':'equip','key':row['key']})
            if row['outcome']=='equipped':owned.add(ident)
        # Name collection uses an existing qualified read-only text probe. No
        # invented display name or firing-based verification is substituted.
        if args.name_anchors and row['outcome']=='equipped' and row['name'] in ('not-probed','probing'):
            import subprocess
            row['name']='probing';transport.save()
            single=out.parent/(out.stem+'-'+row['key'][2:]+'.catalogue.private.json');write_json(single,{**catalogue,'entries':[catalogue['entries'][i] for i in range(len(catalogue['entries'])) if catalogue['entries'][i].get('kind')=='weapon' and catalogue['entries'][i]['key']==row['key']]})
            names=out.parent/(out.stem+'-'+row['key'][2:]+'-'+uuid.uuid4().hex+'.names.private.json')
            try:result=subprocess.run([sys.executable,str(Path(__file__).with_name('weapon_names_probe.py')),'--state',str(args.state),'--catalogue',str(single),'--anchors',str(args.name_anchors),'--locale',args.locale,'--out',str(names)],capture_output=True,text=True,timeout=120)
            except subprocess.TimeoutExpired:row['name']='unresolved: read-only text probe timeout';transport.save();continue
            named=read_json(names).get('rows',[]) if result.returncode==0 and names.exists() else []
            exact=[r for r in named if int(r['key'],0)==ident and r.get('runtime_text_verified') is True and r.get('display_name')]
            row['name']='captured' if len(exact)==1 else 'unresolved'
            if len(exact)==1:row['display_name']=exact[0]['display_name']
            row['name_report']=str(names);row['name_probe_message']=(result.stdout+result.stderr)[-1000:];transport.save()
        elif row['outcome']=='equipped' and row['name']=='not-probed':row['name']='unavailable: no qualified text controls supplied';transport.save()
    initial=report['initial_selection']
    if report['restoration'] is None and initial and not initial.get('unavailable'):
        action('set','weapons.item',initial['index']);action('activate','weapons.equip',context={'kind':'restore'})
    action('activate','weapons.auditunbind',context={'kind':'guard','enabled':False})
    report['coverage']={'total':len(report['rows']),'terminal':sum(r['outcome'] in TERMINAL for r in report['rows']),'equipped':sum(r['outcome']=='equipped' for r in report['rows']),'no_firing':True,'limitations':'Blocked/failed rows are coverage gaps, never successful weapon validation; save persistence untested'};transport.save()
    return {'report':str(out),**report['coverage']}

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--state',type=Path,required=True);parser.add_argument('--out',type=Path,required=True);parser.add_argument('--resume',action='store_true');parser.add_argument('--execute',action='store_true');parser.add_argument('--timeout',type=float,default=60);parser.add_argument('--name-anchors',type=Path);parser.add_argument('--locale',default='en-US');args=parser.parse_args()
    try:print(json.dumps(run(args),indent=2));return 0
    except Pending as error:print(json.dumps({'pending':True,'message':str(error),'report':str(args.out)}));return 2
    except (Refused,OSError,ValueError) as error:print(json.dumps({'refused':True,'message':str(error),'report':str(args.out)}));return 1
if __name__=='__main__':raise SystemExit(main())
