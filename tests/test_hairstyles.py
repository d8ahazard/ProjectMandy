import unittest
from tools import prepare_hairstyles as hair


class HairIndexTests(unittest.TestCase):
    def setUp(self):
        self.policy = dict(schema='ProjectMandy.PedtypePolicy', version=1, read_only=True,
                           no_native_calls=True, property_key='0x3a57a0fc', mode=0,
                           guard_sha256=[group[2] for group in hair.pedtype.GUARDS])
        self.sample = dict(category=hair.HAIR, category_kind='identity', ancestry_complete=True,
                           availability='frozen_runtime_catalogue', pedtype_values=['0x6d155a1b'],
                           key='0x00000001', state='0x44e21c90')

    def test_grouped_base_first(self):
        result = hair.catalog([dict(self.sample, state='0x00000004'), self.sample], self.policy)
        self.assertEqual(result, 'ProjectMandy.Hair.1\nf 00000001 44e21c90\nf 00000001 00000004\n')

    def test_named_catalog(self):
        items = [dict(self.sample, state=s) for s in
                 ['0x44e21c90','0xc9da2588','0xafb120bb','0x612d31ea','0x00000002']]
        definitions = dict(schema='ProjectMandy.ItemDefinitions', complete=True, version=1,
                           items=[dict(item_key='0x00000001',primary_label_key='0x00000004',
                                       primary_label_keys=['0x00000004'])])
        index = hair.catalog(items, self.policy)
        named = hair.named_catalog(index, definitions, {'0x4':[408, 'Example Cut']})
        self.assertEqual(named.count('Example Cut'), 3)
        self.assertNotIn('612d31ea', named)
        for text in ({'0x4':[1,'Wrong bank']}, {'0x8':[408,'Other item']}, {'0x4':[408,'~bad~']}):
            with self.assertRaises(ValueError):
                hair.named_catalog(index, definitions, text)

    def test_no_other_identity_or_unknown_body(self):
        for changes in (dict(category='0x378ad10c'), dict(category_kind='clothing'),
                        dict(ancestry_complete=False), dict(pedtype_values=[])):
            with self.assertRaises(ValueError):
                hair.catalog([dict(self.sample, **changes)], self.policy)

    def test_no_conflicting_sources(self):
        with self.assertRaises(ValueError):
            hair.catalog([self.sample, dict(self.sample, pedtype_values=['0x1c2b2213'])], self.policy)
        with self.assertRaises(ValueError):
            hair.catalog([self.sample], {})


if __name__ == '__main__':
    unittest.main()
