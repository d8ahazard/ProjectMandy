import json
import struct
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from metadata_preparation import wait_ready,wait_prepared,continue_prepared,retry_generation_snapshot,registered_leaf_snapshot,wait_leaf_registry_quiet,preparation_leaf_options,SCHEMA
from appearance_live_probe import Refusal,BudgetReader
from pm_runtime import PRIVATE


class MetadataPreparationTests(unittest.TestCase):
    def test_only_explicit_preview_uses_per_record_metadata(self):
        self.assertEqual(preparation_leaf_options('prepared'),{'allow_partial':True})
        for mode in ('installation','qualification'):
            self.assertEqual(preparation_leaf_options(mode),{'allow_partial':False})
        for mode in ('legacy','',None,True):
            with self.subTest(mode=mode),self.assertRaises(ValueError):preparation_leaf_options(mode)

    def test_per_record_preview_never_claims_a_complete_generation(self):
        row=dict(key='synthetic.item',snapshot_complete=False,record_snapshot_verified=True,
            metadata_complete=True,ancestry_complete=True,qualifier_lookup_verified=True)
        report=registered_leaf_snapshot([row],'synthetic-title')
        self.assertEqual(report['consistency'],'per-record')
        self.assertFalse(report['enumeration_complete']);self.assertFalse(report['complete'])
        self.assertFalse(report['metadata_complete']);self.assertEqual(report['rows_unresolved'],0)
        self.assertFalse(any(key in report for key in ('pid','address','mutation_authority')))

    def quiet_fixture(self, sample):
        now=[0.];reads=[]
        def header(records=10,capacity=100,groups=1,marker=1):
            raw=bytearray(48);struct.pack_into('<II',raw,8,capacity,records)
            struct.pack_into('<I',raw,0x18,groups);raw[0x28]=marker
            return bytes(raw)
        def read(address,size):
            reads.append((address,size));pointer,raw=sample(now[0],header)
            if address==0x10000 and size==8:return struct.pack('<Q',pointer)
            if address==pointer and size==48:return raw
            self.fail('Readiness may read only the root and header')
        return mock.Mock(read=read),now,reads

    def wait_quiet(self,reader,now,**kwargs):
        def sleep(seconds):now[0]+=seconds
        return wait_leaf_registry_quiet(reader,0x10000,clock=lambda:now[0],sleep=sleep,**kwargs)

    def test_leaf_readiness_waits_for_growth_to_stop_without_scanning_rows(self):
        reader,now,reads=self.quiet_fixture(lambda t,h:(0x20000,h(records=10+min(int(t*4),3))))
        messages=[];root,header=self.wait_quiet(reader,now,deadline=5,emit=lambda m,**_:messages.append(m))
        self.assertEqual(now[0],1.75);self.assertEqual(struct.unpack('<Q',root)[0],0x20000)
        self.assertEqual(struct.unpack_from('<I',header,12)[0],13)
        self.assertTrue(messages);self.assertTrue(all(size in (8,48)for _,size in reads))

    def test_leaf_readiness_growth_cannot_extend_registration_deadline(self):
        reader,now,_=self.quiet_fixture(lambda t,h:(0x20000,h(records=10+int(t*4))))
        with self.assertRaisesRegex(TimeoutError,'registration deadline'):
            self.wait_quiet(reader,now,deadline=1.5)
        self.assertEqual(now[0],1.5)

    def test_leaf_readiness_root_or_ready_marker_change_restarts_quiet_interval(self):
        samples=(lambda t,h:(0x20000 if t<.75 else 0x30000,h()),
                 lambda t,h:(0x20000,h(marker=0 if t==.75 else 1)))
        for sample in samples:
            reader,now,_=self.quiet_fixture(sample)
            self.wait_quiet(reader,now,deadline=4)
            self.assertGreaterEqual(now[0],1.75)

    def test_leaf_readiness_invalid_ready_header_bounds_are_immediately_fatal(self):
        for fields in (dict(records=101),dict(capacity=131073),dict(groups=3),dict(groups=16384)):
            reader,now,_=self.quiet_fixture(lambda t,h:(0x20000,h(**fields)))
            with self.subTest(fields=fields),self.assertRaises(Refusal):
                self.wait_quiet(reader,now,deadline=4)
            self.assertEqual(now[0],0)

    def test_stable_enumeration_does_not_advertise_unresolved_qualifiers_as_complete_metadata(self):
        good=dict(key='synthetic.good',snapshot_complete=True,record_snapshot_verified=True,
            metadata_complete=True,ancestry_complete=True,qualifier_lookup_verified=True)
        bad=dict(good,key='synthetic.unresolved',metadata_complete=False,qualifier_lookup_verified=False,
            metadata_errors=[dict(reason='unavailable-qualifier-payload')])
        report=registered_leaf_snapshot([good,bad],'synthetic-title')
        self.assertTrue(report['enumeration_complete']);self.assertFalse(report['metadata_complete'])
        self.assertFalse(report['complete']);self.assertEqual(report['rows_unresolved'],1)
        self.assertEqual(len(report['items']),2)
        self.assertEqual(report['items'][1]['metadata_errors'][0]['reason'],'unavailable-qualifier-payload')
        self.assertTrue(registered_leaf_snapshot([good],'synthetic-title')['complete'])
        self.assertFalse(registered_leaf_snapshot([dict(good,snapshot_complete=False)],'synthetic-title')['complete'])

    def test_changed_generation_discards_attempt_and_uses_fresh_read_budget(self):
        readers=[];messages=[]
        def attempt():
            reader=BudgetReader(lambda _,size:b'x'*size,budget=8,calls=1);readers.append(reader)
            reader.read(0x10000,8)
            if len(readers)==1:raise Refusal('Bucket changed during snapshot; discard graph')
            return {'synthetic':'stable'}
        self.assertEqual(retry_generation_snapshot(attempt,deadline=10,clock=lambda:0,sleep=lambda _:None,
            emit=lambda message,**_:messages.append(message)),{'synthetic':'stable'})
        self.assertEqual(len(readers),2);self.assertIsNot(readers[0],readers[1])
        self.assertEqual([r.bytes_read for r in readers],[8,8]);self.assertEqual(len(messages),1)

    def test_continual_generation_change_stops_at_four_or_deadline(self):
        changing=mock.Mock(side_effect=Refusal('Bucket changed during snapshot; discard graph'))
        with self.assertRaisesRegex(Refusal,'Bucket changed'):
            retry_generation_snapshot(changing,deadline=10,clock=lambda:0,sleep=lambda _:None)
        self.assertEqual(changing.call_count,4)
        changing.reset_mock()
        with self.assertRaisesRegex(Refusal,'Bucket changed'):
            retry_generation_snapshot(changing,deadline=.2,clock=lambda:0,sleep=lambda _:None)
        self.assertEqual(changing.call_count,1)

    def test_vehicle_census_rereads_only_streaming_changes_with_fresh_readers(self):
        from metadata_preparation import stable_vehicle_census
        import feature_vehicle_registry
        readers=[];sleeps=[]
        def new_reader():readers.append(object());return readers[-1]
        outcomes=[Refusal('Model registry/pool changed during full census'),Refusal('Model identity/type changed during census'),{'rows':[]}]
        def census(reader,title):
            value=outcomes.pop(0)
            if isinstance(value,Exception):raise value
            return value
        with mock.patch.object(feature_vehicle_registry,'census',side_effect=census):
            self.assertEqual(stable_vehicle_census(new_reader,0x1000,sleep=sleeps.append),{'rows':[]})
        self.assertEqual(len(set(map(id,readers))),3);self.assertEqual(sleeps,[.25,.5])
        with mock.patch.object(feature_vehicle_registry,'census',side_effect=Refusal('Model pool bounds unsupported'))as other:
            with self.assertRaisesRegex(Refusal,'bounds'):stable_vehicle_census(new_reader,0x1000,sleep=sleeps.append)
            self.assertEqual(other.call_count,1)
        with mock.patch.object(feature_vehicle_registry,'census',side_effect=Refusal('Model registry/pool changed during full census'))as busy:
            with self.assertRaises(Refusal):stable_vehicle_census(new_reader,0x1000,attempts=3,sleep=lambda _:None)
            self.assertEqual(busy.call_count,3)

    def test_bad_layout_decode_pointer_budget_and_identity_errors_are_not_retried(self):
        for error in (ValueError('Mapped preparation metadata layout differs'),ValueError('Invalid qualifier encoding'),
                      Refusal('Noncanonical/null pointer or invalid size'),Refusal('Read budget exhausted'),
                      ValueError('Preparation identity changed before snapshot attempt'),
                      Refusal('Mapped TextStore detour changed during qualification'),
                      Refusal('Accessor qualification changed across text capture')):
            attempt=mock.Mock(side_effect=error)
            with self.subTest(error=str(error)),self.assertRaises(type(error)):
                retry_generation_snapshot(attempt,deadline=10,clock=lambda:0,sleep=lambda _:None)
            self.assertEqual(attempt.call_count,1)

    def fixture(self,folder,**changes):
        value=dict(schema=SCHEMA,version=1,pid=731,nonce='a'*32,state='ready')
        value.update(changes);(folder/'ready.json').write_text(json.dumps(value))

    def test_exact_owned_marker(self):
        PRIVATE.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);self.fixture(folder)
            receipt=dict(mode='preload',pid=731,identity={'image':'invented.exe','created':919})
            self.assertGreater(wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity']),0)

    def test_explicit_bootstrap_mode_is_allowed_but_gameplay_is_not(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);self.fixture(folder)
            receipt=dict(mode='metadata',pid=731,identity={'image':'invented.exe','created':919})
            self.assertGreater(wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity']),0)
            receipt['mode']='play'
            with self.assertRaises(ValueError):wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity'])
            receipt['mode']='metadata'
            with self.assertRaises(ValueError):wait_ready(receipt,folder,'a'*32,timeout=181,alive=lambda p:receipt['identity'])

    def test_wrong_nonce_pid_or_process_cannot_acknowledge(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);receipt=dict(mode='preload',pid=731,identity={'image':'invented.exe','created':919})
            for changes in ({'nonce':'b'*32},{'pid':732},{'state':'exported'},{'schema':'other'}):
                self.fixture(folder,**changes)
                with self.subTest(changes=changes),self.assertRaises(ValueError):
                    wait_ready(receipt,folder,'a'*32,alive=lambda p:receipt['identity'])
            self.fixture(folder)
            with self.assertRaises(ValueError):wait_ready(receipt,folder,'a'*32,alive=lambda p:None)

    def test_bounded_not_ready_does_not_start_another_process(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            receipt=dict(mode='preload',pid=731,identity={'image':'invented.exe','created':919})
            moments=iter((0,0,2))
            with self.assertRaises(TimeoutError):
                wait_ready(receipt,td,'a'*32,timeout=1,alive=lambda p:receipt['identity'],clock=lambda:next(moments),sleep=lambda _:None)

    def test_persistent_play_requires_exact_two_step_ack_then_one_continuation(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td);self.fixture(folder)
            receipt=dict(mode='play',persistent_preparation=True,pid=731,identity={'image':'invented.exe','created':919})
            alive=lambda _:receipt['identity']
            wait_ready(receipt,folder,'a'*32,alive=alive)
            with self.assertRaisesRegex(ValueError,'before native acknowledgement'):
                continue_prepared(receipt,folder,'a'*32,alive=alive)
            value=dict(schema=SCHEMA,version=1,pid=731,nonce='a'*32,state='exported')
            (folder/'prepared.json').write_text(json.dumps(value))
            wait_prepared(receipt,folder,'a'*32,alive=alive)
            result=continue_prepared(receipt,folder,'a'*32,alive=alive)
            self.assertEqual(result['state'],'continue');self.assertEqual(result['pid'],731)
            with self.assertRaisesRegex(ValueError,'already published'):
                continue_prepared(receipt,folder,'a'*32,alive=alive)

    def test_continuation_rejects_stale_marker_and_changed_process(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE) as td:
            folder=Path(td)
            receipt=dict(mode='play',persistent_preparation=True,pid=731,identity={'image':'invented.exe','created':919})
            value=dict(schema=SCHEMA,version=1,pid=731,nonce='a'*32,state='exported')
            for changes in ({'nonce':'b'*32},{'pid':732},{'version':True},{'state':'ready'}):
                (folder/'prepared.json').write_text(json.dumps(dict(value,**changes)))
                with self.subTest(changes=changes),self.assertRaises(ValueError):
                    wait_prepared(receipt,folder,'a'*32,alive=lambda _:receipt['identity'])
                with self.subTest(changes=changes),self.assertRaises(ValueError):
                    continue_prepared(receipt,folder,'a'*32,alive=lambda _:receipt['identity'])
            with self.assertRaises(ValueError):continue_prepared(receipt,folder,'a'*32,failed=True,alive=lambda _:None)
            self.assertFalse((folder/'continue.json').exists())
            result=continue_prepared(receipt,folder,'a'*32,failed=True,alive=lambda _:receipt['identity'])
            self.assertEqual(result['state'],'failed')


if __name__=='__main__':unittest.main()
