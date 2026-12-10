from pathlib import Path
import json
import sys
import tempfile
import unittest
from unittest import mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from installation_mapping import select_locale,finalize,reconcile_garments
from installation_catalog import validate_report,CatalogPreparationError
from projectmandy_catalog.weapons import joaat
from projectmandy_catalog import pedtype


class LocaleMappingTests(unittest.TestCase):
    def banks(self):
        def row(text,key):return dict(text=text,source=dict(archive='invented.rpf',entry=str(key)))
        return {'a':{i:[row('Text '+str(i),i)]for i in range(1,6)},
                'b':{i:[row('Autre '+str(i),i)]for i in range(1,6)}}

    def controls(self):return [dict(key=hex(i),text='Text '+str(i))for i in range(1,5)]

    def test_exact_controls_choose_source_family(self):
        labels,proof=select_locale(self.banks(),self.controls())
        self.assertTrue(proof['ready']);self.assertEqual(proof['source_family'],'a')
        self.assertEqual(labels[1]['source']['key'],1)

    def test_missing_or_ambiguous_language_cannot_choose_first(self):
        banks=self.banks();banks['c']=banks['a']
        self.assertFalse(select_locale(banks,self.controls())[1]['ready'])
        self.assertFalse(select_locale(self.banks(),self.controls()[:3])[1]['ready'])

    def test_conflicting_bank_labels_remain_unresolved(self):
        banks=self.banks();banks['a'][5].append(dict(text='Conflict',source=dict(archive='invented.rpf',entry='other')))
        labels,proof=select_locale(banks,self.controls())
        self.assertTrue(proof['ready']);self.assertNotIn(5,labels);self.assertEqual(proof['conflicting_keys'],['0x00000005'])


