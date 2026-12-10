"""Entirely invented typed structures; no recovered game fixture data."""
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_catalog import garments as g
from projectmandy_catalog import pedtype
from unittest import mock

POLICY=dict(schema="ProjectMandy.PedtypePolicy",version=1,read_only=True,no_native_calls=True,
    property_key="0x3a57a0fc",mode=1,guard_sha256=[row[2] for row in pedtype.GUARDS])


class GarmentDefinitionsTests(unittest.TestCase):
    def leaf(self, key, *, parent=0, states=(11,), pedtypes=(g.FEMALE,)):
        tags = [] if pedtypes is None else [{g.QUALIFIER_TYPE: g.PEDTYPE, g.QUALIFIER_VALUES: list(pedtypes)}]
        return dict(_struct=g.LEAF_STRUCT, **{g.KEY:key, g.PARENT:parent, g.CATEGORY:0xabc,
                    g.STATES:[dict(_struct=g.STATE_STRUCT, **{g.STATE_KEY:state,g.QUALIFIERS:[]}) for state in states],
                    g.QUALIFIERS:tags})

    def parse(self, nodes): return g.collect(dict(root=nodes), dict(archive='invented.rpf',entry='2/7'))

    def test_direct_exact_fields_and_source(self):
        rows=self.parse([self.leaf(1),dict(_struct='67e54cb2',**{g.KEY:2,g.STATE_KEY:3})])
        self.assertEqual(len(rows),1); resolved=g.resolve(rows,pedtype_policy=POLICY)[0]
        self.assertEqual((resolved['key'],resolved['category'],resolved['state_keys']),(1,0xabc,[11]))
        self.assertEqual(resolved['body'],'female');self.assertFalse(resolved['blockers'])
        self.assertEqual(resolved['source_asset']['entry'],'2/7');self.assertNotIn('label',resolved)
        self.assertNotIn('compatible',resolved);self.assertNotIn('runtime_pid',resolved)

    def test_nearest_explicit_body_and_state_inheritance(self):
        rows=self.parse([self.leaf(1,states=(11,12),pedtypes=(g.MALE,)),self.leaf(2,parent=1,states=(12,13),pedtypes=None)])
        child=g.resolve(rows,pedtype_policy=POLICY)[1];self.assertEqual(child['state_keys'],[11,12,13]);self.assertEqual(child['state_sources'][g.hx(12)],g.hx(2));self.assertEqual(child['state_sources'][g.hx(11)],g.hx(1));self.assertEqual(child['body'],'male')
        rows=self.parse([self.leaf(1,pedtypes=(g.MALE,)),self.leaf(2,parent=1,pedtypes=(g.FEMALE,))]);self.assertEqual(g.resolve(rows,pedtype_policy=POLICY)[1]['body'],'female')

    def test_empty_body_assignment_does_not_borrow_parent_gender(self):
        child=g.resolve(self.parse([self.leaf(1),self.leaf(2,parent=1,pedtypes=())]),pedtype_policy=POLICY)[1]
        self.assertEqual(child['body'],'unknown');self.assertIn('No supported player body assignment',child['blockers'])

    def test_missing_parent_cycle_and_conflicting_definitions_stay_unresolved(self):
        self.assertFalse(g.resolve(self.parse([self.leaf(2,parent=99)]),pedtype_policy=POLICY)[0]['ancestry_complete'])
        self.assertFalse(g.resolve(self.parse([self.leaf(1,parent=2),self.leaf(2,parent=1)]),pedtype_policy=POLICY)[0]['ancestry_complete'])
        rows=g.resolve(self.parse([self.leaf(1),self.leaf(1,states=(12,))]),pedtype_policy=POLICY);self.assertFalse(rows[0]['proof']['definition_link']);self.assertTrue(rows[0]['blockers'])

    def test_malformed_or_duplicate_states_reject(self):
        with self.assertRaises(ValueError):self.parse([self.leaf(True)])
        with self.assertRaises(ValueError):self.parse([self.leaf(1,states=(11,11))])
        with self.assertRaises(ValueError):self.parse([dict(self.leaf(1),**{g.STATES:None})])

    def test_body_classification_requires_the_actual_enum_set(self):
        nodes=[self.leaf(1,pedtypes=(g.FEMALE,g.MALE)),self.leaf(2,pedtypes=(123,))]
        rows=g.resolve(self.parse(nodes),pedtype_policy=POLICY);self.assertEqual(rows[0]['body'],'any');self.assertEqual(rows[1]['body'],'unknown')

    def test_source_resource_variants_do_not_invent_a_routing_conflict_or_choose_asset_authority(self):
        first=self.leaf(1);second=self.leaf(1)
        first[g.STATES][0]['e7cb9e1b']={'_struct':'147fdab5','ead733fc':'0000000000000001'}
        second[g.STATES][0]['e7cb9e1b']={'_struct':'147fdab5','ead733fc':'0000000000000002'}
        rows=g.resolve(self.parse([first,second]),pedtype_policy=POLICY);self.assertTrue(rows[0]['proof']['definition_link']);self.assertFalse(rows[0]['blockers']);self.assertTrue(rows[0]['multiple_resource_variants']);self.assertEqual(len(rows[0]['sources']),2)
        self.assertNotIn('prepared_asset_authority',rows[0])

    def test_unassigned_category_uses_exact_ancestor_not_a_guessed_slot(self):
        child=self.leaf(2,parent=1);child[g.CATEGORY]=0
        rows=g.resolve(self.parse([self.leaf(1),child]),pedtype_policy=POLICY);self.assertEqual(rows[1]['category'],0xabc);self.assertEqual(rows[1]['declared_category'],0);self.assertEqual(rows[1]['category_source'],1)
        child[g.PARENT]=99;rows=g.resolve(self.parse([child]),pedtype_policy=POLICY);self.assertEqual(rows[0]['category'],0);self.assertFalse(rows[0]['proof']['category_link'])

    def prepared(self):
        leaves=[dict(key='0x00000001',category='0x00000abc',state_keys=['0x0000000b'],
            body='female',ancestry_complete=True)]
        item=dict(item_key='0x00000077',primary_label_key='0x00000456',
            qualifier_labels={'0x73186832':['0x00000789']},
            appearance_pairs=[dict(native_key='0x00000001',state='0x0000000b',native_owner=0)])
        report=dict(schema='ProjectMandy.ItemDefinitions',version=1,complete=True,read_only=True,items=[item])
        labels={0x456:dict(text='Invented Jacket',source=dict(archive='invented.rpf',entry='1')),
                0x789:dict(text='Purple',source=dict(archive='invented.rpf',entry='1'))}
        return leaves,report,labels

    def classify(self,key):return dict(kind='clothing',label='Jackets')

    def test_finalize_exact_alias_and_localized_names_without_invented_variants(self):
        result=g.finalize(*self.prepared(),self.classify);row=result['items'][0]
        self.assertTrue(result['complete']);self.assertEqual(row['label'],'Invented Jacket — Purple')
        self.assertEqual(row['native_item_id'],'0x00000077');self.assertEqual(row['native_key'],'0x00000001')
        self.assertTrue(row['proof']['item_alias_link']);self.assertFalse(row['proof']['family_link'])
        self.assertNotIn('compatible',row);self.assertFalse(result['unmatched_aliases'])

    def test_direct_composition_does_not_require_an_inventory_alias_or_invent_a_name(self):
        leaves,report,labels=self.prepared();report['items'][0]['item_key']='0x00000001';report['items'][0]['appearance_pairs']=[]
        result=g.finalize(leaves,report,labels,self.classify);self.assertFalse(result['complete'])
        row=result['items'][0]
        self.assertTrue(row['application_mapped']);self.assertEqual(row['application_route'],'appearance_leaf')
        self.assertTrue(row['proof']['composition_link']);self.assertFalse(row['proof']['item_alias_link'])
        self.assertIsNone(row['native_item_id']);self.assertIsNone(row['label'])
        self.assertEqual(row['disposition'],'unresolved')
        self.assertIn('No exact garment display-name relationship is resolved',row['blockers'])

    def test_direct_composition_keeps_body_state_category_and_qualifier_blockers(self):
        for field,value in (('body','unknown'),('state_keys',[]),('ancestry_complete',False),
                            ('metadata_complete',False),('qualifier_lookup_verified',False)):
            with self.subTest(field=field):
                leaves,report,labels=self.prepared();leaves[0][field]=value
                report['items'][0]['appearance_pairs']=[]
                row=g.finalize(leaves,report,labels,self.classify)['items'][0]
                self.assertFalse(row['application_mapped']);self.assertFalse(row['proof']['composition_link'])
                self.assertEqual(row['disposition'],'unresolved')
        leaves,report,labels=self.prepared()
        row=g.finalize(leaves,report,labels,lambda _:dict(kind='unknown',label='Unmapped'))['items'][0]
        self.assertFalse(row['application_mapped'])

    def test_reviewed_base_name_maps_direct_leaf_states_without_inventory_aliases(self):
        leaves,report,labels=self.prepared();report['items'][0]['appearance_pairs']=[]
        leaves[0]['state_keys'].append('0x0000000c')
        entries=[dict(key='0x00000001',category='0x00000abc',label='Invented field jacket',scope='base_garment_key_category')]
        with mock.patch('projectmandy_catalog.bundled.load',return_value=entries)as load:
            result=g.finalize(leaves,report,labels,self.classify,title_sha256='a'*64,locale='en-US')
        load.assert_called_once_with('clothing',title_sha256='a'*64,locale='en-US')
        self.assertEqual(result['counts']['resolved'],2)
        for row in result['items']:
            self.assertTrue(row['application_mapped']);self.assertFalse(row['proof']['item_alias_link'])
            self.assertEqual(row['label'],'Invented field jacket')
            self.assertEqual(row['label_source']['origin'],'bundled_clothing_mapping')
            self.assertFalse(row['state_specific_label_verified']);self.assertFalse(row['visual_color_verified'])
            self.assertFalse(row['proof']['family_link']);self.assertFalse(row['proof']['variant_link'])

    def test_reviewed_base_names_never_override_runtime_body_or_qualifier_failures(self):
        for field,value in (('body','unknown'),('metadata_complete',False),('ancestry_complete',False)):
            with self.subTest(field=field):
                leaves,report,labels=self.prepared();leaves[0][field]=value
                report['items'][0]['appearance_pairs']=[]
                entries=[dict(key='0x00000001',category='0x00000abc',label='Invented field jacket',scope='base_garment_key_category')]
                with mock.patch('projectmandy_catalog.bundled.load',return_value=entries):
                    row=g.finalize(leaves,report,labels,self.classify,title_sha256='a'*64,locale='en-US')['items'][0]
                self.assertEqual(row['label'],'Invented field jacket')
                self.assertFalse(row['application_mapped']);self.assertEqual(row['disposition'],'unresolved')

    def test_finalize_missing_name_and_unknown_body_remain_accounted(self):
        leaves,report,labels=self.prepared();leaves[0]['body']='unknown';labels.clear()
        result=g.finalize(leaves,report,labels,self.classify);self.assertEqual(result['counts']['discovered'],1)
        self.assertEqual(result['counts']['unresolved'],1);self.assertGreaterEqual(len(result['items'][0]['blockers']),3)

    def test_unresolved_prepared_qualifiers_cannot_be_selectable_or_exclude_player(self):
        for field in ('metadata_complete','qualifier_lookup_verified','record_snapshot_verified'):
            with self.subTest(field=field):
                leaves,report,labels=self.prepared()
                leaves[0].update({field:False,'supported_body_excluded':True,'pedtype_policy':POLICY,
                    'metadata_errors':[dict(reason='unavailable-qualifier-payload',detail='Noncanonical/null pointer or invalid size')]})
                result=g.finalize(leaves,report,labels,self.classify);row=result['items'][0]
                self.assertFalse(result['complete']);self.assertEqual(row['disposition'],'unresolved')
                self.assertFalse(row['proof']['body_link'])
                self.assertEqual(row['metadata_errors'][0]['reason'],'unavailable-qualifier-payload')
                self.assertIn('Garment qualifier metadata is unresolved or unverified',row['blockers'])

    def test_finalize_protected_identity_is_not_falsely_called_non_player(self):
        result=g.finalize(*self.prepared(),lambda k:dict(kind='identity',label='Hair'))
        self.assertFalse(result['items']);self.assertEqual(len(result['out_of_scope']),1)
        self.assertEqual(result['counts']['non_player'],0);self.assertEqual(len(result['unmatched_aliases']),1)

    def test_finalize_all_states_and_no_state_definitions_survive_missing_mappings(self):
        leaves,report,labels=self.prepared();leaves[0]['state_keys']+=['0x0000000c']
        leaves.append(dict(leaves[0],key='0x00000002',state_keys=[]))
        result=g.finalize(leaves,report,labels,self.classify);self.assertEqual(result['counts'],dict(discovered=3,resolved=1,unresolved=2,non_player=0))

    def test_finalize_wrong_registry_owner_cannot_apply(self):
        leaves,report,labels=self.prepared();report['items'][0]['appearance_pairs'][0]['native_owner']=1
        row=g.finalize(leaves,report,labels,self.classify)['items'][0]
        self.assertEqual(row['disposition'],'unresolved');self.assertFalse(row['proof']['item_alias_link'])

    def test_finalize_duplicate_or_unprepared_definitions_refuse(self):
        leaves,report,labels=self.prepared();report['items']*=2
        with self.assertRaises(ValueError):g.finalize(leaves,report,labels,self.classify)
        leaves,report,labels=self.prepared();report['complete']=False
        with self.assertRaises(ValueError):g.finalize(leaves,report,labels,self.classify)


if __name__=='__main__':unittest.main()
