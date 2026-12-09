import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import menu

class GameplayChecks(unittest.TestCase):
    def setUp(self):
        self.initial={'id':'ui-1','ok':True,'pending':True,'completed':False,
                      'result':{'selected':'wardrobe.clear','wardrobe_gameplay':{'id':'job-1','pending':True}}}

    def test_vehicle_primary_waits_for_exact_job_without_claiming_wash_readback(self):
        initial={'id':'ui-wash','ok':True,'pending':True,'result':{'feature_gameplay':{'id':'wash-job','pending':True}}}
        for action in ('vehicle.fix','vehicle.clean','vehicle.controls.stop','vehicle.controls.boost','vehicle.controls.upright'):
            self.assertEqual(menu.gameplay_job(initial,'activate',action),'wash-job')
        final={'id':'wash-job','completed':True,'ok':True,'submitted':True,'verified':False,'message':'Wash requested'}
        result=menu.completed_reply(initial,final)
        self.assertTrue(result['ok']);self.assertFalse(result['result']['feature_gameplay']['verified'])
        self.assertFalse(result['pending']);self.assertIsNone(menu.completed_reply(initial,{**final,'id':'foreign'}))

    def test_only_mutating_activation_waits_for_completion(self):
        self.assertEqual(menu.gameplay_job(self.initial,'activate','wardrobe.clear'),'job-1')
        self.assertEqual(menu.gameplay_job(self.initial,'activate','wardrobe.reset'),'job-1')
        self.assertEqual(menu.gameplay_job(self.initial,'activate',''),'job-1')
        self.assertIsNone(menu.gameplay_job(self.initial,'status',''))
        self.assertIsNone(menu.gameplay_job(self.initial,'activate','wardrobe.cancel'))

    def test_direct_clothing_choice_waits_for_existing_correlated_job(self):
        self.assertEqual(menu.gameplay_job(self.initial,'activate','wardrobe.wear.synthetic-item'),'job-1')
        self.assertEqual(menu.gameplay_job(self.initial,'activate','wardrobe.pick.synthetic-family'),'job-1')
        self.assertIsNone(menu.gameplay_job(self.initial,'activate','wardrobe.open.synthetic-category'))

    def test_stale_and_pending_final_receipts_are_ignored(self):
        self.assertIsNone(menu.completed_reply(self.initial,{'id':'older-job','completed':True}))
        self.assertIsNone(menu.completed_reply(self.initial,{'id':'job-1','completed':False}))

    def test_actual_completion_preserves_request_and_job_identity(self):
        final={'id':'job-1','ok':True,'completed':True,'identity_preserved':True}
        status={'wardrobe_gameplay':{'id':'job-1','pending':False,'stage':'states-confirmed'}}
        result=menu.completed_reply(self.initial,final,status)
        self.assertEqual((result['id'],result['job_id']),('ui-1','job-1'))
        self.assertFalse(result['pending'])
        self.assertEqual(result['result'],status)

    def test_completion_does_not_replay_an_old_active_flow(self):
        self.initial['result']['wardrobe_flow']={'active':True,'stage':'restoring'}
        final={'id':'job-1','ok':True,'completed':True}
        result=menu.completed_reply(self.initial,final)
        self.assertNotIn('wardrobe_flow',result['result'])
        self.assertTrue(result['result']['status_refresh_required'])

    def test_feature_activation_uses_its_own_job_and_ignores_old_wardrobe(self):
        initial={'id':'ui-2','ok':True,'pending':True,'result':{
            'selected':'vehicle.spawn','wardrobe_gameplay':{'id':'old','pending':False},
            'feature_gameplay':{'id':'vehicle-2','pending':True},'catalogue_features':{'active':True}}}
        self.assertEqual(menu.gameplay_job(initial,'activate','vehicle.spawn'),'vehicle-2')
        self.assertEqual(menu.gameplay_job(initial,'activate','weapons.give'),'vehicle-2')
        self.assertIsNone(menu.completed_reply(initial,{'id':'old','completed':True,'ok':True}))
        result=menu.completed_reply(initial,{'id':'vehicle-2','completed':True,'ok':False,'message':'Model unavailable'})
        self.assertEqual(result['job_id'],'vehicle-2')
        self.assertFalse(result['ok'])
        self.assertFalse(result['result']['feature_gameplay']['pending'])
        self.assertNotIn('catalogue_features',result['result'])

    def test_inventory_audit_waits_for_its_own_readonly_result(self):
        initial={'id':'ui-audit','ok':True,'pending':True,'result':{
            'selected':'weapons.audit','feature_gameplay':{'id':'audit-job','pending':True},
            'catalogue_features':{'active':True}}}
        self.assertEqual(menu.gameplay_job(initial,'activate','weapons.audit'),'audit-job')
        self.assertIsNone(menu.completed_reply(initial,{'id':'older-grant','completed':True,'ok':True}))
        audit={'complete':True,'owned':2,'absent':1,'scope':'read-only'}
        final={'id':'audit-job','completed':True,'ok':True,'confirmed':2,'weapon_audit':audit,
               'weapon_grants':{'attempted':3,'unconfirmed':2}}
        result=menu.completed_reply(initial,final)
        self.assertEqual(result['weapon_audit'],audit)
        self.assertEqual(result['weapon_grants'],final['weapon_grants'])
        self.assertEqual(result['job_id'],'audit-job')
        self.assertFalse(result['pending'])

    def test_weapon_replacement_keeps_its_own_completion_and_recovery_receipt(self):
        initial={'id':'ui-swap','ok':True,'pending':True,'result':{
            'feature_gameplay':{'id':'swap-job','pending':True},
            'catalogue_features':{'active':True}}}
        self.assertEqual(menu.gameplay_job(initial,'activate','weapons.replace'),'swap-job')
        self.assertIsNone(menu.completed_reply(initial,{'id':'old-grant','completed':True,'ok':True}))
        self.assertIsNone(menu.completed_reply(initial,{'id':'swap-job','completed':False}))
        recovery={'removal_submitted':True,'old_inventory_restored':True,
                  'old_ammo_restored':True,'old_selection_restored':True,'verified':False}
        final={'id':'swap-job','completed':True,'ok':False,'weapon_swap':recovery,
               'weapon_grants':{'attempted':158,'unconfirmed':116}}
        result=menu.completed_reply(initial,final)
        self.assertFalse(result['ok'])
        self.assertFalse(result['pending'])
        self.assertEqual(result['job_id'],'swap-job')
        self.assertEqual(result['weapon_swap'],recovery)
        self.assertEqual(result['weapon_grants'],final['weapon_grants'])

    def test_armor_clothing_operation_joins_the_wardrobe_receipt(self):
        self.assertEqual(menu.gameplay_job(self.initial,'activate','armor.apply'),'job-1')

    def test_protective_armor_waits_for_its_own_actual_result(self):
        initial={'id':'ui-armor','ok':True,'pending':True,'result':{
            'selected':'armor.equip','feature_gameplay':{'id':'armor-job','pending':True},
            'owned_armor':{'active':True,'protective_verified':False}}}
        self.assertEqual(menu.gameplay_job(initial,'activate','armor.equip'),'armor-job')
        final={'id':'armor-job','completed':True,'ok':False,'equipped_verified':True,
               'protective_verified':False,'message':'Equipped; no protective capacity'}
        result=menu.completed_reply(initial,final)
        self.assertFalse(result['ok'])
        self.assertTrue(result['equipped_verified'])
        self.assertFalse(result['protective_verified'])
        self.assertNotIn('owned_armor',result['result'])

if __name__=='__main__':unittest.main()
