"""Invented HTTPS/PE/database fixtures; no real network or process required."""
import hashlib,json,sys,tempfile,unittest,urllib.error,urllib.request
from contextlib import ExitStack
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import native_binding_preparation as binding
from test_native_binding_preparation import invented_pe,handler


class Response:
    def __init__(self,url,raw):self.url=url;self.raw=raw
    def __enter__(self):return self
    def __exit__(self,*args):pass
    def geturl(self):return self.url
    def read(self,limit):return self.raw[:limit]


class LicensedPreparation(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.root=Path(self.temp.name)
        self.exe=self.root/'game'/'installed.exe';self.exe.parent.mkdir();self.exe.write_bytes(invented_pe())
        self.state=self.root/'state';self.license=b'Invented test license text'
        entry={'rva':'0x1000','id':'0x1122334455667788','args':2,'confidence':'invented-not-live-verified'}
        self.table={'build':{'pe_timestamp':123},'natives':{name:dict(entry) for name in binding.REQUIRED_APPEARANCE_CONTRACTS+('INVENTED_NATIVE',)}}
        self.table['natives']['DENIED_NATIVE']=dict(entry,deny=True)
        self.contract={'title_sha256':binding.digest(self.exe),'timestamp':123,'contracts_hash':'a'*64,
            'contracts':{'INVENTED_NATIVE':{'rva':0x1000,'args':2,'spans':[(len(handler()),hashlib.sha256(handler()).hexdigest())]}}}
    def prepare(self,*,raw=None,fetch=None):
        raw=json.dumps(self.table).encode() if raw is None else raw
        def download(request,timeout):
            self.assertEqual(timeout,20)
            return Response(request.full_url,self.license if request.full_url==binding.LICENSED_LICENSE_URL else raw)
        with ExitStack() as stack:
            stack.enter_context(patch.object(binding,'collect_contracts',return_value=self.contract))
            stack.enter_context(patch.object(binding,'LICENSED_TABLE_SHA256',hashlib.sha256(raw).hexdigest()))
            stack.enter_context(patch.object(binding,'LICENSED_LICENSE_SHA256',hashlib.sha256(self.license).hexdigest()))
            opened=stack.enter_context(patch('urllib.request.urlopen',side_effect=fetch or download))
            return binding.prepare_licensed(self.exe,self.state),opened.call_count
    def test_full_identity_validation_attribution_and_offline_cache(self):
        receipt,calls=self.prepare();self.assertEqual(calls,2)
        self.assertEqual(receipt['contract_count'],7);self.assertEqual(receipt['local_validated_count'],6)
        self.assertEqual(receipt['denied_count'],1);self.assertEqual(receipt['authored_crosscheck_count'],1)
        self.assertTrue(receipt['appearance_ready']);self.assertFalse(receipt['gameplay_qualification'])
        self.assertEqual(receipt['unsupported_required_contracts'],[])
        self.assertEqual(Path(receipt['license_path']).read_bytes(),self.license)
        self.assertIn('CC-BY-4.0',Path(receipt['attribution_path']).read_text())
        table=json.loads(Path(receipt['path']).read_text());self.assertTrue(table['natives']['DENIED_NATIVE']['deny'])
        self.assertEqual(table['natives']['INVENTED_NATIVE']['confidence'],'invented-not-live-verified')
        again,calls=self.prepare(fetch=AssertionError('network should not be needed'))
        self.assertTrue(again['reused']);self.assertTrue(again['metadata_cache_reused']);self.assertEqual(calls,0)
    def test_unavailable_origin_uses_exact_pinned_files_and_cache(self):
        raw=json.dumps(self.table).encode()
        calls=[]
        def mirror(request,timeout):
            url=request.full_url
            calls.append(url)
            if url.startswith(binding.LICENSED_BASE):
                raise urllib.error.HTTPError(url,404,'missing',{},None)
            self.assertTrue(url.startswith(binding.LICENSED_MIRRORS[0]))
            return Response(url,self.license if url.endswith('/LICENSE') else raw)
        first,_=self.prepare(fetch=mirror)
        self.assertTrue(first['appearance_ready'])
        self.assertEqual(calls,[u for source in (binding.LICENSED_TABLE_URL,binding.LICENSED_LICENSE_URL)
                                for u in (source,source.replace(binding.LICENSED_BASE,binding.LICENSED_MIRRORS[0]))])
        self.assertTrue(self.prepare(fetch=AssertionError('unexpected fetch'))[0]['metadata_cache_reused'])

    def test_mirror_cannot_redirect_or_supply_changed_data(self):
        for redirect,reason in [(True,'redirected'),(False,'checksum')]:
            calls=[]
            def bad(request,timeout):
                url=request.full_url
                calls.append(url)
                if url.startswith(binding.LICENSED_BASE):
                    raise urllib.error.HTTPError(url,404,'missing',{},None)
                return Response('https://example.invalid/' if redirect else url,b'changed')
            with self.assertRaisesRegex(ValueError,reason):self.prepare(fetch=bad)
            self.assertEqual(len(calls),2)

    def test_http_error_does_not_publish_session_table(self):
        with self.assertRaisesRegex(ValueError,'download failed'):
            self.prepare(fetch=urllib.error.HTTPError(binding.LICENSED_TABLE_URL,503,'offline',{},None))
        self.assertFalse((self.state/'native-bindings').exists())
    def test_pinned_hash_mismatch_refused(self):
        def corrupt(request,timeout):return Response(request.full_url,b'wrong body')
        with self.assertRaisesRegex(ValueError,'checksum'):self.prepare(fetch=corrupt)
        self.assertFalse((self.state/'native-bindings').exists())
    def test_wrong_handler_and_authored_contract_rejected(self):
        self.table['natives']['INVENTED_NATIVE']['id']='0x999'
        with self.assertRaisesRegex(ValueError,'handler ID'):self.prepare()
        self.table['natives']['INVENTED_NATIVE']['id']='0x1122334455667788'
        self.table['natives']['INVENTED_NATIVE']['args']=3
        with self.assertRaisesRegex(ValueError,'authored contract'):self.prepare()
    def test_partial_metadata_does_not_claim_appearance_ready(self):
        missing=binding.REQUIRED_APPEARANCE_CONTRACTS[0];del self.table['natives'][missing]
        receipt,_=self.prepare();self.assertFalse(receipt['appearance_ready'])
        self.assertEqual(receipt['unsupported_required_contracts'],[missing])
    def test_title_mismatch_and_bad_pe_timestamp_refused(self):
        self.contract['title_sha256']='0'*64
        with self.assertRaisesRegex(ValueError,'title SHA'):self.prepare()
        self.contract['title_sha256']=binding.digest(self.exe);self.contract['timestamp']=124
        with self.assertRaisesRegex(ValueError,'timestamp'):self.prepare()
    def test_corrupt_cache_refetched_and_bad_output_replaced(self):
        first,_=self.prepare();Path(first['path']).write_bytes(b'corrupt')
        path=self.state/'licensed-native-metadata'/binding.LICENSED_REVISION/'native_table_full.json';path.write_bytes(b'corrupt cache')
        again,calls=self.prepare();self.assertEqual(calls,1);self.assertFalse(again['reused'])
        self.assertEqual(binding.digest(Path(again['path'])),again['sha256'])
    def test_duplicate_json_keys_and_redirect_refused(self):
        raw=b'{"build":{},"build":{},"natives":{}}'
        with self.assertRaisesRegex(ValueError,'repeats'):self.prepare(raw=raw)
        with self.assertRaisesRegex(ValueError,'redirected'):
            self.prepare(fetch=lambda request,timeout:Response('https://example.invalid/table',b'anything'))

if __name__=='__main__':unittest.main()
