"""Invented XML only; no recovered definitions or name tables."""
import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import installed_weapon_names as names
from feature_catalogue import weapon_name_hash,apply_weapon_names

SHA='e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'
XML='''<CPedInventoryLoadOutManager><LoadOuts><Item><Name>INVENTED_LOADOUT</Name><Items><Item type="CLoadOutWeapon"><WeaponSpec>WEAPONSPEC_SYNTHETIC_WIDGET</WeaponSpec></Item></Items></Item></LoadOuts></CPedInventoryLoadOutManager>'''
class InstalledNames(unittest.TestCase):
 def test_exact_local_identity_and_provenance(self):
  key=weapon_name_hash('weaponspec_synthetic_widget')
  result=names.collect([(XML,{'archive':'synthetic.rpf','entry':'1'})],{key,2},title_sha256=SHA)
  self.assertEqual(len(result['rows']),1);row=result['rows'][0]
  self.assertEqual(row['name'],'weaponspec_synthetic_widget');self.assertTrue(row['exact_hash_verified'])
  self.assertEqual(row['loadouts'],['INVENTED_LOADOUT']);self.assertEqual(result['unresolved_keys'],['0x00000002'])
  self.assertEqual(len(row['sources'][0]['sha256']),64)
  catalog={'entries':[dict(kind='weapon',key=hex(key),label='Unknown')]}
  self.assertEqual(apply_weapon_names(catalog,result),1)
 def test_other_record_types_and_unregistered_names_are_not_guessed(self):
  self.assertEqual(names.collect([(XML, {})],{2},title_sha256=SHA)['rows'],[])
  changed=XML.replace('CLoadOutWeapon','CLoadOutAmmo')
  key=weapon_name_hash('weaponspec_synthetic_widget')
  self.assertEqual(names.collect([(changed,{})],{key},title_sha256=SHA)['rows'],[])
  self.assertEqual(names.collect([('<Other/>',{})],{key},title_sha256=SHA)['rows'],[])
 def test_refuses_untrusted_xml_and_identity(self):
  for text in ('<!DOCTYPE a><Other/>','<!ENTITY a "x"><Other/>','<Broken>'):
   with self.assertRaises(ValueError):names.collect([(text,{})],{2},title_sha256=SHA)
  with self.assertRaises(ValueError):names.collect([],{2},title_sha256='wrong')
  with self.assertRaises(ValueError):names.collect([],{0},title_sha256=SHA)
 def test_duplicates_are_stable(self):
  key=weapon_name_hash('weaponspec_synthetic_widget');source={'archive':'synthetic'}
  result=names.collect([(XML,source),(XML,source)],{key},title_sha256=SHA)
  self.assertEqual(len(result['rows'][0]['sources']),1)
  self.assertNotIn('category',result['rows'][0])
if __name__=='__main__':unittest.main()