class FinalizerIntegrationTests(unittest.TestCase):
    def test_actual_preparation_exports_join_without_losing_unresolved_definitions(self):
        source=dict(archive='invented.rpf',entry='1');title='invented-title'
        nodes=[{'_struct':'bc92474a','acec22be':11,'a99c100b':12},
            {'_struct':'454c2e3b','acec22be':12,'66239f17':joaat('group_heavy'),'20fa4150':13},
            {'_struct':'5ad6772f','acec22be':13,'d566f590':[{'5cceffc2':joaat('root'),'c87176c1':[{'86c3d806':None,'cac8083d':14}]}]},
            {'_struct':'85492dc3','acec22be':14,'873ef899':15}]
        documents=[({'root':{'b411fa7e':nodes}},source)]
        pools={'invented.rpf:language':{key:[dict(text=text,source=source)]for key,text in
            ((1,'Control one'),(2,'Control two'),(3,'Control three'),(4,'Control four'),(101,'Invented jacket'),(102,'Invented launcher'))}}
        with tempfile.TemporaryDirectory()as td:
            folder=Path(td);(folder/'catalog.private.json').write_text(json.dumps(dict(archive_inventory_complete=True,archive_entries=3)))
            runtime=dict(state='exported',title_sha256=title)
            def report(key,schema,**fields):
                path=folder/(key+'.json');path.write_text(json.dumps(dict(schema=schema,version=1,title_sha256=title,read_only=True,**fields)));runtime[key]=str(path)
            report('item_definitions','ProjectMandy.ItemDefinitions',complete=True,items=[dict(item_key='0x00000077',primary_label_key='0x00000065',qualifier_labels={},
                appearance_pairs=[dict(native_key='0x00000001',state='0x0000000a',native_owner=0)])])
            policy=dict(schema='ProjectMandy.PedtypePolicy',version=1,read_only=True,no_native_calls=True,title_sha256=title,property_key='0x3a57a0fc',mode=0,guard_sha256=[row[2]for row in pedtype.GUARDS])
            report('pedtype_policy','ProjectMandy.PedtypePolicy',no_native_calls=True,property_key='0x3a57a0fc',mode=0,guard_sha256=[row[2]for row in pedtype.GUARDS])
            report('registered_leaves','ProjectMandy.RegisteredLeaves',complete=True,items=[dict(key='0x00000001',category='0x0000000d',
                parent='0x00000000',state_keys=['0x0000000a'],pedtype_values=['0x6d155a1b'],body='female',ancestry_complete=True,pedtype_policy=policy)])
            report('text_controls','ProjectMandy.TextControls',controls=[dict(key=hex(i),text='Control '+word)for i,word in enumerate(('one','two','three','four'),1)])
            report('registered_weapons','ProjectMandy.RegisteredWeapons',complete=True,items=[dict(key='0x0000000b',group_key=hex(joaat('group_heavy')),primary_label_key='0x00000066')])
            report('registered_vehicles','ProjectMandy.RegisteredVehicles',registered_complete=True,resident_only=True,installation_complete=False,
                items=[dict(model_key='0xabc1230000000123',stored_key='0xabc1230000000123',model_type=5)],statistics={})
            request=dict(installation=dict(title_sha256=title),locale='en-US',generation='invented-generation')
            with mock.patch('installation_mapping._metadata',return_value=(documents,pools,[])),mock.patch('projectmandy_wardrobe.service.category_info',return_value=dict(kind='clothing',label='Jackets')):
                value=finalize(request,folder,runtime)
            self.assertEqual(value['domains']['wardrobe'],dict(discovered=1,resolved=1,non_player=0,unresolved=0))
            self.assertEqual(value['domains']['weapons']['resolved'],1);self.assertEqual(value['domains']['vehicles']['unresolved'],1)
            clothing=next(row for row in value['items']if row['domain']=='wardrobe')
            self.assertEqual((clothing['native_key'],clothing['state'],clothing['slot']),(1,10,13));self.assertTrue(clothing['application_mapped'])
            self.assertEqual(next(row for row in value['items']if row['domain']=='weapons')['label_source']['key'],102)
            self.assertFalse(value['coverage_complete']);self.assertEqual(value['status'],'blocked')
            with self.assertRaises(CatalogPreparationError):validate_report(value,title_sha256=title,locale='en-US')

            # A stable enumeration may account an unavailable qualifier without
            # discarding its definition or promoting it to application authority.
            leaf_path=Path(runtime['registered_leaves']);leaf_report=json.loads(leaf_path.read_text())
            good=dict(leaf_report['items'][0],snapshot_complete=True,record_snapshot_verified=True,
                metadata_complete=True,qualifier_lookup_verified=True)
            bad=dict(good,key='0x00000002',metadata_complete=False,qualifier_lookup_verified=False,
                metadata_errors=[dict(reason='unavailable-qualifier-payload',detail='Noncanonical/null pointer or invalid size')])
            leaf_report.update(complete=False,enumeration_complete=True,metadata_complete=False,
                rows_unresolved=1,items=[good,bad]);leaf_path.write_text(json.dumps(leaf_report))
            item_path=Path(runtime['item_definitions']);item_report=json.loads(item_path.read_text())
            item_report['items'].append(dict(item_key='0x00000078',primary_label_key='0x00000065',qualifier_labels={},
                appearance_pairs=[dict(native_key='0x00000002',state='0x0000000a',native_owner=0)]))
            item_path.write_text(json.dumps(item_report))
            with mock.patch('installation_mapping._metadata',return_value=(documents,pools,[])),mock.patch('projectmandy_wardrobe.service.category_info',return_value=dict(kind='clothing',label='Jackets')):
                value=finalize(request,folder,runtime)
            self.assertEqual(value['domains']['wardrobe'],dict(discovered=2,resolved=1,non_player=0,unresolved=1))
            clothing={row['native_key']:row for row in value['items']if row['domain']=='wardrobe'}
            self.assertTrue(clothing[1]['application_mapped']);self.assertFalse(clothing[2]['application_mapped'])
            self.assertEqual(clothing[2]['disposition'],'unresolved')
            self.assertEqual(clothing[2]['metadata_errors'][0]['reason'],'unavailable-qualifier-payload')
            self.assertIn('Preparation metadata registration is incomplete',value['blockers'])
            self.assertFalse(value['coverage_complete']);self.assertEqual(value['status'],'blocked')
            with self.assertRaises(CatalogPreparationError):validate_report(value,title_sha256=title,locale='en-US')
            # Existing explicitly selected prepared mode permits accounted
            # unresolved metadata but never labels this a trainer-ready catalog.
            value.update(catalog_mode='prepared',prepared_metadata_only=True,trainer_ready=False,
                status='prepared',coverage_complete=False)
            validate_report(value,title_sha256=title,locale='en-US',allow_unresolved=True)

    def test_offline_missing_and_conflicting_rows_cannot_vanish(self):
        def offline(key):return dict(key=key,category=13,parent=0,state_keys=[10],pedtype_values=[22],body='female',ancestry_complete=True,source_asset=dict(archive='invented.rpf',entry='1'))
        registered=[dict(key='0x00000001',category='0x0000000e',state_keys=['0x0000000a'],pedtype_values=['0x00000016'])]
        union,conflicts,coverage=reconcile_garments([offline(1),offline(2)],registered)
        self.assertEqual(len(union),2);self.assertEqual(set(conflicts),{1,2});self.assertEqual(coverage['installed_not_registered'],['0x00000002'])


if __name__=='__main__':unittest.main()
