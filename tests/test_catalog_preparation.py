"""Synthetic lifecycle checks: no process inspection, game calls or launch."""
import json,sys,tempfile,unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock,patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
import catalog_preparation as c
from projectmandy_wardrobe import index,service

class PreparationTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup);self.root=Path(self.tmp.name)
        self.game=self.root/'game';self.game.mkdir();(self.game/'game_scarlett_master.exe').write_bytes(b'synthetic executable')
        self.run=self.root/'run';self.home=self.run/'shvi';self.home.mkdir(parents=True)
        self.context=self.root/'context.private.json';c.write_json(self.context,{'catalog_inputs':[]})
        self.profile={'catalog_mode':'legacy','game':str(self.game),'wardrobe_context':str(self.context),'catalog_directory':str(self.root/'index'),'projectmandy_addon':{'enabled':True}}
        self.owner={'image':'synthetic-host.exe','created':134404854881012839}
        self.state={'pid':31,'identity':self.owner,'run':str(self.run),'game_executable':str(self.game/'game_scarlett_master.exe'),'native_environment':{'SHVI_HOME':str(self.home)}}
    def report(self,name='registered.private.json',**extra):
        path=self.root/name
        c.write_json(path,{'schema':1,'status':'runtime_wardrobe_catalogue','read_only':True,'pid':31,'identity':self.owner,
            'registry_owner':0,'title_sha256':'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993',
            'rows':[{'key':'0x1001','category':service.hx(service.codec.signed_joaat(b'shirts')),'state_keys':['0x1'],'pedtype_values':[]}],**extra})
        return str(path)
    def prepared_vehicle_projection(self,with_name=True):
        from projectmandy_catalog.model_names import model_key
        title='a'*64;key=model_key('invented_sedan');ledger=self.root/'installation-ledger.private.json'
        registry=dict(schema='ProjectMandy.RegisteredVehicles',version=1,title_sha256=title,
            registered_complete=True,read_only=True,no_native_calls=True,items=[dict(model_key=f'0x{key:016x}',model_type=5)])
        names=dict(rows=[dict(key=f'0x{key:016x}',internal_name='invented_sedan',sources=[dict(archive='invented.rpf',entry='1')])]if with_name else[],unresolved=[])
        domains={domain:dict(discovered=1,resolved=0,non_player=0,unresolved=1)for domain in('wardrobe','weapons','vehicles')}
        document=dict(items=[dict(domain='vehicles',id='vehicle:invented',disposition='unresolved',
            blockers=['Actual class unresolved'])],domains=domains,
            coverage_report=dict(registered_vehicle_metadata=registry,installed_model_names=names))
        c.write_json(ledger,document);before=ledger.read_bytes()
        installation=dict(index_file=str(ledger),generation='invented-generation',game_identity=dict(title_sha256=title),domains=domains)
        root=self.root/'preparation';root.mkdir();staging=self.root/'staging';staging.mkdir()
        database=root/'empty.sqlite3';database.write_bytes(b'invented index')
        def indexer(context,path):
            return dict(context,catalog_index=str(database),catalog_item_count=0),dict(path=str(database),item_count=0)
        with patch('installation_catalog.prepare_installation',return_value=installation),patch('projectmandy_wardrobe.installation.query',return_value=dict(status='verified_empty',items=[],caps=dict(browse=False))):
            value=c.prepare_installed(dict(self.profile,catalog_mode='prepared'),root,staging,indexer=indexer)
        self.assertEqual(ledger.read_bytes(),before)
        return key,value

    def test_named_vehicle_candidate_reaches_feature_catalog_without_promoting_coverage(self):
        key,value=self.prepared_vehicle_projection()
        entries=c.read_json(value['feature_catalogue'])['entries']
        self.assertEqual(len(entries),1);self.assertEqual((entries[0]['kind'],entries[0]['key']),('vehicle',f'0x{key:016X}'))
        self.assertTrue(entries[0]['requires_runtime_qualification']);self.assertFalse(entries[0]['category_verified'])
        self.assertEqual(value['browser_counts'],dict(wardrobe=0,weapons=0,vehicles=1,models=0))
        self.assertTrue(value['available']);self.assertFalse(value['wardrobe_available']);self.assertFalse(value['trainer_ready'])
        browse=c.read_json(value['wardrobe_browse']);self.assertEqual(browse['status'],'verified_empty')
        self.assertEqual(browse['total_items'],0);self.assertFalse(browse['trainer_ready'])

    def test_all_empty_projection_is_not_advertised_available(self):
        _,value=self.prepared_vehicle_projection(with_name=False)
        self.assertFalse(value['available']);self.assertFalse(value['trainer_ready'])
        self.assertEqual(c.read_json(value['feature_catalogue'])['entries'],[])
        self.assertEqual(value['unavailable_domains'],['wardrobe','weapons','vehicles','models'])

    def test_zero_item_healthy_service_is_explicitly_unavailable(self):
        _,prepared=self.prepared_vehicle_projection()
        context=c.read_json(prepared['context_file'])
        status=c.status_document(self.state,context,dict(ready=True,healthy=True,generation=1),phase='prepared')
        self.assertFalse(status['available']);self.assertFalse(status['trainer_ready']);self.assertEqual(status['phase'],'unavailable')
        self.assertEqual(status['item_count'],0);self.assertEqual(status['browser_counts']['vehicles'],1)
        self.assertIn('No usable prepared clothing',status['detail'])
    def test_empty_install_bootstraps_without_personal_context(self):
        profile=dict(self.profile,wardrobe_context=str(self.root/'does-not-exist'))
        value=c.prepare(profile)
        self.assertEqual(value['state'],'awaiting_runtime');self.assertFalse(value['available'])
        context=c.read_json(value['context_file'])
        self.assertEqual(context['catalog_inputs'],[]);self.assertIn('title_sha256',context['game_identity'])
        self.assertFalse(value['catalog_complete']);self.assertNotIn('save_input',context)
    def test_prewarm_then_play_reuses_preparation_once(self):
        with patch.object(c,'prepare',return_value={'context_file':'synthetic'}) as prepare:
            profile,first=c.prepare_profile(self.profile);_,second=c.prepare_profile(profile)
        self.assertIs(first,second);prepare.assert_called_once()
    def test_empty_context_cannot_reuse_old_index_or_scene_authority(self):
        c.write_json(self.context,{'catalog_inputs':[],'catalog_index':'old-index','catalog_index_fingerprint':'old',
            'catalog_item_count':99,'scene_input':'old-scene','expected_pid':88,'expected_creation':'123'})
        context=c.read_json(c.prepare(self.profile)['context_file'])
        for field in ('catalog_index','catalog_index_fingerprint','catalog_item_count','scene_input','expected_pid','expected_creation'):self.assertNotIn(field,context)
        self.assertEqual(context['historical_scene_input'],'old-scene')
    def test_cache_reused_but_title_identity_invalidates(self):
        c.write_json(self.context,{'catalog_inputs':[self.report()]})
        first=c.prepare(self.profile);again=c.prepare(self.profile)
        self.assertTrue(again['index']['reused']);self.assertEqual(first['index']['path'],again['index']['path'])
        (self.game/'game_scarlett_master.exe').write_bytes(b'different synthetic build')
        changed=c.prepare(self.profile);self.assertNotEqual(first['index']['path'],changed['index']['path'])
    def test_corrupt_index_preserved_and_atomically_rebuilt(self):
        context={'catalog_inputs':[self.report()]};prepared,first=index.prepare(context,self.root/'index')
        Path(first['path']).write_bytes(b'not sqlite')
        updated,second=index.prepare(context,self.root/'index')
        self.assertFalse(second['reused']);self.assertEqual(updated['catalog_item_count'],1)
        self.assertEqual(len(list((self.root/'index').glob('*.invalid-*'))),1)
        self.assertFalse(list((self.root/'index').glob('*.tmp')))
    def test_status_exact_filetime_and_partial_scope(self):
        database=self.root/'index.sqlite3';database.write_bytes(b'synthetic')
        status=c.status_document(self.state,{'catalog_index':str(database),'catalog_item_count':4,'catalog_index_fingerprint':'abc'},
            {'ready':True,'healthy':True,'generation':2},phase='partial')
        self.assertIsInstance(status['creation_filetime'],str);self.assertEqual(status['creation_filetime'],'134404854881012839')
        self.assertEqual(status['item_count'],4);self.assertTrue(status['available']);self.assertFalse(status['catalog_complete'])
        self.assertEqual(status['epoch'],'abc:2')
    def test_runtime_merge_rejects_stale_identity_and_preserves_history(self):
        old=self.report('old.private.json');fresh=self.report('fresh.private.json')
        manifest={'read_only':True,'pid':31,'identity':self.owner,'game_catalog_complete':False,'catalog_inputs':[fresh]}
        merged=c.merge_runtime({'catalog_inputs':[old]},manifest,self.state)
        self.assertEqual(merged['catalog_inputs'],[fresh]);self.assertEqual(merged['historical_catalog_inputs'],[old])
        self.assertTrue(Path(old).is_file())
        with self.assertRaisesRegex(ValueError,'exact process'):c.merge_runtime({},dict(manifest,pid=32),self.state)
        c.write_json(fresh,{'read_only':True,'pid':31,'identity':dict(self.owner,created=1)})
        with self.assertRaisesRegex(ValueError,'shard process'):c.merge_runtime({},manifest,self.state)
    def test_supervisor_restarts_once_then_stops_children(self):
        prepared=c.prepare(self.profile);self.state['catalog_preparation']=prepared
        state_path=self.run/'state.private.json';c.write_json(state_path,self.state)
        ticks=[0];children=[]
        def spawn(*args,**kwargs):
            child=Mock(pid=200+len(children));child.poll.return_value=None
            child.terminate.side_effect=lambda: setattr(child.poll,'return_value',0)
            children.append(child);return child
        def sleep(_):ticks[0]+=6
        alive=lambda pid:self.owner if ticks[0]<18 else None
        c.supervise(state_path,alive=alive,popen=spawn,sleeper=sleep,clock=lambda:ticks[0])
        self.assertEqual(len(children),2);self.assertTrue(all(child.terminate.called for child in children))
        status=c.read_json(self.home/'catalog_status.json')
        self.assertEqual(status['broker']['restarts'],1);self.assertFalse(status['available'])
    def test_no_service_starts_for_reused_pid(self):
        receipt={'mode':'play','pid':31,'identity':self.owner,'addon':{'enabled':True}}
        spawn=Mock()
        with self.assertRaisesRegex(ValueError,'identity changed'):c.start(receipt,{},alive=lambda pid:dict(self.owner,created=2),popen=spawn)
        spawn.assert_not_called()
    def test_current_export_uses_configured_game_and_publishes_index(self):
        prepared=c.prepare(self.profile);self.state['catalog_preparation']=prepared
        state_path=self.run/'state.private.json';context_path=self.run/'wardrobe-context.json'
        c.write_json(state_path,self.state);c.write_json(context_path,c.read_json(prepared['context_file']))
        c.write_json(self.home/'appearance_qualification.json',{'qualified':True,'pid':31,'creation_filetime':str(self.owner['created']),
            'program':'48391B87','title_sha256':'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'})
        calls=[]
        def runner(command,env,**kwargs):
            calls.append(command);self.assertEqual(command[command.index('--exe')+1],self.state['game_executable'])
            output=Path(command[command.index('--out')+1])
            if command[2].endswith('wardrobe_catalog_export.py'):
                output.mkdir(parents=True);shard=output/'catalog-0.private.json'
                c.write_json(shard,c.read_json(self.report()))
                c.write_json(output/'manifest.private.json',{'read_only':True,'pid':31,'identity':self.owner,
                    'game_catalog_complete':False,'registered_registry_complete':True,'catalog_inputs':[str(shard)]})
            else:c.write_json(output,{'status':'snapshot','read_only':True,'pid':31,'identity':self.owner})
        value=c.refresh_registered(state_path,context_path,alive=lambda pid:self.owner,runner=runner)
        context=c.read_json(context_path)
        self.assertEqual(len(calls),2);self.assertEqual(context['catalog_item_count'],1)
        self.assertTrue(Path(context['catalog_index']).is_file());self.assertIn('scene_input',context)
        self.assertTrue(value['registered_complete']);self.assertFalse(value['catalog_complete'])
    def test_weapon_status_observes_single_writer_and_refuses_stale_capture(self):
        c.write_json(self.home/'registered-weapons.private.json',{'pid':31,'creation_filetime':str(self.owner['created'])})
        path=self.home/'feature_catalogue.json';c.write_json(path,{'entries':[{'kind':'weapon','key':'0x1'}],
            'weapon_capture_pid':31,'weapon_capture_creation':str(self.owner['created'])})
        before=path.read_bytes();self.assertEqual(c.refresh_weapons(self.state,self.home)['entries'],1)
        self.assertEqual(path.read_bytes(),before)
        with self.assertRaisesRegex(ValueError,'owned game'):c.refresh_weapons(dict(self.state,pid=32),self.home)
    def test_recovery_control_requires_exact_read_only_epoch_and_string_time(self):
        path=self.home/'catalog_recovery_request.json'
        value={'id':'31-wardrobe-1-1','pid':31,'creation_filetime':str(self.owner['created']),
            'epoch':'index:1','action':'restart_readonly_broker','operation':'catalog'}
        c.write_json(path,value);self.assertEqual(c.recovery_request(path,self.state,'index:1')['id'],value['id'])
        for values in ({'creation_filetime':self.owner['created']},{'epoch':'stale'},{'pid':32},{'operation':'apply'},{'id':'../unsafe'}):
            c.write_json(path,dict(value,**values))
            with self.assertRaisesRegex(ValueError,'exact owned read-only'):c.recovery_request(path,self.state,'index:1')
    def test_explicit_read_only_recovery_uses_one_shared_restart_budget(self):
        prepared=c.prepare(self.profile);self.state['catalog_preparation']=prepared
        state_path=self.run/'state.private.json';c.write_json(state_path,self.state)
        ticks=[0];children=[]
        def spawn(*args,**kwargs):
            child=Mock(pid=400+len(children));child.poll.return_value=None;child.terminate.side_effect=lambda:setattr(child.poll,'return_value',0);children.append(child)
            c.write_json(self.home/'wardrobe_broker_status.json',{'pid':31,'identity':self.owner,'broker_pid':child.pid,'updated_ns':c.time.time_ns(),'ready':True,'read_only':True})
            return child
        def sleep(_):
            ticks[0]+=1
            if ticks[0]<3:c.write_json(self.home/'catalog_recovery_request.json',{'id':'31-wardrobe-1-'+str(ticks[0]),'pid':31,'creation_filetime':str(self.owner['created']),
                'epoch':':'+str(len(children)),'action':'restart_readonly_broker','operation':'catalog'})
        c.supervise(state_path,alive=lambda pid:self.owner if ticks[0]<3 else None,popen=spawn,sleeper=sleep,clock=lambda:ticks[0])
        self.assertEqual(len(children),2);self.assertEqual(len(list(self.run.glob('catalog-recovery-*.private.json'))),2)
        self.assertFalse((self.home/'catalog_recovery_request.json').exists())

    def test_installation_supervisor_never_discovers_or_reindexes_gameplay_metadata(self):
        index_path=self.root/'prepared.sqlite3';index_path.write_bytes(b'invented readonly index')
        c.write_json(self.context,{'catalog_inputs':[],'catalog_index':str(index_path),
            'catalog_index_fingerprint':'synthetic','catalog_mode':'installation',
            'installation_catalog':'invented-static-report','save_input':'invented-save'})
        self.state['catalog_preparation']={'mode':'installation','context_file':str(self.context)}
        state_path=self.run/'state.private.json';c.write_json(state_path,self.state)
        c.write_json(self.home/'appearance_qualification.json',dict(qualified=True,pid=31,
            creation_filetime=str(self.owner['created']),program='48391B87',
            title_sha256='e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'))
        c.write_json(self.home/'registered-weapons.private.json',{'pid':31})
        ticks=[0];children=[]
        def spawn(argv,**kwargs):
            children.append(argv);child=Mock(pid=401);child.poll.return_value=None
            child.terminate.side_effect=lambda:setattr(child.poll,'return_value',0)
            c.write_json(self.home/'wardrobe_broker_status.json',{'pid':31,'identity':self.owner,
                'broker_pid':401,'updated_ns':c.time.time_ns(),'ready':True,'read_only':True})
            return child
        def sleep(_):ticks[0]+=1
        with patch.object(c,'refresh_registered',side_effect=AssertionError('midgame catalog discovery'))as discover,patch.object(c,'refresh_weapons',side_effect=AssertionError('midgame weapon discovery'))as weapons:
            c.supervise(state_path,alive=lambda pid:self.owner if ticks[0]<2 else None,
                popen=spawn,sleeper=sleep,clock=lambda:ticks[0])
        self.assertEqual(len(children),1)
        self.assertTrue(children[0][2].endswith('wardrobe_broker.py'))
        discover.assert_not_called();weapons.assert_not_called()


    def test_reused_session_log_files_do_not_prevent_readonly_broker_start(self):
        prepared=c.prepare(self.profile);self.state['catalog_preparation']=prepared
        state_path=self.run/'state.private.json';c.write_json(state_path,self.state)
        old=self.run/'wardrobe-broker-1.log';old.write_text('prior session evidence')
        ticks=[0];children=[]
        def spawn(argv,**kwargs):
            child=Mock(pid=700+len(children));child.poll.return_value=None
            child.terminate.side_effect=lambda:setattr(child.poll,'return_value',0)
            children.append(child)
            c.write_json(self.home/'wardrobe_broker_status.json',{'pid':31,'identity':self.owner,
                'broker_pid':child.pid,'updated_ns':c.time.time_ns(),'ready':True,'read_only':True})
            return child
        def sleep(_):ticks[0]+=1
        for _ in range(2):
            ticks[0]=0
            c.supervise(state_path,alive=lambda pid:self.owner if ticks[0]<1 else None,
                        popen=spawn,sleeper=sleep,clock=lambda:ticks[0])
        self.assertEqual(len(children),2)
        self.assertEqual(old.read_text(),'prior session evidence')
        self.assertEqual(len(list(self.run.glob('wardrobe-broker-31-*.log'))),2)

    def test_stale_broker_readiness_is_not_accepted_for_current_play(self):
        prepared=c.prepare(self.profile);self.state['catalog_preparation']=prepared
        state_path=self.run/'state.private.json';c.write_json(state_path,self.state)
        c.write_json(self.home/'wardrobe_broker_status.json',{'pid':30,'identity':self.owner,
            'broker_pid':701,'updated_ns':c.time.time_ns(),'ready':True,'read_only':True})
        ticks=[0];samples=[]
        child=Mock(pid=701);child.poll.return_value=None
        child.terminate.side_effect=lambda:setattr(child.poll,'return_value',0)
        def sleep(_):
            samples.append(c.read_json(self.home/'catalog_status.json'));ticks[0]+=1
        c.supervise(state_path,alive=lambda pid:self.owner if ticks[0]<1 else None,
                    popen=lambda *a,**k:child,sleeper=sleep,clock=lambda:ticks[0])
        self.assertFalse(samples[0]['broker']['ready']);self.assertFalse(samples[0]['available'])

    def test_older_finalizer_does_not_overwrite_new_game_status(self):
        prepared=c.prepare(self.profile);self.state['catalog_preparation']=prepared
        state_path=self.run/'state.private.json';c.write_json(state_path,self.state)
        ticks=[0];new={'pid':32,'identity':dict(self.owner,created=2),'available':True}
        child=Mock(pid=701);child.poll.return_value=None
        child.terminate.side_effect=lambda:setattr(child.poll,'return_value',0)
        def sleep(_):
            c.write_json(self.home/'catalog_status.json',new);ticks[0]+=1
        c.supervise(state_path,alive=lambda pid:self.owner if ticks[0]<1 else None,
                    popen=lambda *a,**k:child,sleeper=sleep,clock=lambda:ticks[0])
        self.assertEqual(c.read_json(self.home/'catalog_status.json'),new)

if __name__=='__main__':unittest.main()
