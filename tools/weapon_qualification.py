"""Explicit disposable-session weapon qualification through existing typed actions.

No firing, target memory writes, direct native calls or game-data fixtures. New
restricted weapons are tested only when their original same-class weapon can be
restored through the qualified GUID swap controller. Unsupported cleanup remains
an explicit per-item blocker. Ordinary launches never run this inventory audit.
"""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import re
import sys
import time

import menu
from pm_runtime import PRIVATE,identity,private_output,read_json,sha256,write_json
from weapon_audit import AuditTransport,Pending,Refused

SCHEMA='ProjectMandy.WeaponQualification'
AMMO=re.compile(r'^Selected weapon (0x[0-9a-fA-F]+) ammo type=(0x[0-9a-fA-F]+) count=(-?\d+)$')
ASYNC={'weapons.audit','weapons.equip','weapons.replace','weapons.setselectedammo'}


def number(value):return int(value,0)if isinstance(value,str)else int(value)


def cleanup_proven(reply):
    """A terminal reply with retained/unknown resources is not safe to advance."""
    final=reply.get('qualification_feature_result')
    if final is None:return True # Explicit immediate refusal/no-submit result.
    if final.get('resources_released')is not True:return False
    swap=final.get('weapon_swap',{})
    return swap.get('active')is not True and swap.get('recovery_pending')is not True


def decide(key,owned,rules,initial):
    if key in owned:return dict(kind='owned',anchor=None)
    rule=rules.get(key)
    if not rule:return dict(kind='blocked',reason='No qualified carry-class definition')
    if rule.get('unrestricted')or rule.get('kind')not in (1,2,3):
        return dict(kind='blocked',reason='No qualified per-item removal/restore path for this carry policy')
    candidates=[old for old in owned if rules.get(old)==rule]
    if not candidates:return dict(kind='blocked',reason='No originally owned same-class anchor; a first grant cannot be undone by the qualified swap controller')
    return dict(kind='swap',anchor=initial if initial in candidates else min(candidates))


def ammo_snapshot(reply,expected):
    if not reply.get('ok'):raise Refused('Original ammunition snapshot is unavailable; no weapon removal permitted')
    match=AMMO.fullmatch(reply.get('message',''))
    if not match or number(match[1])!=expected or not 0<=int(match[3])<=9999:
        raise Refused('Original ammunition response does not match the exact selected weapon and bounded quantity')
    return dict(weapon_key=expected,ammo_type=number(match[2]),quantity=int(match[3]))


