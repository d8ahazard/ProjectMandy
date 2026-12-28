from pathlib import Path
import json
import sys
import tempfile
import unittest
from unittest import mock
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from installation_mapping import select_locale,finalize,reconcile_garments,_metadata,_write_catalog
from installation_catalog import validate_report,CatalogPreparationError
from projectmandy_catalog.weapons import joaat
from projectmandy_catalog import pedtype


class LocaleMappingTests(unittest.TestCase):
    def test_compact_catalog_publication_preserves_previous_on_failure(self):
        with tempfile.TemporaryDirectory()as td:
            target=Path(td)/'catalog.private.json';target.write_text('{"previous":true}')
            for invalid,limit in (({'nonfinite':float('nan')},1024),({'too_large':'x'*100},8)):
                with self.subTest(invalid=invalid),self.assertRaises(ValueError):_write_catalog(target,invalid,limit=limit)
                self.assertEqual(json.loads(target.read_text()),{'previous':True})
                self.assertEqual(list(Path(td).glob('*.tmp')),[])
            _write_catalog(target,{'label':'Invented','rows':[1,2]})
            self.assertEqual(target.read_text(),'\u007b"label":"Invented","rows":[1,2]}\n')
    def test_offline_progress_has_counts_and_remains_in_files_stage(self):
        with tempfile.TemporaryDirectory()as td:
            folder=Path(td);(folder/'metadata').mkdir();(folder/'metadata/invented.xml').write_text('<invented/>')
            (folder/'archive-inventory.private.json').write_text(json.dumps([
                dict(archive='invented.rpf',entry='0',kind='xml',payload='invented.xml')]))
            progress=[]
            documents,_,_=_metadata(folder,emit=lambda line,**kw:progress.append(json.loads(line[len('LARP_STAGE '):])))
            self.assertEqual(len(documents),1)
            self.assertEqual((progress[0]['completed'],progress[-1]['completed'],progress[-1]['total']),(0,1,1))
            self.assertTrue(all(row['stage']=='files' for row in progress))
            self.assertIn('1 documents',progress[-1]['message'])

    def test_offline_aggregate_budget_and_path_checks_still_apply(self):
        with tempfile.TemporaryDirectory()as td:
            folder=Path(td);(folder/'metadata').mkdir();(folder/'metadata/invented.xml').write_text('<invented/>')
            inventory=folder/'archive-inventory.private.json'
            inventory.write_text(json.dumps([dict(archive='invented.rpf',entry='0',kind='xml',payload='invented.xml')]))
            with self.assertRaisesRegex(ValueError,'aggregate input byte budget'):_metadata(folder,byte_limit=1)
            with self.assertRaisesRegex(ValueError,'exceeds 2GiB'):_metadata(folder,byte_limit=(2 << 30)+1)
            (folder/'outside.xml').write_text('<invented/>')
            inventory.write_text(json.dumps([dict(archive='invented.rpf',entry='0',kind='xml',payload='../outside.xml')]))
            with self.assertRaisesRegex(ValueError,'escapes'):_metadata(folder)

    def test_deferred_archive_is_accounted_without_a_fabricated_item_entry(self):
        with tempfile.TemporaryDirectory()as td:
            folder=Path(td)
            rows=[dict(archive='invented-assets.rpf',kind='deferred_archive',entries=42,
                directory_complete=False,nested_inventory_complete=False,reason='Synthetic deferred directory'),
                dict(archive='invented-metadata.rpf',entry='5',kind='other')]
            (folder/'archive-inventory.private.json').write_text(json.dumps(rows))
            documents,pools,errors=_metadata(folder)
            self.assertEqual(documents,[]);self.assertEqual(dict(pools),{})
            self.assertEqual(errors,[dict(source=dict(archive='invented-assets.rpf'),kind='deferred_archive',
                entries=42,error='Synthetic deferred directory')])

    def test_malformed_inventory_items_remain_bounded_schema_failures(self):
        invalid=({},dict(archive='invented.rpf',kind='other'),
            dict(archive='invented.rpf',kind='deferred_archive',entries=-1),
            dict(archive='invented.rpf',kind='deferred_archive',entries=1,payload='invented.bin'))
        with tempfile.TemporaryDirectory()as td:
            folder=Path(td)
            for row in invalid:
                (folder/'archive-inventory.private.json').write_text(json.dumps([row]))
                with self.subTest(row=row),self.assertRaises(ValueError):_metadata(folder)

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
            folder=Path(td);(folder/'catalog.private.json').write_text(json.dumps(dict(archive_inventory_complete=True,archive_entries=3,
                title_sha256=title,locale='en-US',generation='invented-generation')))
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
            self.assertEqual(value['archive_preparation']['title_sha256'],title)
            self.assertEqual(value['domains']['wardrobe'],dict(discovered=1,resolved=1,non_player=0,unresolved=0))
            self.assertEqual(value['domains']['weapons']['resolved'],1);self.assertEqual(value['domains']['vehicles']['unresolved'],1)
            clothing=next(row for row in value['items']if row['domain']=='wardrobe')
            self.assertEqual((clothing['native_key'],clothing['state'],clothing['slot']),(1,10,13));self.assertTrue(clothing['application_mapped'])
            self.assertEqual(next(row for row in value['items']if row['domain']=='weapons')['label_source']['key'],102)
            self.assertFalse(value['coverage_complete']);self.assertEqual(value['status'],'blocked')
            with self.assertRaises(CatalogPreparationError):validate_report(value,title_sha256=title,locale='en-US')

            # Passing the pre-game parse must never repeat file/name discovery.
            with mock.patch('installation_mapping._metadata',side_effect=AssertionError('Unexpected rescan')),mock.patch('projectmandy_wardrobe.service.category_info',return_value=dict(kind='clothing',label='Jackets')):
                cached=finalize(request,folder,runtime,preparsed=(documents,pools,[]))
            self.assertEqual(cached['items'],value['items'])
            self.assertEqual(cached['domains'],value['domains'])

            report('wardrobe_display_names','ProjectMandy.PreparedGarmentNames',no_native_calls=True)
            prepared_labels={101:dict(text='Invented jacket',source=dict(pools['invented.rpf:language'][101][0]['source'],kind='localized',key=101))}
            with mock.patch('projectmandy_catalog.prepared_garment_names.labels_from_snapshot',return_value=prepared_labels)as names,mock.patch('projectmandy_wardrobe.service.category_info',return_value=dict(kind='clothing',label='Jackets')):
                named=finalize(request,folder,runtime,preparsed=(documents,pools,[]))
            names.assert_called_once()
            self.assertEqual(names.call_args.kwargs,dict(locale='en-US',title_sha256=title))
            self.assertEqual(named['domains'],value['domains'])
            with mock.patch('projectmandy_catalog.prepared_garment_names.labels_from_snapshot',return_value={101:dict(text='Contradiction')}):
                with self.assertRaisesRegex(ValueError,'contradicts'):
                    finalize(request,folder,runtime,preparsed=(documents,pools,[]))
            runtime.pop('wardrobe_display_names')
            wrong=dict(request,installation=dict(title_sha256='other-title'))
            with self.assertRaisesRegex(ValueError,'report identity differs'):
                finalize(wrong,folder,runtime,preparsed=(documents,pools,[]))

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
