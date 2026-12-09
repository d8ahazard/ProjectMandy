"""Original synthetic audit state machine; never opens a process or fires."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import weapon_qualification as q


def report():
    return q.prepare_report(dict(pid=7,identity=dict(created=9,image='invented.exe')),
        dict(version=1,build=1794606036,entries=[dict(kind='weapon',key=hex(key),label='Invented '+str(key))for key in (1,2,9)]),'invented')


class FakeJournal:
    def __init__(self,value):self.report=value;self.calls=[];self.owned={1,9};self.current=9;self.ammo=37;self.selected=0;self.ammo_target=0
    def save(self):pass
    def action(self,action,value,number,context,timeout):
        self.calls.append((action,value,number,dict(context)));step=context['step'];ident=str(len(self.calls));reply=dict(id=ident,ok=True,result={},message='Invented completion')
        if value=='weapons.item':self.selected=number
        if value=='weapons.ammo':self.ammo_target=number
        if step in('inventory','final-inventory'):reply['qualification_feature_result']=dict(resources_released=True,weapon_audit=dict(complete=True,
            player_lo='7',player_hi='0',model='111',persona='222',outcomes=[dict(key=hex(key),state='owned'if key in self.owned else'absent')for key in(1,2,9)]))
        if step=='identify':reply['result']=dict(weapon_selection=dict(key=str(self.current),index=2))
        if step in('owned-equip','anchor-equip','selection-equip'):
            self.current=(1,2,9)[self.selected];reply['qualification_feature_result']=dict(resources_released=True)
        if step in('ammo-read','ammo-verify'):reply['message']=f'Selected weapon 0x1 ammo type=0x1f5 count={self.ammo}'
        if step in('swap','restore-swap'):
            old,new=(1,2)if step=='swap'else(2,1);self.owned.remove(old);self.owned.add(new);self.current=new;self.ammo=120
            reply['qualification_feature_result']=dict(resources_released=True,weapon_swap=dict(active=False,recovery_pending=False,verified=True,
                new_inventory_verified=True,old_key=str(old),selected_key=str(new),removal_submitted=True))
        if step=='ammo-restore':self.ammo=self.ammo_target;reply['qualification_feature_result']=dict(resources_released=True)
        q.apply_reply(self.report,dict(request=dict(id=ident,action=action,value=value),context=context),reply)


class QualificationTests(unittest.TestCase):
    def test_restricted_item_is_reverse_swapped_and_ammo_selection_restored(self):
        value=report();journal=FakeJournal(value);qualification=dict(weapon_swap_static_contract=True,weapon_swap_candidate=True,
            weapon_carry_rules=[dict(key=hex(key),kind=2 if key in(1,2)else 1,unrestricted=False)for key in(1,2,9)])
        result=q.execute(value,journal,qualification)
        self.assertEqual(journal.owned,{1,9});self.assertEqual(journal.current,9);self.assertEqual(journal.ammo,37)
        self.assertEqual([call[1]for call in journal.calls].count('weapons.replace'),2)
        self.assertEqual(result['inventory_equip_confirmed'],3);self.assertEqual(result['cleanup_confirmed'],3)
        self.assertFalse(result['held_models_qualified']);self.assertFalse(value['guard_bound'])

    def test_no_cleanup_path_is_explicit_not_an_unsafe_first_grant(self):
        value=report();journal=FakeJournal(value);result=q.execute(value,journal,{})
        row=value['rows'][1];self.assertEqual(row['outcome'],'blocked-cleanup-policy')
        self.assertNotIn('weapons.give',[call[1]for call in journal.calls]);self.assertEqual(journal.owned,{1,9})
        self.assertEqual(result['terminal'],3)

    def test_readonly_name_failure_never_bypasses_reverse_swap_cleanup(self):
        value=report();journal=FakeJournal(value);qualification=dict(weapon_swap_static_contract=True,weapon_swap_candidate=True,
            weapon_carry_rules=[dict(key=hex(key),kind=2 if key in(1,2)else 1,unrestricted=False)for key in(1,2,9)])
        def failing_names(keys):
            if len(keys)==1:raise ValueError('Invented text bank not resident')
            return {}
        result=q.execute(value,journal,qualification,name_probe=failing_names)
        self.assertEqual(journal.owned,{1,9});self.assertEqual(journal.ammo,37);self.assertEqual(journal.current,9)
        self.assertTrue(result['final_inventory_restored']);self.assertEqual(result['named'],0)

    def test_static_proof_does_not_enable_a_live_failed_removal_path(self):
        value=report();journal=FakeJournal(value);q.execute(value,journal,dict(weapon_swap_static_contract=True,weapon_swap_candidate=False,
            weapon_swap_reason='Removal transaction did not remove its captured GUID',weapon_carry_rules=[dict(key=hex(key),kind=2,unrestricted=False)for key in(1,2)]))
        self.assertFalse(value['swap_qualification']['available']);self.assertNotIn('weapons.replace',[call[1]for call in journal.calls])
        self.assertEqual(value['rows'][1]['blocker'],'Removal transaction did not remove its captured GUID')

    def test_final_inventory_change_is_not_successful_cleanup(self):
        value=report();value['inventory']=dict(complete=True,player_lo='7',player_hi='0',model='111',persona='222',outcomes=[dict(key='0x1',state='owned')])
        reply=dict(id='one',ok=True,qualification_feature_result=dict(resources_released=True,weapon_audit=dict(value['inventory'],outcomes=[dict(key='0x2',state='owned')])))
        with self.assertRaises(q.Pending):q.apply_reply(value,dict(request=dict(id='one'),context=dict(step='final-inventory')),reply)
        self.assertTrue(value['recovery_required'])

    def test_retained_backend_resources_stop_before_advancing(self):
        value=report();row=value['rows'][1];row['phase']='swap';context=dict(step='swap',key='0x2',next_phase='restore-select')
        with self.assertRaises(q.Pending):q.apply_reply(value,dict(request=dict(id='one'),context=context),
            dict(id='one',ok=True,qualification_feature_result=dict(resources_released=False)))
        self.assertEqual(row['phase'],'swap');self.assertTrue(value['recovery_required'])

    def test_failed_removal_without_complete_rollback_stops(self):
        value=report();row=value['rows'][1];row['anchor']=1;row['phase']='swap';job=dict(request=dict(id='one'),context=dict(step='swap',key='0x2',next_phase='restore-select'))
        with self.assertRaises(q.Pending):q.apply_reply(value,job,dict(id='one',ok=False,
            qualification_feature_result=dict(resources_released=True,weapon_swap=dict(removal_submitted=True,old_inventory_restored=True,old_ammo_restored=False))))
        self.assertEqual(row['phase'],'swap')

    def test_ammo_and_completion_identity_are_exact(self):
        with self.assertRaises(q.Refused):q.ammo_snapshot(dict(ok=True,message='Selected weapon 0x2 ammo type=0x1f5 count=37'),1)
        value=report()
        with self.assertRaises(q.Pending):q.apply_reply(value,dict(request=dict(id='one'),context=dict(step='identify')),dict(id='other',ok=True))

    def test_timeout_resume_observes_same_uuid_without_resubmitting(self):
        state=dict(pid=7,identity=dict(created=9,image='invented'));clock=[0.]
        with tempfile.TemporaryDirectory()as td,mock.patch.object(q.Journal,'verify'):
            value=report();journal=q.Journal(state,td,value,Path(td)/'ledger.json',clock=lambda:clock[0],sleep=lambda delta:clock.__setitem__(0,clock[0]+delta))
            journal.begin('activate','weapons.equip',context=dict(step='owned-equip',key='0x1',next_phase='selection-select'));ident=value['pending']['request']['id']
            with self.assertRaises(q.Pending):journal.complete_pending(.2)
            self.assertEqual(value['pending']['request']['id'],ident)
            with self.assertRaises(q.Pending):journal.begin('activate','weapons.equip')


if __name__=='__main__':unittest.main()
