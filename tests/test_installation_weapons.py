from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.weapons import collect, resolve, joaat


def invented(group='group_launcher', slots=('root',)):
    source={'archive':'invented.rpf','entry':'1'}
    nodes=[{'_struct':'bc92474a','acec22be':11,'a99c100b':12},
        {'_struct':'454c2e3b','acec22be':12,'66239f17':joaat(group),'20fa4150':13},
        {'_struct':'5ad6772f','acec22be':13,'d566f590':[{'5cceffc2':joaat(slot),
            'c87176c1':[{'86c3d806':None,'cac8083d':14+index*2}]} for index,slot in enumerate(slots)]}]
    nodes+=[{'_struct':'85492dc3','acec22be':14+index*2,'873ef899':15+index*2} for index in range(len(slots))]
    return collect({'root':{'b411fa7e':nodes}},source), {11:{'text':'Invented launcher','source':source}}


class WeaponMappingTests(unittest.TestCase):
    def test_exact_link_chain_resolves_group_name_and_equipped_model(self):
        records, names=invented(); item=resolve(records,names)[0]
        self.assertEqual(item['disposition'],'selectable'); self.assertEqual(item['equip_model'],15)
        self.assertEqual(item['category'],'Launchers'); self.assertTrue(item['application_mapped'])

    def test_heavy_group_is_machine_guns_and_launchers_stay_separate(self):
        records,names=invented('group_heavy'); self.assertEqual(resolve(records,names)[0]['category'],'Machine guns')
        records,names=invented('group_stungun'); self.assertEqual(resolve(records,names)[0]['category'],'Stun guns')

    def test_melee_frame_slot_is_the_base_only_without_a_root_slot(self):
        records,names=invented('group_melee',('frame',)); item=resolve(records,names)[0]
        self.assertEqual((item['category'],item['equip_model'],item['disposition']),('Melee',15,'selectable'))
        records,names=invented('group_thrown',('frame','root')); self.assertEqual(resolve(records,names)[0]['equip_model'],17)
        records,names=invented('group_melee',('handle',)); self.assertEqual(resolve(records,names)[0]['disposition'],'unresolved')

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
