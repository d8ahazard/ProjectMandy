"""Invented static qualifier graphs; no game data or process access."""
import copy
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.garments import deduplicate_qualifier_provenance
from projectmandy_wardrobe.installation import validate_qualifier_provenance


class QualifierProvenanceTests(unittest.TestCase):
    def fixture(self):
        policy={'schema':'Invented.Policy','mode':1}
        own={'key':'0x00000001','qualifiers':{'0x00000005':[7]},
            'qualifier_records':[{'key':'0x00000005','storage_kind':0,'values':[7]}]}
        rows=[dict(id='synthetic.'+str(i),domain='wardrobe',native_key=1,state=i+1,
            disposition='unresolved'if i else'selectable',body='female',application_mapped=not i,
            proof={'body_link':not i},metadata_errors=[{'reason':'synthetic-unavailable'}]if i else[],
            blockers=['Synthetic unresolved qualifier']if i else[],
            qualifier_ancestry=[copy.deepcopy(own)],pedtype_policy=copy.deepcopy(policy))for i in range(3)]
        return {'items':rows}

    def test_roundtrip_preserves_every_outcome_and_error_while_sharing_ancestors(self):
        report=self.fixture();original=copy.deepcopy(report)
        report['qualifier_provenance']=deduplicate_qualifier_provenance(report['items'])
        validate_qualifier_provenance(report)
        graph=report['qualifier_provenance']
        self.assertEqual(len(graph['ancestors']),1);self.assertEqual(len(graph['policies']),1)
        for row,before in zip(report['items'],original['items']):
            restored=copy.deepcopy(row)
            restored['qualifier_ancestry']=[graph['ancestors'][key]for key in restored.pop('qualifier_ancestry_keys')]
            restored['pedtype_policy']=graph['policies'][restored.pop('pedtype_policy_key')]
            self.assertEqual(restored,before)

    def test_same_key_different_payload_is_preserved_as_an_explicit_variant(self):
        report=self.fixture();report['items'][1]['qualifier_ancestry'][0]['qualifiers']['0x00000005']=[8]
        report['qualifier_provenance']=deduplicate_qualifier_provenance(report['items'])
        validate_qualifier_provenance(report)
        self.assertEqual(len(report['qualifier_provenance']['ancestors']),2)
        self.assertNotEqual(report['items'][0]['qualifier_ancestry_keys'],report['items'][1]['qualifier_ancestry_keys'])

    def test_missing_tables_dangling_refs_wrong_leaf_and_modified_policy_are_refused(self):
        report=self.fixture();report['qualifier_provenance']=deduplicate_qualifier_provenance(report['items'])
        changed=copy.deepcopy(report);changed.pop('qualifier_provenance')
        with self.assertRaises(ValueError):validate_qualifier_provenance(changed)
        for edit in ('missing-node','wrong-leaf','policy','duplicate','mixed'):
            changed=copy.deepcopy(report)
            if edit=='missing-node':changed['items'][0]['qualifier_ancestry_keys']=['0x00000099']
            elif edit=='wrong-leaf':changed['items'][0]['native_key']=2
            elif edit=='policy':next(iter(changed['qualifier_provenance']['policies'].values()))['mode']=9
            elif edit=='duplicate':changed['items'][0]['qualifier_ancestry_keys']*=2
            else:changed['items'][0]['qualifier_ancestry']=[]
            with self.subTest(edit=edit),self.assertRaises(ValueError):validate_qualifier_provenance(changed)

    def test_many_states_do_not_repeat_large_ancestor_metadata(self):
        report=self.fixture();row=report['items'][0]
        row['qualifier_ancestry'][0]['qualifiers']['0x00000006']=list(range(256))
        report['items']=[dict(copy.deepcopy(row),id='synthetic.'+str(i))for i in range(100)]
        before=len(json.dumps(report,separators=(',',':')))
        report['qualifier_provenance']=deduplicate_qualifier_provenance(report['items'])
        validate_qualifier_provenance(report)
        self.assertLess(len(json.dumps(report,separators=(',',':'))),before//2)


if __name__=='__main__':unittest.main()
