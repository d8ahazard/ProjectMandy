import copy
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock
import threading
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from installation_catalog import CatalogPreparationError, archive_inventory, prepare_installation, validate_report,mapping_identity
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
    @unittest.skipUnless(sys.platform=='win32','junctions are Windows-only')
    def test_archive_scan_skips_dangling_and_foreign_junctions(self):
        import subprocess
        from installation_catalog import installed_archives
        with tempfile.TemporaryDirectory() as td:
            game,outside=Path(td)/'game',Path(td)/'outside'
            (game/'sub').mkdir(parents=True);outside.mkdir()
            (game/'a.rpf').write_bytes(b'x');(game/'sub'/'B.RPF').write_bytes(b'x');(outside/'c.rpf').write_bytes(b'x')
            gone=Path(td)/'gone';gone.mkdir()
            for name,target in (('dead',gone),('linked',outside)):
                subprocess.run(['cmd','/c','mklink','/J',str(game/name),str(target)],check=True,capture_output=True)
            gone.rmdir()
            self.assertEqual(installed_archives(game),sorted([game/'a.rpf',game/'sub'/'B.RPF']))

    def test_bundled_name_requires_exact_table_tuple_and_independent_application(self):
        title='a'*64;value=report(title=title);item=value['items'][0]
        item['label_source']=dict(kind='bundled_mapping',origin='bundled_clothing_mapping',scope='base_garment_key_category',
                                  title_sha256=title,locale='en-US',key=11,category=13)
        entries=[dict(key='0x0000000b',category='0x0000000d',label='Invented shirt',scope='base_garment_key_category')]
        with mock.patch('projectmandy_catalog.bundled.load',return_value=entries):
            validate_report(value,title_sha256=title,locale='en-US')
            for mutation in ('name','key','category','body','application'):
                bad=copy.deepcopy(value);row=bad['items'][0]
                if mutation=='name':row['label']='Another invented shirt'
                elif mutation=='key':row['native_key']=44
                elif mutation=='category':row['slot']=44
                elif mutation=='body':row['proof']['body_link']=False
                else:row['application_mapped']=False
                with self.subTest(mutation=mutation),self.assertRaises(CatalogPreparationError):
                    validate_report(bad,title_sha256=title,locale='en-US')

    def test_prepared_deferred_archives_require_exact_current_header_evidence(self):
        value=report();value.update(catalog_mode='prepared',status='prepared',prepared_metadata_only=True,
            trainer_ready=False,coverage_complete=False,archive_inventory_complete=False)
        evidence=dict(schema=value['schema'],version=1,title_sha256='abc',locale='en-US',generation=value['generation'],
            status='runtime_required',scan_policy='metadata-first',archive_directory_headers_complete=True,
            archive_directories_complete=False,archive_inventory_complete=False,nested_inventory_complete=False,
            runtime_handoff_ready=True,deferred_archives=[dict(archive='invented.rpf',entries=42,
                reason='Synthetic deferred payloads',count_basis='declared-header',table_decoded=False)])
        value['archive_preparation']=evidence;archives=[dict(path='invented.rpf')]
        validate_report(value,title_sha256='abc',locale='en-US',allow_unresolved=True,expected_archives=archives)
        for failure in ('missing','bad-headers','unknown-archive','wrong-title','wrong-locale','wrong-generation','no-current-snapshot'):
            invalid=copy.deepcopy(value);expected=archives
            if failure=='missing':invalid.pop('archive_preparation')
            elif failure=='bad-headers':invalid['archive_preparation']['archive_directory_headers_complete']=False
            elif failure=='unknown-archive':invalid['archive_preparation']['deferred_archives'][0]['archive']='unregistered.rpf'
            elif failure=='wrong-title':invalid['archive_preparation']['title_sha256']='other-title'
            elif failure=='wrong-locale':invalid['archive_preparation']['locale']='fr-FR'
            elif failure=='wrong-generation':invalid['archive_preparation']['generation']='another-generation'
            elif failure=='no-current-snapshot':expected=None
            with self.subTest(failure=failure),self.assertRaises(CatalogPreparationError):
                validate_report(invalid,title_sha256='abc',locale='en-US',allow_unresolved=True,expected_archives=expected)
        qualification=copy.deepcopy(value)
        qualification.update(catalog_mode='qualification',status='qualification',qualification_session=True,disposable_data=True)
        with self.assertRaises(CatalogPreparationError):
            validate_report(qualification,title_sha256='abc',locale='en-US',allow_unresolved=True,expected_archives=archives)
        with self.assertRaises(CatalogPreparationError):validate_report(value,title_sha256='abc',locale='en-US')

    def test_mapping_identity_includes_metadata_producers_only(self):
        with tempfile.TemporaryDirectory()as td:
            root=Path(td);(root/'tools').mkdir()
            names=('weapon_names_probe.py','feature_vehicle_registry.py','wardrobe_names_probe.py','unrelated_ui.py')
            for name in names:(root/'tools'/name).write_text('# invented mapper')
            with mock.patch('installation_catalog.REPO',root):first=mapping_identity()
            self.assertEqual(set(first),{'tools/'+name for name in names[:-1]})
            (root/'tools/wardrobe_names_probe.py').write_text('# changed metadata producer')
            with mock.patch('installation_catalog.REPO',root):second=mapping_identity()
            self.assertNotEqual(first,second)

    def test_mapping_provenance_references_cannot_point_to_missing_graph(self):
        value=report();value['items'][0].update(qualifier_ancestry_keys=['0x0000000b'],pedtype_policy_key=None)
        with self.assertRaisesRegex(CatalogPreparationError,'provenance table'):
            validate_report(value,title_sha256='abc',locale='en-US')

    def test_prepared_wardrobe_names_require_locale_and_item_projection(self):
        title='a'*64;value=report(title=title)
        source=dict(kind='localized',origin='preparation_textstore',domain='wardrobe',producer='read_only_typed_TextStore',
            runtime_text_verified=True,key=17,title_sha256=title,locale='en-US',producer_sha256='b'*64,item_projection_sha256='c'*64)
        value['items'][0]['label_source']=source
        validate_report(value,title_sha256=title,locale='en-US')
        for key,replacement in (('locale','fr-FR'),('item_projection_sha256',None)):
            invalid=copy.deepcopy(value);invalid['items'][0]['label_source'][key]=replacement
            with self.subTest(key=key),self.assertRaisesRegex(CatalogPreparationError,'exact name'):
                validate_report(invalid,title_sha256=title,locale='en-US')

    def test_default_offline_parse_finishes_before_runtime_and_is_not_repeated(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            home=Path(td);game=home/'game';game.mkdir();(game/'game_scarlett_master.exe').write_bytes(b'Invented runtime')
            header=bytearray(64);header[:4]=b'9FPR';struct.pack_into('<I',header,4,64);(game/'invented.rpf').write_bytes(header)
            profile=dict(game=str(game),catalog_directory=str(home/'catalog'));events=[]
            parsed=([],{},[])
            def scan(tool,request,output):
                events.append('reader')
                (output/'catalog.private.json').write_text(json.dumps(dict(status='blocked',archive_inventory_complete=True)))
            def parse(output,*,emit=None):events.append('offline-parse');return parsed
            def runtime(spec,job,nonce):events.append('runtime');return dict(state='exported')
            def finalize(request,output,snapshot,*,preparsed=None):
                events.append('join');self.assertIs(preparsed,parsed)
                (output/'catalog.private.json').write_text(json.dumps(report(request['installation']['title_sha256'],request['generation'])))
            with mock.patch('installation_mapping._metadata',side_effect=parse)as parser,mock.patch('installation_mapping.finalize',side_effect=finalize):
                result=prepare_installation(profile,runner=scan,runtime_prepare=runtime)
                self.assertTrue(result['ready']);self.assertEqual(parser.call_count,1)
                self.assertTrue(prepare_installation(profile,runner=scan,runtime_prepare=runtime)['reused'])
                self.assertEqual(parser.call_count,1)
            self.assertEqual(events,['reader','offline-parse','runtime','join'])

    def test_offline_parse_failure_never_starts_runtime(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            home=Path(td);game=home/'game';game.mkdir();(game/'game_scarlett_master.exe').write_bytes(b'Invented runtime')
            header=bytearray(64);header[:4]=b'9FPR';struct.pack_into('<I',header,4,64);(game/'invented.rpf').write_bytes(header)
            def scan(tool,request,output):
                (output/'catalog.private.json').write_text(json.dumps(dict(status='blocked',archive_inventory_complete=True)))
            runtime=mock.Mock()
            with mock.patch('installation_mapping._metadata',side_effect=ValueError('Invented decode failure')):
                with self.assertRaisesRegex(CatalogPreparationError,'Invented decode failure'):
                    prepare_installation(dict(game=str(game),catalog_directory=str(home/'catalog')),runner=scan,runtime_prepare=runtime)
            runtime.assert_not_called()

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
            self.assertNotIn('\n ',Path(first['index_file']).read_text())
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

    def _fixture(self, td):
        home=Path(td);game=home/'game';game.mkdir();(game/'game_scarlett_master.exe').write_bytes(b'Invented executable')
        header=bytearray(64);header[:4]=b'9FPR';struct.pack_into('<I',header,4,64);(game/'invented.rpf').write_bytes(header)
        return home,game

    def _deferred(self):
        calls=[]
        def scan(tool,request,output):
            calls.append('reader');(output/'payload.meta').write_bytes(b'invented scan payload')
            (output/'request.private.json').write_text(json.dumps(request))
            (output/'archive-inventory.private.json').write_text('[]')
            (output/'catalog.private.json').write_text(json.dumps(dict(status='runtime_required',archive_inventory_complete=True,
                generation=request['generation'],title_sha256=request['installation']['title_sha256'],locale=request['locale'])))
        def runtime(spec,job,nonce):calls.append('runtime');return dict(state='exported')
        def finalize(request,output,snapshot):
            calls.append('finalize');self.assertEqual(read(output/'catalog.private.json')['generation'],request['generation'])
            self.assertTrue((output/'payload.meta').is_file())
            (output/'catalog.private.json').write_text(json.dumps(report(request['installation']['title_sha256'],request['generation'])))
        read=lambda path:json.loads(Path(path).read_text())
        return calls,scan,runtime,finalize

    def test_catalog_survives_code_and_write_time_changes(self):
        import os
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            home,game=self._fixture(td);calls,scan,runtime,finalize=self._deferred()
            profile=dict(game=str(game),catalog_directory=str(home/'catalog'),installation_catalog_reader=dict(sha256='reader-v1'))
            first=prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=finalize)
            profile['installation_catalog_reader']=dict(sha256='reader-v2')
            os.utime(game/'invented.rpf',ns=(1,1))
            with mock.patch('installation_catalog.mapping_identity',return_value={'tools/changed.py':'new'}):
                second=prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=finalize)
            self.assertTrue(second['reused']);self.assertEqual(second['generation'],first['generation'])
            self.assertEqual(calls,['reader','runtime','finalize'])

    def test_failed_mapping_keeps_scan_and_retry_skips_reader(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            home,game=self._fixture(td);calls,scan,runtime,finalize=self._deferred()
            profile=dict(game=str(game),catalog_directory=str(home/'catalog'))
            def broken(request,output,snapshot):raise ImportError('invented missing module')
            with self.assertRaisesRegex(CatalogPreparationError,'invented missing module')as caught:
                prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=broken)
            self.assertTrue(json.loads(Path(caught.exception.report).read_text())['archive_scan_retained'])
            self.assertFalse(list((home/'catalog/installation').glob('.pending-*')))
            result=prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=finalize)
            self.assertTrue(result['ready']);self.assertEqual(calls,['reader','runtime','runtime','finalize'])
            self.assertFalse(list((home/'catalog/installation').glob('scan-*')))

    def _legacy_pending(self,td):
        home,game=self._fixture(td);calls,scan,runtime,finalize=self._deferred()
        root=home/'catalog/installation';legacy=root/'.pending-0123';legacy.mkdir(parents=True)
        scan(None,dict(generation='old-generation',locale='en-US',installation=archive_inventory(game)),legacy)
        calls.clear()
        run=lambda:prepare_installation(dict(game=str(game),catalog_directory=str(home/'catalog')),
            runner=scan,runtime_prepare=runtime,finalizer=finalize)
        return calls,legacy,run

    def test_abandoned_pending_scan_from_older_build_is_adopted(self):
        import installation_catalog
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td,\
                mock.patch.object(installation_catalog,'SCAN_FORMAT',installation_catalog.LEGACY_SCAN_FORMAT):
            calls,legacy,run=self._legacy_pending(td);result=run()
            self.assertTrue(result['ready']);self.assertEqual(calls,['runtime','finalize']);self.assertFalse(legacy.exists())

    def test_newer_scan_format_rescans_and_keeps_the_legacy_scan(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            calls,legacy,run=self._legacy_pending(td);result=run()
            self.assertTrue(result['ready']);self.assertEqual(calls,['reader','runtime','finalize']);self.assertTrue(legacy.exists())

    def test_old_format_generation_folder_is_reused(self):
        from installation_catalog import _digest,MAPPER_VERSION
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            home,game=self._fixture(td);snapshot=archive_inventory(game)
            stamp=dict(mapper_version=MAPPER_VERSION,source=snapshot,locale='en-US',reader_sha256='old',
                mapping_source={'tools/old.py':'old'},catalog_mode='installation')
            folder=home/'catalog/installation'/_digest(stamp);folder.mkdir(parents=True)
            (folder/'generation.private.json').write_text(json.dumps(stamp))
            (folder/'catalog.private.json').write_text(json.dumps(report(snapshot['title_sha256'],folder.name)))
            reader=mock.Mock()
            result=prepare_installation(dict(game=str(game),catalog_directory=str(home/'catalog')),runner=reader)
            reader.assert_not_called();self.assertTrue(result['reused']);self.assertEqual(result['generation'],folder.name)

    def test_other_storage_folder_catalog_is_copied_through_registry(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            home,game=self._fixture(td);calls,scan,runtime,finalize=self._deferred()
            registry=str(home/'registry.json')
            first=prepare_installation(dict(game=str(game),catalog_directory=str(home/'first'),catalog_registry=registry),
                runner=scan,runtime_prepare=runtime,finalizer=finalize)
            second=prepare_installation(dict(game=str(game),catalog_directory=str(home/'second'),catalog_registry=registry),
                runner=scan,runtime_prepare=runtime,finalizer=finalize)
            self.assertTrue(second['reused']);self.assertEqual(calls,['reader','runtime','finalize'])
            self.assertTrue(Path(first['index_file']).is_file())
            imported=Path(second['index_file']).parent
            self.assertEqual(imported.parents[1],home/'second');self.assertFalse((imported/'payload.meta').exists())
            with mock.patch('installation_catalog.MAPPER_VERSION',99):
                prepare_installation(dict(game=str(game),catalog_directory=str(home/'second'),catalog_registry=registry),
                    runner=scan,runtime_prepare=runtime,finalizer=finalize)
            self.assertEqual(calls,['reader','runtime','finalize','runtime','finalize'])

    def test_mapper_version_bump_reuses_published_scan(self):
        with tempfile.TemporaryDirectory(dir=PRIVATE/'temp')as td:
            home,game=self._fixture(td);calls,scan,runtime,finalize=self._deferred()
            profile=dict(game=str(game),catalog_directory=str(home/'catalog'))
            first=prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=finalize)
            with mock.patch('installation_catalog.MAPPER_VERSION',99):
                second=prepare_installation(profile,runner=scan,runtime_prepare=runtime,finalizer=finalize)
            self.assertNotEqual(first['generation'],second['generation'])
            self.assertEqual(calls,['reader','runtime','finalize','runtime','finalize'])
            self.assertTrue(Path(first['index_file']).is_file())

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
