import copy
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import threading
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from installation_catalog import CatalogPreparationError, archive_inventory, prepare_installation, validate_report
from pm_runtime import PRIVATE


def report(title='abc', generation='generation'):
    source = {'kind': 'localized', 'key': 17, 'archive': 'test.rpf', 'entry': '0'}
    common = {'disposition': 'selectable', 'label_source': source, 'application_mapped': True,
              'proof': {'definition_link': True, 'category_link': True}}
    items = [dict(common, id='w:invented-shirt', domain='wardrobe', label='Invented shirt',
        category='Tops', native_key=11, state=12, slot=13, body='female',
        proof=dict(common['proof'], state_link=True, body_link=True)),
        dict(common, id='g:invented-launcher', domain='weapons', label='Invented launcher',
            category='Launchers', weapon_key=21, weapon_group=22, equip_model=23,
            proof=dict(common['proof'], equip_link=True)),
        dict(common, id='v:invented-bike', domain='vehicles', label='Invented bicycle',
            category='Bicycles', model_key=31, proof=dict(common['proof'], model_link=True))]
    return dict(schema='ProjectMandy.InstallationCatalog', version=1, title_sha256=title,
        locale='en-US', generation=generation, status='ready', coverage_complete=True,
        domains={name: dict(discovered=1, resolved=1, non_player=0, unresolved=0)
                 for name in ('wardrobe', 'weapons', 'vehicles')}, items=items)


