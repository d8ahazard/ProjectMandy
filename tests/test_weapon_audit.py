"""Synthetic resumability and classification tests; no process/native interaction."""
from pathlib import Path
import json,sys,tempfile,unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import weapon_audit as audit
import feature_catalogue as catalog

class AuditTests(unittest.TestCase):
    def test_every_discovered_entry_is_retained(self):
        state={'pid':1,'identity':{'image':'synthetic.exe','created':2}}
        report=audit.new_report(state,{'version':1,'build':1794606036,'entries':[{'kind':'weapon','key':'0x1','label':'Synthetic A'},{'kind':'weapon','key':'0x2','label':'Synthetic B'}]},'sha')
        self.assertEqual(len(report['rows']),2);self.assertTrue(report['no_firing']);self.assertTrue(all(r['outcome'] is None for r in report['rows']))
    def test_unknown_or_conflicting_carry_class_is_not_removed(self):
        self.assertEqual(audit.carry_decision(2,{1},{}),'blocked-carry-policy')
        q={'weapon_swap_static_contract':True,'weapon_carry_rules':[{'key':'0x1','kind':2,'unrestricted':False},{'key':'0x2','kind':2,'unrestricted':False}]}
        self.assertEqual(audit.carry_decision(2,{1},q),'blocked-carry-conflict')
        self.assertEqual(audit.carry_decision(1,{1},q),'owned')
        self.assertEqual(audit.carry_decision(2,set(),q),'empty-or-unrestricted')
        self.assertEqual(audit.carry_decision(2,set(),q,{1}),'blocked-carry-conflict')
        self.assertEqual(audit.carry_decision(2,set(),q,{2}),'blocked-carry-policy')
    def test_timeout_journal_is_resolved_without_resubmission(self):
        state={'pid':7,'identity':{'created':9,'image':'synthetic'}};clock=[0.]
        with tempfile.TemporaryDirectory() as directory,patch.object(audit,'identity',return_value=state['identity']):
            home=Path(directory);report={'pending':None};transport=audit.AuditTransport(state,home,report,home/'ledger.json',clock=lambda:clock[0],sleep=lambda delta:clock.__setitem__(0,clock[0]+delta))
            transport.begin('activate','weapons.equip',context={'kind':'equip','key':'0x1'});request=json.loads((home/'ui_request.json').read_text());ident=request['id']
            with self.assertRaises(audit.Pending):transport.resolve(.2)
            with self.assertRaises(audit.Pending):transport.begin('activate','weapons.equip')
            self.assertEqual(json.loads((home/'ui_request.json').read_text())['id'],ident)
            (home/'ui_reply.json').write_text(json.dumps({'id':ident,'ok':True,'pending':False,'result':{}}))
            self.assertEqual(transport.resolve(.2)['id'],ident)
    def test_identify_uses_plugin_status_keys(self):
        report={'pending':{'context':{'kind':'identify'}},'initial_selection':None}
        audit.settle(report,{'id':'one','ok':True,'result':{'weapon_selection':{'key':'0x1','index':3}}})
        self.assertEqual(report['initial_selection'],{'key':'0x1','index':3})
    def test_grant_receipt_does_not_establish_equipped(self):
        report={'pending':{'context':{'kind':'grant','key':'0x1'}},'rows':[{'key':'0x1','phase':'ready','outcome':None}]}
        audit.settle(report,{'id':'one','ok':True});self.assertEqual(report['rows'][0]['phase'],'equip');self.assertIsNone(report['rows'][0]['outcome'])

class GroupTests(unittest.TestCase):
    def test_group_not_name_drives_category(self):
        group=catalog.weapon_name_hash('group_heavy')
        result=catalog.build({'weapon_groups_verified':True,'rows':[{'key':'0x1','group_key':group}]},'')
        self.assertEqual(result['entries'][0]['category'],'Launchers & heavy');self.assertEqual(result['entries'][0]['label'],'Weapon 0x00000001')
        self.assertEqual(catalog.build({'rows':[{'key':'0x1','group_key':group}]},'')['entries'][0]['category'],'registered_weapon')
    def test_capture_refresh_preserves_other_kinds_and_exact_names(self):
        old={'version':1,'build':1794606036,'entries':[{'kind':'weapon','key':'0x1','label':'Synthetic launcher','label_basis':'fixture'},{'kind':'vehicle','key':'0x123456789ABCDEF0','label':'Synthetic vehicle'}]}
        capture={'title_sha256':'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993','weapon_groups_verified':True,'rows':[{'key':'0x1','group_key':catalog.weapon_name_hash('group_heavy')},{'key':'0x2','group_key':catalog.weapon_name_hash('group_pistol')}]}
        result=catalog.refresh_weapon_capture(old,capture)
        self.assertEqual(len(result['entries']),3);self.assertEqual(result['entries'][0]['label'],'Synthetic launcher');self.assertEqual(result['entries'][1]['category'],'Pistols');self.assertEqual(result['entries'][2],old['entries'][1])

if __name__=='__main__':unittest.main()
