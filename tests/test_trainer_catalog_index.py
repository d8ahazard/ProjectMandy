"""Original synthetic private-index regressions, no title/process access."""
import json, pathlib, sys, tempfile, unittest
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'python'))
from projectmandy_wardrobe import index,service

class IndexTests(unittest.TestCase):
    def test_all477_categories_remain_complete_in_every_bounded_page(self):
        rows=[{'key':f'0x{i+1000:08x}','category':f'0x{i+0x10000000:08x}',
               'included_kits':[{'key':f'0x{i+1000:08x}','state':'0x1'},{'key':f'0x{i+1000:08x}','state':'0x2'}]}for i in range(477)]
        self.source.write_text(json.dumps({'rows':rows}))
        context,_=index.prepare(self.context,self.root/'index')
        offset=0;seen=set();largest=0
        while True:
            page=index.query(dict(context,offset=offset,limit=50))
            categories={row['id']for row in page['categories']}
            self.assertEqual(len(categories),477)
            self.assertTrue(all(row['category']in categories for row in page['items']))
            seen.update(row['id']for row in page['items']);largest=max(largest,len(json.dumps(page,ensure_ascii=True).encode()))
            self.assertLessEqual(len(page['items']),50);self.assertLess(len(json.dumps(page,ensure_ascii=True).encode()),1<<20)
            if not page['pagination']['has_more']:break
            offset+=page['pagination']['limit']
        self.assertEqual(len(seen),954);self.assertGreater(largest,65536)
        self.assertFalse(page['catalog_complete'])
        self.assertTrue(all(row['kind']=='unknown'for row in page['categories']))
    def test_category_overflow_is_explicit_instead_of_orphaning_items(self):
        self.source.write_text(json.dumps({'rows':[{'key':f'0x{i+1000:08x}','category':f'0x{i+0x10000000:08x}',
            'included_kits':[{'key':f'0x{i+1000:08x}','state':'0x1'}]}for i in range(1025)]}))
        with self.assertRaisesRegex(ValueError,'no categories or orphaned rows'):
            index.prepare(self.context,self.root/'index')
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup);self.root=pathlib.Path(self.tmp.name)
        self.source=self.root/'catalog.private.json'
        category=service.hx(service.codec.signed_joaat(b'shirts'))
        self.source.write_text(json.dumps({'rows':[{'key':f'0x{i+1000:08x}','category':category,'included_kits':[{'key':f'0x{i+1000:08x}','state':'0x00000001'},{'key':f'0x{i+1000:08x}','state':'0x00000002'}]} for i in range(90)]}))
        self.context={'catalog_inputs':[str(self.source)]}
    def test_complete_supplied_catalog_index_pages_and_exact_native_variants(self):
        context,receipt=index.prepare(self.context,self.root/'index')
        self.assertTrue(pathlib.Path(receipt['path']).is_file())
        request=dict(context,source='full_compatible_catalog',body='current',offset=0,limit=50)
        with patch.object(service,'metadata',side_effect=AssertionError('source reparsing during menu request')):
            page=service.query(request)
        self.assertEqual(page['total'],180);self.assertEqual(len(page['items']),50)
        self.assertTrue(page['pagination']['has_more']);self.assertFalse(page['catalog_complete'])
        self.assertFalse(any(row['owned'] or row['compatible'] for row in page['items']))
        all_rows=[]
        for offset in range(0,180,50):all_rows.extend(index.query(dict(request,offset=offset))['items'])
        self.assertEqual(len({row['id'] for row in all_rows}),180)
        same=[row for row in all_rows if row['key']=='0x000003e8']
        self.assertEqual({row['state'] for row in same},{'0x00000001','0x00000002'})
    def test_content_change_invalidates_index_and_reuse_preserves_source(self):
        before=self.source.read_bytes();context,first=index.prepare(self.context,self.root/'index')
        with patch.object(service,'query',side_effect=AssertionError('valid index must be reused')):
            _,again=index.prepare(self.context,self.root/'index')
        self.assertEqual(first['path'],again['path']);self.assertEqual(self.source.read_bytes(),before)
        self.source.write_bytes(before+b' ')
        _,changed=index.prepare(self.context,self.root/'index')
        self.assertNotEqual(first['fingerprint'],changed['fingerprint'])
        with self.assertRaisesRegex(ValueError,'identity'):
            index.query(dict(context,catalog_index_fingerprint='incorrect'))
    def test_request_bounds_and_category_filter(self):
        context,_=index.prepare(self.context,self.root/'index')
        for values in ({'limit':51},{'offset':-1}):
            with self.assertRaises(ValueError):index.query(dict(context,**values))
        empty=index.query(dict(context,category='absent'))
        self.assertEqual(empty['total'],0);self.assertEqual(empty['status'],'verified_empty')
        self.assertFalse(empty['catalog_complete'])
        response=service.dispatch(dict(context,id='empty-subset',op='catalog',source='full_compatible_catalog',category='absent'))
        self.assertTrue(response['ok']);self.assertFalse(response['result']['caps']['apply'])
    def test_direct_category_query_seeks_beyond_initial_global_page(self):
        data=json.loads(self.source.read_text());other=service.hx(service.codec.signed_joaat(b'pants'))
        data['rows'].append({'key':'0x00123456','category':other,'included_kits':[{'key':'0x00123456','state':'0x00000005'}]})
        self.source.write_text(json.dumps(data));before=self.source.read_bytes()
        context,_=index.prepare(self.context,self.root/'index')
        with patch.object(service,'metadata',side_effect=AssertionError('category lookup must not reparse source')):
            initial=service.query(dict(context,source='full_compatible_catalog',limit=50))
            selected=service.query(dict(context,source='full_compatible_catalog',category=other,limit=50))
        self.assertEqual(initial['total'],181);self.assertEqual(selected['total'],1)
        self.assertEqual(selected['items'][0]['category'],other)
        self.assertEqual(selected['items'][0]['key'],'0x00123456')
        self.assertFalse(selected['pagination']['has_more']);self.assertFalse(selected['items'][0]['compatible'])
        self.assertEqual(self.source.read_bytes(),before)

if __name__=='__main__':unittest.main()