class InstallationCatalogTests(unittest.TestCase):
    def test_coverage_and_mapping_are_both_required(self):
        value = report()
        validate_report(value, title_sha256='abc', locale='en-US')
        for change in ('coverage', 'mapping', 'body', 'name', 'authority'):
            candidate = copy.deepcopy(value)
            if change == 'coverage': candidate['coverage_complete'] = False
            if change == 'mapping': candidate['items'][0]['proof']['state_link'] = False
            if change == 'body': candidate['items'][0]['body'] = 'unknown'
            if change == 'name': candidate['items'][0]['label'] = 'Unknown shirt 123'
            if change == 'authority': candidate['items'][0]['process_address'] = 123
            with self.subTest(change=change), self.assertRaises(CatalogPreparationError):
                validate_report(candidate, title_sha256='abc', locale='en-US')

    def test_no_disappearing_or_duplicate_definitions(self):
        value = report(); value['domains']['wardrobe']['discovered'] = 2
        with self.assertRaises(CatalogPreparationError):
            validate_report(value, title_sha256='abc', locale='en-US')
        value = report(); value['items'].append(value['items'][0])
        with self.assertRaises(CatalogPreparationError):
            validate_report(value, title_sha256='abc', locale='en-US')

    def test_unresolved_entries_block_readiness_not_hide(self):
        value = report(); value['items'].append(dict(id='w:unresolved', domain='wardrobe',
            disposition='unresolved', blockers=['missing original item-name linkage']))
        value['domains']['wardrobe'].update(discovered=2, unresolved=1)
        with self.assertRaisesRegex(CatalogPreparationError, 'wardrobe'):
            validate_report(value, title_sha256='abc', locale='en-US')

    def test_normal_prepared_mode_accounts_unresolved_without_claiming_complete_or_disposable(self):
        with tempfile.TemporaryDirectory()as td:
            home=Path(td);game=home/'game';game.mkdir();(game/'game_scarlett_master.exe').write_bytes(b'Invented executable')
            archive=bytearray(64);archive[:4]=b'9FPR';struct.pack_into('<I',archive,4,64);(game/'invented.rpf').write_bytes(archive)
            calls=[]
            def reader(tool,request,output):
                calls.append(request);value=report(request['installation']['title_sha256'],request['generation'])
                value.update(archive_inventory_complete=True)
                value['items'].append(dict(id='unresolved',domain='wardrobe',disposition='unresolved',blockers=['No exact name']))
                value['domains']['wardrobe'].update(discovered=2,unresolved=1)
                (output/'catalog.private.json').write_text(json.dumps(value))
            profile=dict(game=str(game),catalog_directory=str(home/'catalog'),catalog_mode='prepared')
            first=prepare_installation(profile,runner=reader);second=prepare_installation(profile,runner=reader)
            self.assertEqual(first['state'],'prepared');self.assertFalse(first['trainer_ready']);self.assertFalse(first['coverage_complete'])
            self.assertTrue(second['reused']);self.assertEqual(len(calls),1)
            value=json.loads(Path(first['index_file']).read_text());self.assertEqual(len(value['items']),4)
            self.assertNotIn('disposable_data',value);self.assertNotIn('qualification_session',value)
            with self.assertRaises(CatalogPreparationError):validate_report(value,title_sha256=value['title_sha256'],locale='en-US')

    def test_installation_generation_reuses_and_invalidates(self):
        (PRIVATE/'temp').mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp') as td:
            home = Path(td); game = home/'game'; game.mkdir()
            (game/'game_scarlett_master.exe').write_bytes(b'Invented executable fixture')
            archive = bytearray(64); archive[:4] = b'9FPR'; struct.pack_into('<I', archive, 4, 64)
            (game/'invented.rpf').write_bytes(archive)
            calls = []
            def reader(tool, request, output):
                calls.append(request)
                value = report(request['installation']['title_sha256'], request['generation'])
                (output/'catalog.private.json').write_text(json.dumps(value))
            profile = dict(game=str(game), catalog_directory=str(home/'catalog'),
                installation_catalog_reader=dict(path='synthetic', sha256='reader-v1'))
            first = prepare_installation(profile, runner=reader)
            second = prepare_installation(profile, runner=reader)
            self.assertFalse(first['reused']); self.assertTrue(second['reused']); self.assertEqual(len(calls), 1)
            # A graphics-only edit does not invalidate metadata.
            profile['resolution'] = '1920x1080'
            self.assertEqual(prepare_installation(profile, runner=reader)['generation'], first['generation'])
            # A real directory-byte edit does invalidate it.
            archive[32] = 1; (game/'invented.rpf').write_bytes(archive)
            third = prepare_installation(profile, runner=reader)
            self.assertNotEqual(third['generation'], first['generation']); self.assertEqual(len(calls), 2)

    def test_failed_generation_preserves_previous(self):
        (PRIVATE/'temp').mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp') as td:
            home = Path(td); game = home/'game'; game.mkdir()
            (game/'game_scarlett_master.exe').write_bytes(b'Invented executable')
            archive = bytearray(64); archive[:4] = b'9FPR'; struct.pack_into('<I', archive, 4, 64)
            (game/'invented.rpf').write_bytes(archive)
            profile = dict(game=str(game), catalog_directory=str(home/'catalog'))
            def good(tool, req, out):
                (out/'catalog.private.json').write_text(json.dumps(report(req['installation']['title_sha256'], req['generation'])))
            first = prepare_installation(profile, runner=good)
            archive[33] = 1; (game/'invented.rpf').write_bytes(archive)
            def broken(*args): raise ValueError('invented unresolved relationship')
            with self.assertRaisesRegex(CatalogPreparationError, 'unresolved') as caught:
                prepare_installation(profile, runner=broken)
            self.assertTrue(Path(first['index_file']).is_file())
            self.assertEqual(json.loads(Path(caught.exception.report).read_text())['state'], 'blocked')

    def test_runtime_snapshot_is_one_prelaunch_stage_and_not_completeness(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp') as td:
            home=Path(td);game=home/'game';game.mkdir();(game/'game_scarlett_master.exe').write_bytes(b'Invented executable')
            header=bytearray(64);header[:4]=b'9FPR';struct.pack_into('<I',header,4,64);(game/'invented.rpf').write_bytes(header)
            profile=dict(game=str(game),catalog_directory=str(home/'catalog'));calls=[]
            def scan(tool,request,output):
                (output/'catalog.private.json').write_text(json.dumps(dict(status='blocked',archive_inventory_complete=True)))
            def runtime(spec,job,nonce):
                calls.append((job,nonce));self.assertEqual(len(nonce),32)
                self.assertEqual(job.parent,home/'catalog/runtime-jobs')
                for name,state in (('ready.json','ready'),('prepared.json','exported')):
                    (job/name).write_text(json.dumps(dict(schema='ProjectMandy.MetadataPreparation',version=1,
                        pid=731,nonce=nonce,state=state)))
                (job/'static-report.private.json').write_text(json.dumps({'schema':'Invented.Metadata','records':[]}))
                return dict(state='exported',title_sha256='synthetic')
            def finalize(request,output,snapshot):
                self.assertEqual(snapshot['state'],'exported')
                (output/'catalog.private.json').write_text(json.dumps(report(request['installation']['title_sha256'],request['generation'])))
            first=prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=finalize)
            job,nonce=calls[0]
            for name in ('ready.json','prepared.json','static-report.private.json'):
                self.assertTrue((job/name).is_file(),name)
            self.assertEqual(json.loads((job/'prepared.json').read_text())['nonce'],nonce)
            # Atomic index publication cannot carry live PID/nonce authority.
            generation=Path(first['index_file']).parent
            self.assertFalse((generation/'runtime-preparation').exists())
            self.assertFalse(list(generation.rglob('ready.json')))
            self.assertFalse(list(generation.rglob('prepared.json')))
            second=prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=finalize)
            self.assertTrue(first['ready']);self.assertTrue(second['reused']);self.assertEqual(len(calls),1)
            self.assertTrue((job/'prepared.json').is_file())
            header[33]=1;(game/'invented.rpf').write_bytes(header)
            def incomplete(request,output,snapshot):
                value=report(request['installation']['title_sha256'],request['generation']);value['coverage_complete']=False
                (output/'catalog.private.json').write_text(json.dumps(value))
            with self.assertRaises(CatalogPreparationError):
                prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=incomplete)
            self.assertTrue(Path(first['index_file']).is_file())
            failed_job=calls[-1][0]
            self.assertNotEqual(failed_job,job)
            self.assertTrue((failed_job/'ready.json').is_file())
            self.assertTrue((failed_job/'prepared.json').is_file())
            self.assertEqual(json.loads((failed_job/'failure.private.json').read_text())['state'],'blocked')

    def test_concurrent_requests_join_one_preparation(self):
        (PRIVATE/'temp').mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp') as td:
            home=Path(td);game=home/'game';game.mkdir();(game/'game_scarlett_master.exe').write_bytes(b'Invented executable')
            header=bytearray(64);header[:4]=b'9FPR';struct.pack_into('<I',header,4,64);(game/'invented.rpf').write_bytes(header)
            profile=dict(game=str(game),catalog_directory=str(home/'catalog'))
            entered=threading.Event();release=threading.Event();calls=[]
            def reader(tool,request,output):
                calls.append(request['generation']);entered.set()
                if not release.wait(5):raise AssertionError('Synthetic reader release timed out')
                (output/'catalog.private.json').write_text(json.dumps(report(request['installation']['title_sha256'],request['generation'])))
            with ThreadPoolExecutor(2)as pool:
                first=pool.submit(prepare_installation,profile,runner=reader)
                self.assertTrue(entered.wait(5));second=pool.submit(prepare_installation,profile,runner=reader)
                release.set();results=[first.result(timeout=10),second.result(timeout=10)]
            self.assertEqual(len(calls),1);self.assertEqual({x['generation']for x in results},{calls[0]})
            self.assertEqual(sorted(x['reused']for x in results),[False,True])


if __name__ == '__main__': unittest.main()
