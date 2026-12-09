from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.weapons import collect, resolve, joaat


def invented():
    source={'archive':'invented.rpf','entry':'1'}
    nodes=[{'_struct':'bc92474a','acec22be':11,'a99c100b':12},
        {'_struct':'454c2e3b','acec22be':12,'66239f17':joaat('group_heavy'),'20fa4150':13},
        {'_struct':'5ad6772f','acec22be':13,'d566f590':[{'5cceffc2':joaat('root'),
            'c87176c1':[{'86c3d806':None,'cac8083d':14}]}]},
        {'_struct':'85492dc3','acec22be':14,'873ef899':15}]
    return collect({'root':{'b411fa7e':nodes}},source), {11:{'text':'Invented launcher','source':source}}


class WeaponMappingTests(unittest.TestCase):
    def test_exact_link_chain_resolves_group_name_and_equipped_model(self):
        records, names=invented(); item=resolve(records,names)[0]
        self.assertEqual(item['disposition'],'selectable'); self.assertEqual(item['equip_model'],15)
        self.assertEqual(item['category'],'Launchers & heavy'); self.assertTrue(item['application_mapped'])

    def test_readable_name_does_not_supply_a_missing_model(self):
        records,names=invented(); item=resolve(records[:-1],names)[0]
        self.assertEqual(item['disposition'],'unresolved'); self.assertFalse(item['application_mapped'])

    def test_name_absence_stays_accounted_without_fabrication(self):
        records,_=invented(); item=resolve(records,{})[0]
        self.assertEqual(item['disposition'],'unresolved'); self.assertNotIn('label',item)
        self.assertTrue(item['application_mapped'])

    def test_conflicting_routes_do_not_choose_the_last_file(self):
        records,names=invented(); records.append(dict(node={'_struct':'bc92474a','acec22be':11,'a99c100b':99},source=records[0]['source']))
        item=resolve(records,names)[0]; self.assertEqual(item['disposition'],'unresolved')


if __name__=='__main__':unittest.main()