def apply_reply(report,job,reply):
    """Advance a journaled phase only after its exact correlated completion."""
    if reply.get('id')!=job['request']['id']:raise Pending('Completion UUID does not match the journaled request')
    context=job['context'];row=next((r for r in report['rows']if r['key']==context.get('key')),None)
    if not cleanup_proven(reply):
        report['recovery_required']=dict(request_id=reply['id'],job_id=reply.get('job_id'),reason='Backend cleanup/ownership is not confirmed')
        raise Pending('Backend retains unknown resources or recovery; no next action submitted')
    if not any(event['request']['id']==reply['id']for event in report.setdefault('events',[])):
        report['events'].append(dict(request=job['request'],context=context,reply=reply))
    step=context['step']
    if step in('inventory','final-inventory'):
        final=reply.get('qualification_feature_result',{});audit=final.get('weapon_audit',{})
        if not reply.get('ok')or audit.get('complete')is not True or not audit.get('outcomes'):
            raise Refused('Complete current-player ownership snapshot is required')
        if step=='inventory':report['inventory']=audit
        else:
            report['final_inventory']=audit
            before=report['inventory']
            owned=lambda value:{number(row['key'])for row in value['outcomes']if row.get('state')=='owned'}
            if (any(audit.get(key)!=before.get(key)for key in('player_lo','player_hi','model','persona'))or owned(audit)!=owned(before)):
                report['recovery_required']=dict(reason='Final actor/inventory differs from the exact original audit snapshot')
                raise Pending('Final original inventory/actor restoration was not confirmed; no new item submitted')
    elif step=='identify':
        selected=reply.get('result',{}).get('weapon_selection',{})
        key=number(selected.get('key',0))
        if not reply.get('ok')or key not in {number(r['key'])for r in report['rows']}:
            raise Refused('Current/requested selection cannot be restored from this exact catalog')
        report['initial_selection']=key
    elif step=='bind':
        if not reply.get('ok'):raise Refused('Current-player validation guard could not be bound')
        report['guard_bound']=True
    elif step=='unbind':
        if not reply.get('ok'):raise Refused('Current-player validation guard did not release')
        report['guard_bound']=False
    elif row is not None:
        row.setdefault('receipts',[]).append(dict(id=reply['id'],job_id=reply.get('job_id'),step=step,ok=bool(reply.get('ok')),message=reply.get('message','')))
        if step=='ammo-read':
            try:row['original_ammo']=ammo_snapshot(reply,row['anchor'])
            except Refused as error:
                row.update(outcome='blocked-original-ammo',blocker=str(error),phase='selection-select',inventory_untouched=True);return
        elif step=='ammo-verify':
            actual=ammo_snapshot(reply,row['anchor'])
            if actual!=row['original_ammo']:raise Pending('Original ammunition differs after cleanup; stop before another item')
            row['ammo_restored']=True
        elif step in ('owned-equip','swap'):
            if reply.get('ok'):
                row['outcome']='inventory-equip-confirmed';row['held_model']='unverified: no qualified held-model observation in this backend'
                if step=='swap':
                    swap=reply.get('qualification_feature_result',{}).get('weapon_swap',{})
                    if (swap.get('verified')is not True or swap.get('new_inventory_verified')is not True or
                        number(swap.get('old_key',0))!=row['anchor']or number(swap.get('selected_key',0))!=number(row['key'])):
                        raise Pending('Replacement receipt does not prove the exact old/new inventory relationship')
                    row['swap_submitted_and_confirmed']=True
            else:
                row['outcome']='blocked-or-failed';row['blocker']=reply.get('message','Backend refused selection')
                swap=reply.get('qualification_feature_result',{}).get('weapon_swap',{})
                if step=='swap'and swap.get('removal_submitted'):
                    if not all(swap.get(field)is True for field in ('old_inventory_restored','old_ammo_restored','old_selection_restored')):
                        raise Pending('A failed replacement removed inventory without complete prior-state restoration')
                else:row['inventory_untouched']=True
                row['phase']='selection-select';return
        elif step=='restore-swap':
            swap=reply.get('qualification_feature_result',{}).get('weapon_swap',{})
            if (not reply.get('ok')or swap.get('verified')is not True or swap.get('new_inventory_verified')is not True or
                number(swap.get('old_key',0))!=number(row['key'])or number(swap.get('selected_key',0))!=row['anchor']):
                raise Pending('Reverse GUID replacement did not confirm restoration; no next item permitted')
            row['inventory_restored']=True
        elif not reply.get('ok'):
            raise Refused(reply.get('message','Qualification operation refused'))
        row['phase']=context['next_phase']
        if row['phase']=='done':row['selection_restored']=True;row['cleanup_complete']=bool(row.get('mode')=='owned'or row.get('inventory_untouched')or(row.get('inventory_restored')and row.get('ammo_restored')))


