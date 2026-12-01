"""Synthetic recipe/transport tests: no title, catalogue payload or live actions."""
import argparse
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

SOURCE = Path(__file__).resolve().parents[1] / 'marketing/scripts/demo_session.py'
spec = importlib.util.spec_from_file_location('demo_session', SOURCE)
d = importlib.util.module_from_spec(spec)
spec.loader.exec_module(d)


def put(path, value):
    Path(path).write_text(json.dumps(value), encoding='utf-8')


def status(**values):
    return dict(appearance_persistence={}, wardrobe_gameplay={}, feature_gameplay={}, **values)


class Clock:
    def __init__(self, callback=lambda n: None): self.now = 0; self.callback = callback
    def __call__(self): return self.now
    def sleep(self, delay): self.now += delay; self.callback(self.now)


class Binding:
    def __init__(self, home): self.home=Path(home); self.path=self.home/'state.json'; self.calls=0; self.drift=False
    def verify(self):
        self.calls += 1
        if self.drift: raise d.Refused('actor/process changed')


class Replies:
    def __init__(self, statuses): self.statuses=iter(statuses); self.calls=[]
    def command(self, action, value='', number=None, timeout=90):
        self.calls.append((action,value,number))
        return {'id':str(len(self.calls)), 'ok':True, 'result':next(self.statuses) if action=='status' else {}}


class DemoTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.home=Path(self.temp.name); self.binding=Binding(self.home)

    def manifest(self):
        run=self.home/'run'; home=run/'shvi'; home.mkdir(parents=True)
        binary=self.home/'synthetic.exe'; binary.write_bytes(b'not an executable')
        value={'pid':123,'identity':{'image':str(binary.resolve()),'created':456},'binary':str(binary),
               'binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),'run':str(run),
               'native_environment':{'SHVI_HOME':str(home)}}
        path=run/'state.json'; put(path,value); return path,value

    def test_dry_run_default_does_not_query_process_or_submit(self):
        path,_=self.manifest()
        with patch.object(d.pm_runtime,'identity',side_effect=AssertionError('live read')), patch.object(d.subprocess,'run',side_effect=AssertionError('submit')), contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(d.main(['photo','--state',str(path)]),0)
        self.assertTrue(json.loads(out.getvalue())['dry_run'])
        self.assertFalse((path.parent/'shvi/demo_session.lock').exists())

    def test_state_required_and_execute_selector_required(self):
        for args in (['photo'],['ride','--state','unused','--execute']):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit): d.main(args)

    def test_hash_creation_and_manifest_drift_refuse(self):
        path,value=self.manifest()
        pinned=d.PinnedSession(path,lambda pid:value['identity']); pinned.verify()
        pinned.identity_reader=lambda pid:{**value['identity'],'created':457}
        with self.assertRaises(d.Refused): pinned.verify()
        pinned.identity_reader=lambda pid:value['identity']; path.write_text(path.read_text()+' ')
        with self.assertRaises(d.Refused): pinned.verify()
        put(path,value); Path(value['binary']).write_bytes(b'changed')
        with self.assertRaises(d.Refused): d.PinnedSession(path)

    def test_wrong_image_and_transport_home_refuse(self):
        path,value=self.manifest(); value['identity']['image']='another.exe'; put(path,value)
        with self.assertRaises(d.Refused): d.PinnedSession(path)

    def test_exact_name_full64_key_and_state_ambiguity(self):
        rows=[{'kind':'vehicle','key':'0x1234567812345678','label':'Synthetic car'},
              {'kind':'vehicle','key':'0x1234567812345679','label':'Synthetic car'}]
        self.assertEqual(d.resolve_catalogue(rows,'vehicle',key='0x1234567812345678')[0],0)
        with self.assertRaises(d.Refused): d.resolve_catalogue(rows,'vehicle',name='Synthetic car')
        variants=[{'kind':'garment','key':'0x12345678','state':hex(i),'label':'Synthetic top'} for i in (1,2)]
        with self.assertRaises(d.Refused): d.resolve_catalogue(variants,'garment',key='0x12345678')
        self.assertEqual(d.resolve_catalogue(variants,'garment',key='0x12345678',state='0x2')[0],1)

    def initial(self):
        return {'id':'control-current','ok':True,'pending':True,'result':{'wardrobe_gameplay':{'id':'job-current','pending':True}}}

    def test_pending_poll_ignores_old_job_and_submits_once(self):
        initial=self.initial(); put(self.home/'wardrobe_gameplay_reply.json',{'id':'old','completed':True,'ok':True})
        def later(now):
            if now>=.2: put(self.home/'wardrobe_gameplay_reply.json',{'id':'job-current','completed':True,'ok':True})
        clock=Clock(later); calls=[]
        def run(argv,**kw): calls.append(argv); return subprocess.CompletedProcess(argv,2,json.dumps(initial),'')
        t=d.MenuTransport(self.binding,run,clock,clock.sleep)
        result=t.command('activate','wardrobe.preview',timeout=1)
        self.assertEqual(result['id'],'control-current'); self.assertEqual(result['job_id'],'job-current')
        self.assertEqual(len(calls),1); self.assertGreaterEqual(clock.now,.2)

    def test_control_pending_waits_for_its_own_reply(self):
        put(self.home/'ui_reply.json',{'id':'old','ok':True})
        clock=Clock(lambda now: put(self.home/'ui_reply.json',{'id':'current','ok':True,'result':{}}) if now>=.2 else None)
        t=d.MenuTransport(self.binding,clock=clock,sleep=clock.sleep)
        self.assertEqual(t.finish_pending({'id':'current','pending':True},'close','',1)['id'],'current')

    def test_failed_job_stops_and_timeout_never_resubmits(self):
        put(self.home/'wardrobe_gameplay_reply.json',{'id':'job-current','completed':True,'ok':False,'message':'readback refused'})
        clock=Clock(); calls=[]
        def run(argv,**kw): calls.append(argv); return subprocess.CompletedProcess(argv,2,json.dumps(self.initial()),'')
        t=d.MenuTransport(self.binding,run,clock,clock.sleep)
        with self.assertRaisesRegex(d.Refused,'readback refused'): t.command('activate','wardrobe.preview')
        (self.home/'wardrobe_gameplay_reply.json').unlink()
        with self.assertRaises(d.Pending): t.command('activate','wardrobe.preview',timeout=.3)
        self.assertEqual(len(calls),2)  # one each explicit call, never an automatic retry

    def test_identity_drift_during_pending_stops(self):
        clock=Clock(lambda now:setattr(self.binding,'drift',True))
        t=d.MenuTransport(self.binding,clock=clock,sleep=clock.sleep)
        with self.assertRaises(d.Refused): t.finish_pending({'id':'current','pending':True},'close','',1)

    def test_subprocess_timeout_is_pending_not_retried(self):
        calls=[]
        def run(argv,**kw): calls.append(argv); raise subprocess.TimeoutExpired(argv,10)
        with self.assertRaises(d.Pending): d.MenuTransport(self.binding,run).command('close')
        self.assertEqual(len(calls),1)

    def test_mandy_wait_requires_new_revision_and_idle_verified(self):
        s=status(mandy_with_clothes={'active':False,'states_verified':True})
        s['appearance_persistence']={'enabled':True,'current_selection_verified':True,'revision':'3'}
        fresh=json.loads(json.dumps(s)); fresh['appearance_persistence']['revision']='4'
        r=Replies([s,fresh]); c=Clock(); demo=d.DemoSession(self.binding,r,c,c.sleep)
        self.assertEqual(demo.wait_mandy(3)['appearance_persistence']['revision'],'4')
        self.assertEqual(len(r.calls),2)

    def test_mandy_failure_and_stale_success_are_not_success(self):
        r=Replies([status(mandy_with_clothes={'active':False,'states_verified':False,'message':'provider refused'})])
        with self.assertRaisesRegex(d.Refused,'provider refused'): d.DemoSession(self.binding,r).wait_mandy(3)
        s=status(mandy_with_clothes={'active':False,'states_verified':True}); s['appearance_persistence']={'enabled':True,'current_selection_verified':True,'revision':3}
        r=Replies([s,s]); c=Clock()
        with self.assertRaises(d.Pending): d.DemoSession(self.binding,r,c,c.sleep).wait_mandy(3,1.5)

    def test_busy_and_unknown_status_refuse(self):
        s=status();s['wardrobe_gameplay']['pending']=True
        with self.assertRaises(d.Refused): d.DemoSession(self.binding,Replies([s])).idle()
        with self.assertRaises(d.Refused): d.DemoSession(self.binding,Replies([{}])).idle()

    def test_feature_selection_checks_exact_ui_suffix(self):
        data={'version':1,'build':1794606036,'entries':[{'kind':'weapon','key':'0x12345678','label':'Synthetic pistol'}]}
        put(self.home/'feature_catalogue.json',data)
        class FeatureTransport(Replies):
            def command(self,action,value='',number=None,timeout=90):
                if action=='set': return {'id':'set','ok':True,'result':{'rows':[{'id':value,'value':'1/1 Synthetic pistol'}]}}
                return super().command(action,value,number,timeout)
        demo=d.DemoSession(self.binding,FeatureTransport([status()]))
        self.assertEqual(demo.feature('weapon',name='Synthetic pistol')['key'],'0x12345678')

    def test_display_preserves_actual_slash_names(self):
        for name in ('Red / Black Hoodie','Metal / Polymer'):
            self.assertEqual(d.display_name(name,'Tops',1),name)
        self.assertEqual(d.display_name('Synthetic top / 0x12345678','Tops',1),'Synthetic top')
        self.assertEqual(d.display_name('0x12345678','Tops',2),'Unidentified Tops 2')

    def test_changed_frozen_page_refuses_before_wear(self):
        path=self.home/'wardrobe_reply.json';put(path,{'result':{}})
        frozen={'page_hash':d.digest(path)}; put(path,{'result':{'changed':True}})
        r=Replies([status()]);demo=d.DemoSession(self.binding,r)
        with self.assertRaises(d.Refused): demo.garment(frozen)
        self.assertEqual([c[0] for c in r.calls],['status'])

    def test_photo_closes_only_and_never_captures(self):
        s=status(open=False);s['appearance_persistence']={'enabled':True,'current_selection_verified':True}
        r=Replies([s,s]);demo=d.DemoSession(self.binding,r)
        d.execute('photo',demo,argparse.Namespace())
        self.assertEqual([c[:2] for c in r.calls],[('status',''),('close',''),('status','')])

    def test_recipe_freezes_item_before_enabling_mandy(self):
        calls=[]
        class Fake:
            def garment_selection(self,*a): calls.append('resolve');return {'immutable':'selection'}
            def enable_mandy(self): calls.append('mandy')
            def garment(self,frozen): self.frozen=frozen;calls.append('wear')
            def command(self,*a): calls.append('close')
            def idle(self): return {'open':False}
        f=Fake(); d.execute('mandywardrobe',f,argparse.Namespace(garment='Synthetic top',garment_key=None,garment_state=None))
        self.assertEqual(calls,['resolve','mandy','wear','close']); self.assertEqual(f.frozen,{'immutable':'selection'})

    def test_pending_gameplay_without_job_id_is_not_success(self):
        clock=Clock(); t=d.MenuTransport(self.binding,clock=clock,sleep=clock.sleep)
        reply={'id':'current','ok':True,'pending':True,'result':{}}
        with self.assertRaises(d.Pending): t.finish_pending(reply,'activate','wardrobe.preview',1)

    def test_feature_changed_selection_refuses_before_activate(self):
        path=self.home/'feature_catalogue.json';put(path,{'entries':[]})
        current=status(rows=[{'id':'weapons.item','value':'2/2 Another synthetic weapon'}])
        r=Replies([current]);demo=d.DemoSession(self.binding,r)
        demo.feature_choice=(path,d.digest(path),'weapons.item','1/2 Synthetic weapon')
        with self.assertRaises(d.Refused): demo.feature_action('weapons.equip')
        self.assertEqual([c[0] for c in r.calls],['status'])

    def test_failed_execution_keeps_private_partial_receipt(self):
        path,value=self.manifest();pinned=d.PinnedSession(path,lambda pid:value['identity'])
        initial=status(); initial['appearance_persistence']={'enabled':True,'current_selection_verified':True}
        class Failing(Replies):
            def command(self,action,value='',number=None,timeout=90):
                if action=='close': raise d.Refused('synthetic refusal')
                return super().command(action,value,number,timeout)
        with patch.object(d,'PinnedSession',return_value=pinned), patch.object(d,'MenuTransport',return_value=Failing([initial])), contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(d.main(['photo','--state',str(path),'--execute']),1)
        reply=json.loads(out.getvalue());receipt=json.loads(Path(reply['receipt']).read_text())
        self.assertFalse(receipt['ok']);self.assertEqual(receipt['events'][0]['action'],'status')
        self.assertFalse(receipt['resubmitted']);self.assertFalse((pinned.home/'demo_session.lock').exists())

    def test_help_needs_no_runtime_or_catalogue(self):
        with contextlib.redirect_stdout(io.StringIO()) as out, self.assertRaises(SystemExit) as exit:
            d.main(['--help'])
        self.assertEqual(exit.exception.code,0);self.assertIn('--execute',out.getvalue())


if __name__=='__main__': unittest.main()