class Journal(AuditTransport):
    def __init__(self,*args,catalogue_path=None,catalogue_sha=None,**kwargs):
        super().__init__(*args,**kwargs);self.catalogue_path=catalogue_path;self.catalogue_sha=catalogue_sha

    def verify(self):
        super().verify()
        if self.catalogue_path is not None and sha256(self.catalogue_path)!=self.catalogue_sha:
            raise Refused('Catalog bytes changed during qualification; index selection will not retarget')

    def resolve(self,seconds=60):
        job=self.report.get('pending')
        if not job:return None
        deadline=self.clock()+seconds
        while self.clock()<deadline:
            self.verify()
            if job.get('initial')is None:
                try:initial=read_json(self.home/'ui_reply.json')
                except(OSError,ValueError):initial={}
                if initial.get('id')==job['request']['id']:job['initial']=initial;self.save()
            initial=job.get('initial')
            if initial:
                request=job['request'];token=menu.gameplay_job(initial,request['action'],request.get('value',''))
                if token:
                    group='feature_gameplay'if(initial.get('result',{}).get('feature_gameplay')or{}).get('id')==token else'wardrobe_gameplay'
                    try:final=read_json(self.home/('feature_gameplay_reply.json'if group=='feature_gameplay'else'wardrobe_gameplay_reply.json'))
                    except(OSError,ValueError):final={}
                    complete=menu.completed_reply(initial,final)
                    if complete:return dict(complete,qualification_feature_result=final)
                elif initial.get('pending')is not True:return initial
                else:raise Pending('Accepted operation has no correlated completion token; no resend')
            self.sleep(.1)
        raise Pending('Exact qualification UUID remains pending; resume observes it without resending')

    def complete_pending(self,timeout):
        job=self.report.get('pending')
        if job is None:return
        reply=self.resolve(timeout)
        # Keep the original pending UUID if validation/recovery fails. A later
        # --resume may inspect its same completion; it cannot repeat mutation.
        try:apply_reply(self.report,job,reply)
        except BaseException:
            self.save();raise
        self.report['pending']=None;self.save()

    def action(self,action,value='',number=None,context=None,timeout=90):
        self.begin(action,value,number,context);self.complete_pending(timeout)


def audit_catalogue(state,home):
    """Keep unresolved identities in an explicitly selected qualification audit."""
    path=Path(home)/'feature_catalogue.json';catalogue=read_json(path)
    if (state.get('catalog_preparation')or{}).get('mode')!='qualification':return path,catalogue
    from qualify_features import prepared_audit_keys
    audit=Path(home)/'weapon-audit-input.json';keys=prepared_audit_keys(audit,state)
    names={number(row['key']):row.get('label')for row in catalogue.get('entries',[])if row.get('kind')=='weapon'}
    return audit,dict(version=1,build=1794606036,entries=[dict(kind='weapon',key=f'0x{key:08x}',label=names.get(key))for key in keys])


def prepare_report(state,catalogue,fingerprint):
    entries=[row for row in catalogue.get('entries',[])if row.get('kind')=='weapon']
    if catalogue.get('version')!=1 or catalogue.get('build')!=1794606036 or not 0<len(entries)<=4096:
        raise Refused('Bounded supported local weapon catalog required')
    keys=[number(row['key'])for row in entries]
    if len(set(keys))!=len(keys)or any(not 0<key<=0xffffffff for key in keys):raise Refused('Invalid/duplicate weapon identity')
    return dict(schema=SCHEMA,version=1,process=dict(pid=state['pid'],identity=state['identity']),catalogue_sha256=fingerprint,
        qualification_only=True,no_firing=True,pending=None,recovery_required=None,inventory=None,initial_selection=None,
        guard_bound=False,events=[],rows=[dict(key=row['key'],label=row.get('label'),index=index,phase='choose',outcome=None,
            runtime_name=None,name_status='unresolved',cleanup_complete=False)for index,row in enumerate(entries)])


def collect_names(state,qualification,keys):
    """One bounded read-only name batch; equipping need not run a subprocess."""
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
    import appearance_live_probe as live
    from projectmandy_catalog.cached_text import collect as controls
    from weapon_names_probe import check_profiles,primary_label_keys,collect_text
    if not 0<len(keys)<=512:raise Refused('Name batch exceeds512 exact weapon keys')
    if qualification.get('title_sha256')!=live.TITLE_SHA256:raise Refused('Name accessor title profile differs')
    process=live.Process(state);begun=time.monotonic()
    try:
        def read(at,count):
            if time.monotonic()-begun>30:raise Refused('Read-only name batch deadline reached')
            return process.read(at,count)
        reader=live.BudgetReader(read,96<<20,262144);title=number(qualification['title_base']);check_profiles(reader,title)
        sample=controls(reader,title)['controls'];anchors={number(row['key']):row['text']for row in sample if len(row['text'].encode())<=120}
        anchors=dict(list(anchors.items())[:2])
        if len(anchors)!=2:raise Refused('Two qualified cached text controls are not available')
        mapping,scope=primary_label_keys(reader,title,set(keys));capture=collect_text(reader,title,sorted(set(mapping.values())|anchors.keys()),anchors)
        names={}
        for key in keys:
            found={row['text']for row in capture['nodes']if number(row['key'])==mapping[key]and row.get('text_qualified')is True}
            if len(found)==1:names[key]=dict(display_name=next(iter(found)),label_key=f'0x{mapping[key]:08x}',relationship=scope)
        check_profiles(reader,title);process.verify()
        if identity(state['pid'])!=state['identity']:raise Refused('Name snapshot process changed')
        return names
    finally:process.close()


def execute(report,journal,qualification,*,timeout=90,max_items=4096,seconds=600,name_probe=None):
    if report.get('recovery_required'):raise Pending('Resolve recorded cleanup/recovery before resuming this qualification session')
    if report.get('pending'):journal.complete_pending(timeout)
    def action(value,step,*,row=None,next_phase=None,number_value=None):
        context=dict(step=step)
        if row is not None:context.update(key=row['key'],next_phase=next_phase)
        journal.action('set'if number_value is not None else'activate',value,number_value,context,timeout)
    if report['inventory']is None:action('weapons.audit','inventory')
    if report['initial_selection']is None:action('weapons.identify','identify')
    if not report['guard_bound']:action('weapons.auditbind','bind')
    owned={number(row['key'])for row in report['inventory']['outcomes']if row.get('state')=='owned'}
    swap_qualified=qualification.get('weapon_swap_static_contract')is True and qualification.get('weapon_swap_candidate')is True
    rules={number(row['key']):dict(kind=row['kind'],unrestricted=bool(row.get('unrestricted')))for row in qualification.get('weapon_carry_rules',[])}if swap_qualified else{}
    report['swap_qualification']=dict(available=swap_qualified,reason=qualification.get('weapon_swap_reason','Live GUID removal/restoration has not been qualified')if not swap_qualified else'Native backend still performs its own current-process eligibility checks')
    indexes={number(row['key']):row['index']for row in report['rows']};deadline=time.monotonic()+seconds;completed=0
    if name_probe:
        try:
            names={};keys=[number(row['key'])for row in report['rows']]
            for offset in range(0,len(keys),512):names.update(name_probe(keys[offset:offset+512]))
            for row in report['rows']:
                found=names.get(number(row['key']))
                if found:row.update(runtime_name=found['display_name'],name_status='runtime-key-confirmed',name_evidence=found)
            journal.save()
        except Exception as error:report['name_blocker']=str(error);journal.save()
    for row in report['rows']:
        if row['phase']=='done':continue
        if row['phase']=='choose'and(completed>=max_items or time.monotonic()>=deadline):break
        if row['phase']=='choose':
            decision=decide(number(row['key']),owned,rules,report['initial_selection']);row['mode']=decision['kind'];row['anchor']=decision.get('anchor')
            if decision['kind']=='blocked'and not swap_qualified:decision['reason']=report['swap_qualification']['reason']
            if decision['kind']=='blocked':row.update(phase='done',outcome='blocked-cleanup-policy',blocker=decision['reason']);journal.save();completed+=1;continue
            row['phase']='owned-select'if decision['kind']=='owned'else'anchor-select';journal.save()
        while row['phase']!='done':
            phase=row['phase'];target=number(row['key']);anchor=row.get('anchor')
            choices={
                'owned-select':('weapons.item','owned-equip',indexes[target]),
                'anchor-select':('weapons.item','anchor-equip',indexes[anchor]if anchor else 0),
                'target-select':('weapons.item','swap',indexes[target]),
                'restore-select':('weapons.item','restore-swap',indexes[anchor]if anchor else 0),
                'ammo-value':('weapons.ammo','ammo-restore',row.get('original_ammo',{}).get('quantity',0)),
                'selection-select':('weapons.item','selection-equip',indexes[report['initial_selection']])}
            if phase in choices:
                value,next_phase,numeric=choices[phase];action(value,phase,row=row,next_phase=next_phase,number_value=numeric);continue
            actions={
                'owned-equip':('weapons.equip','selection-select'),
                'anchor-equip':('weapons.equip','ammo-read'),
                'ammo-read':('weapons.selectedammo','target-select'),
                'swap':('weapons.replace','restore-select'),
                'restore-swap':('weapons.replace','ammo-value'),
                'ammo-restore':('weapons.setselectedammo','ammo-verify'),
                'ammo-verify':('weapons.selectedammo','selection-select'),
                'selection-equip':('weapons.equip','done')}
            if phase not in actions:raise Refused('Unrecognized journal phase; no mutation submitted')
            value,next_phase=actions[phase];action(value,phase,row=row,next_phase=next_phase)
            if name_probe and phase in('owned-equip','swap')and row.get('outcome')=='inventory-equip-confirmed'and row.get('name_status')!='runtime-key-confirmed':
                try:
                    found=name_probe([target]).get(target)
                    if found:row.update(runtime_name=found['display_name'],name_status='runtime-key-confirmed',name_evidence=found)
                except Exception as error:row['name_blocker']=str(error)
                journal.save() # Read-only naming failure can never bypass cleanup.
        completed+=1
    if report['guard_bound']:action('weapons.auditunbind','unbind')
    action('weapons.audit','final-inventory')
    report['coverage']=dict(total=len(report['rows']),terminal=sum(row['phase']=='done'for row in report['rows']),
        inventory_equip_confirmed=sum(row['outcome']=='inventory-equip-confirmed'for row in report['rows']),
        named=sum(row['name_status']=='runtime-key-confirmed'for row in report['rows']),
        cleanup_confirmed=sum(row.get('cleanup_complete')is True for row in report['rows']),final_inventory_restored=True,held_models_qualified=False,
        scope='Inventory/equip/name evidence only. Blocked items and held-model gaps are not full weapon validation; no firing or save-persistence claim.')
    journal.save();return report['coverage']


def run(args):
    state=read_json(args.state);home=Path(state['native_environment']['SHVI_HOME']);out=private_output(args.out,root=PRIVATE)
    if identity(state['pid'])!=state['identity']or sha256(state['binary'])!=state['binary_sha256']:raise Refused('Owned process/executable differs')
    catalogue_path,catalogue=audit_catalogue(state,home);fingerprint=sha256(catalogue_path)
    if args.resume:
        report=read_json(out)
        if report.get('schema')!=SCHEMA or report.get('version')!=1 or report['process']!=dict(pid=state['pid'],identity=state['identity'])or report['catalogue_sha256']!=fingerprint:
            raise Refused('Resume requires the same owned process generation and catalog bytes')
    else:
        if out.exists():raise Refused('Choose a new qualification ledger or --resume')
        report=prepare_report(state,catalogue,fingerprint);write_json(out,report)
    if not args.execute:return dict(report=str(out),rows=len(report['rows']),executed=False)
    q=read_json(home/'feature_qualification.json')
    if q.get('qualified')is not True or q.get('pid')!=state['pid']or str(q.get('creation_filetime'))!=str(state['identity']['created']):
        raise Refused('Fresh current-process native qualification required')
    journal=Journal(state,home,report,out,catalogue_path=catalogue_path,catalogue_sha=fingerprint)
    return dict(report=str(out),**execute(report,journal,q,timeout=args.timeout,max_items=args.max_items,seconds=args.seconds,
        name_probe=lambda keys:collect_names(state,q,keys)))


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--state',required=True,type=Path);parser.add_argument('--out',required=True,type=Path)
    parser.add_argument('--execute',action='store_true');parser.add_argument('--resume',action='store_true');parser.add_argument('--timeout',type=float,default=90)
    parser.add_argument('--seconds',type=float,default=600);parser.add_argument('--max-items',type=int,default=4096);args=parser.parse_args()
    if not 1<=args.timeout<=120 or not 1<=args.seconds<=3600 or not 1<=args.max_items<=4096:parser.error('Audit bounds: timeout1..120, seconds1..3600, items1..4096')
    try:print(json.dumps(run(args),indent=2));return 0
    except Pending as error:print(json.dumps(dict(pending=True,message=str(error),report=str(args.out))));return 2
    except(Refused,OSError,ValueError)as error:print(json.dumps(dict(refused=True,message=str(error),report=str(args.out))));return 1


if __name__=='__main__':raise SystemExit(main())
