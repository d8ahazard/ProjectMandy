"""Process-role regressions; mocked hosts and hidden windows owned by this test."""
import ctypes,os,pathlib,sys,unittest,json,tempfile
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
import pm_runtime as runtime

def window(kind='ProjectMandyLauncher',pid=42,root=None):
    return {'pid':pid,'class':kind,'root_pid':pid,'root_class':root or kind}

class RoleTests(unittest.TestCase):
    def setUp(self):self.identity={'image':'E:/private/victory.exe','created':123456789}
    def test_only_exact_launcher_and_owned_auxiliary_windows_qualify(self):
        self.assertTrue(runtime._launcher_windows_only(42,[window()]))
        self.assertTrue(runtime._launcher_windows_only(42,[window(),window('#32770',root='ProjectMandyLauncher')]))
        for windows in (None,[],[window('ProjectMandy')],[window('Other')],
                [window(),window('ProjectMandy',root='ProjectMandyLauncher')],
                [window(),window('UnknownHost')],[window(pid=99)],
                [window(),dict(window('#32770',root='ProjectMandyLauncher'),root_pid=99)]):
            with self.subTest(windows=windows):self.assertFalse(runtime._launcher_windows_only(42,windows))
    def test_observed_hidden_launcher_utilities_do_not_reclassify_game_hosts(self):
        utilities=[dict(window(kind,root='#32769'),root_pid=9488,visible=False) for kind in ('ComboLBox','GDI+ Hook Window Class','IME','MSCTFIME UI')]
        self.assertTrue(runtime._launcher_windows_only(42,[window(),*utilities]))
        self.assertFalse(runtime._launcher_windows_only(42,[window(),dict(window('ProjectMandy'),visible=False)]))
        self.assertFalse(runtime._launcher_windows_only(42,[window(),dict(window('UnknownHost'),visible=False)]))
        self.assertFalse(runtime._launcher_windows_only(42,[window(),dict(utilities[0],visible=True)]))
        for visible in (False,True):self.assertTrue(runtime._launcher_windows_only(42,[window(),dict(window('tooltips_class32'),visible=visible)]))
        self.assertFalse(runtime._launcher_windows_only(42,[window(),dict(window('tooltips_class32'),root_pid=99)]))
    def test_process_generation_is_checked_before_and_after_window_role(self):
        changed=dict(self.identity,created=999)
        for identities in ([changed],[self.identity,changed],[self.identity,None]):
            with self.subTest(identities=identities),patch.object(runtime,'identity',side_effect=identities),patch.object(runtime,'_process_windows',return_value=[window()]):
                self.assertFalse(runtime.native_launcher_ui(42,self.identity))
        with patch.object(runtime,'identity',return_value=self.identity),patch.object(runtime,'_process_windows',return_value=[window()]):
            self.assertTrue(runtime.native_launcher_ui(42,self.identity))
    def test_window_query_failure_or_absent_class_remains_blocking(self):
        for result in (None,[],[window('UnknownHost')],[window('ProjectMandy')]):
            with self.subTest(result=result),patch.object(runtime,'identity',return_value=self.identity),patch.object(runtime,'_process_windows',return_value=result):
                self.assertEqual(runtime._blocking_title(42,'victory.exe'),{'pid':42,'identity':self.identity})
        with patch.object(runtime,'identity',return_value=self.identity),patch.object(runtime,'_process_windows',side_effect=OSError('Access denied')):
            self.assertIsNotNone(runtime._blocking_title(42,'victory.exe'))
    def test_only_native_victory_launcher_is_excluded_not_other_hosts(self):
        with patch.object(runtime,'identity',return_value=self.identity),patch.object(runtime,'_process_windows',return_value=[window()])as windows:
            self.assertIsNone(runtime._blocking_title(42,'victory.exe'))
            self.assertIsNotNone(runtime._blocking_title(42,'xvboot.exe'))
            self.assertIsNotNone(runtime._blocking_title(42,'xvseries.exe'))
            self.assertEqual(windows.call_count,1)
        with patch.object(runtime,'identity',return_value=dict(self.identity,image='E:/private/another.exe')),patch.object(runtime,'_process_windows')as windows:
            self.assertIsNotNone(runtime._blocking_title(42,'victory.exe'));windows.assert_not_called()
        with patch.object(runtime,'identity',return_value=None):
            self.assertEqual(runtime._blocking_title(42,'victory.exe'),{'pid':42,'identity':None})
    def test_donor_runtime_hosts_block_builds_even_with_a_launcher_like_window(self):
        for executable in ('larp.exe','darner.exe','projectmandy.exe','projectmandy_launcher.exe'):
            found=dict(self.identity,image='E:/private/'+executable)
            with self.subTest(executable=executable),patch.object(runtime,'identity',return_value=found),patch.object(runtime,'_process_windows',return_value=[window()]) as windows:
                self.assertIn(executable,runtime.TITLE_HOST_EXECUTABLES)
                self.assertEqual(runtime._blocking_title(42,executable),{'pid':42,'identity':found})
                windows.assert_not_called()
    def test_verified_portable_frontend_is_excluded_but_a_game_window_is_not(self):
        # ProjectMandy.exe beside Data is the frontend name before the rename.
        for name in ('ProjectMandy_Launcher.exe','ProjectMandy.exe'):
            with self.subTest(name=name),tempfile.TemporaryDirectory() as temp:
                folder=pathlib.Path(temp);image=folder/name;image.write_bytes(b'authored synthetic frontend');(folder/'Data').mkdir()
                manifest=folder/'Data/portable-manifest.json';value={'schema':'ProjectMandy.PrivatePortable','version':2,'frontend':{'path':name,'sha256':runtime.sha256(image)}};manifest.write_text(json.dumps(value))
                found=dict(self.identity,image=str(image))
                self.assertIn(name.lower(),runtime.TITLE_HOST_EXECUTABLES)
                with patch.object(runtime,'identity',return_value=found),patch.object(runtime,'_process_windows',return_value=[window()]):self.assertIsNone(runtime._blocking_title(42,name))
                value['schema']='ProjectMandy.Portable';manifest.write_text(json.dumps(value))
                with patch.object(runtime,'identity',return_value=found),patch.object(runtime,'_process_windows',return_value=[window()]):self.assertIsNone(runtime._blocking_title(42,name))
                with patch.object(runtime,'identity',return_value=found),patch.object(runtime,'_process_windows',return_value=[window('ProjectMandy')]):self.assertIsNotNone(runtime._blocking_title(42,name))
                other=next(n for n in runtime.PORTABLE_FRONTENDS if n!=name)
                value['frontend']['path']=other;manifest.write_text(json.dumps(value))
                with patch.object(runtime,'identity',return_value=found),patch.object(runtime,'_process_windows')as windows:
                    self.assertIsNotNone(runtime._blocking_title(42,name));windows.assert_not_called()
                value['frontend'].update(path=name,sha256='0'*64);manifest.write_text(json.dumps(value))
                with patch.object(runtime,'identity',return_value=found),patch.object(runtime,'_process_windows')as windows:
                    self.assertIsNotNone(runtime._blocking_title(42,name));windows.assert_not_called()
    def test_renamed_runtime_under_data_is_never_a_frontend(self):
        with tempfile.TemporaryDirectory() as temp:
            package=pathlib.Path(temp);front=package/'ProjectMandy_Launcher.exe';front.write_bytes(b'authored synthetic frontend')
            game=package/'Data/app/bin/ProjectMandy.exe';game.parent.mkdir(parents=True);game.write_bytes(b'authored synthetic frontend')
            (package/'Data/portable-manifest.json').write_text(json.dumps({'schema':'ProjectMandy.PrivatePortable','version':2,
                'frontend':{'path':'ProjectMandy_Launcher.exe','sha256':runtime.sha256(front)}}))
            found=dict(self.identity,image=str(game))
            with patch.object(runtime,'identity',return_value=found),patch.object(runtime,'_process_windows',return_value=[window()])as windows:
                self.assertEqual(runtime._blocking_title(42,'ProjectMandy.exe'),{'pid':42,'identity':found});windows.assert_not_called()
    def test_role_constants_match_frozen_native_sources(self):
        repo=pathlib.Path(__file__).resolve().parents[1]
        self.assertIn('wide("'+runtime.LAUNCHER_WINDOW_CLASS+'")',(repo/'runtime/apps/victory/src/launcher.rs').read_text(encoding='utf-8'))
        self.assertIn('w!("'+runtime.GAME_WINDOW_CLASS+'")',(repo/'runtime/crates/victory-gpu/src/host.rs').read_text(encoding='utf-8'))
        self.assertIn('w!("'+runtime.GAME_WINDOW_CLASS+'")',(repo/'runtime/engines/larp/crates/larp-gpu/src/host.rs').read_text(encoding='utf-8'))

@unittest.skipUnless(os.name=='nt','Win32 hidden own-process fixture')
class NativeRoleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from ctypes import wintypes as w
        cls.user=ctypes.WinDLL('user32',use_last_error=True);kernel=ctypes.WinDLL('kernel32',use_last_error=True)
        proc=ctypes.WINFUNCTYPE(ctypes.c_ssize_t,w.HWND,w.UINT,ctypes.c_size_t,ctypes.c_ssize_t)
        cls.user.DefWindowProcW.argtypes=(w.HWND,w.UINT,ctypes.c_size_t,ctypes.c_ssize_t);cls.user.DefWindowProcW.restype=ctypes.c_ssize_t
        cls.proc=proc(lambda hwnd,msg,wp,lp:cls.user.DefWindowProcW(hwnd,msg,wp,lp))
        class Class(ctypes.Structure):
            _fields_=[('style',w.UINT),('proc',proc),('class_extra',ctypes.c_int),('window_extra',ctypes.c_int),('instance',w.HANDLE),('icon',w.HANDLE),('cursor',w.HANDLE),('brush',w.HANDLE),('menu',w.LPCWSTR),('name',w.LPCWSTR)]
        kernel.GetModuleHandleW.argtypes=(w.LPCWSTR,);kernel.GetModuleHandleW.restype=w.HANDLE;cls.instance=kernel.GetModuleHandleW(None)
        cls.user.RegisterClassW.argtypes=(ctypes.POINTER(Class),);cls.user.RegisterClassW.restype=w.WORD
        cls.user.UnregisterClassW.argtypes=(w.LPCWSTR,w.HANDLE);cls.user.UnregisterClassW.restype=w.BOOL
        cls.user.CreateWindowExW.argtypes=(w.DWORD,w.LPCWSTR,w.LPCWSTR,w.DWORD,ctypes.c_int,ctypes.c_int,ctypes.c_int,ctypes.c_int,w.HWND,w.HANDLE,w.HANDLE,ctypes.c_void_p);cls.user.CreateWindowExW.restype=w.HWND
        cls.user.DestroyWindow.argtypes=(w.HWND,);cls.user.DestroyWindow.restype=w.BOOL
        cls.names=[runtime.LAUNCHER_WINDOW_CLASS,runtime.GAME_WINDOW_CLASS,'ProjectMandyTestUnknownRole']
        for name in cls.names:
            value=Class();value.proc=cls.proc;value.instance=cls.instance;value.name=name
            if not cls.user.RegisterClassW(ctypes.byref(value)):raise ctypes.WinError(ctypes.get_last_error())
    @classmethod
    def tearDownClass(cls):
        for name in reversed(cls.names):cls.user.UnregisterClassW(name,cls.instance)
    def make(self,name,parent=None,style=0):
        handle=self.user.CreateWindowExW(0,name,'Authored hidden fixture',style,0,0,1,1,parent,None,self.instance,None)
        if not handle:raise ctypes.WinError(ctypes.get_last_error())
        self.addCleanup(self.user.DestroyWindow,handle);return handle
    def test_hidden_launcher_window_proves_own_process_role(self):
        self.make(runtime.LAUNCHER_WINDOW_CLASS)
        self.assertTrue(runtime.native_launcher_ui(os.getpid(),runtime.identity(os.getpid())))
    def test_launcher_standard_child_controls_do_not_become_title_windows(self):
        parent=self.make(runtime.LAUNCHER_WINDOW_CLASS)
        for name in ('EDIT','COMBOBOX','BUTTON'):self.make(name,parent=parent,style=0x40000000)
        self.assertTrue(runtime.native_launcher_ui(os.getpid(),runtime.identity(os.getpid())))
    def test_hidden_game_window_prevents_launcher_exemption(self):
        self.make(runtime.LAUNCHER_WINDOW_CLASS);self.make(runtime.GAME_WINDOW_CLASS)
        self.assertFalse(runtime.native_launcher_ui(os.getpid(),runtime.identity(os.getpid())))
    def test_unknown_independent_window_prevents_launcher_exemption(self):
        self.make(runtime.LAUNCHER_WINDOW_CLASS);self.make('ProjectMandyTestUnknownRole')
        self.assertFalse(runtime.native_launcher_ui(os.getpid(),runtime.identity(os.getpid())))

if __name__=='__main__':unittest.main()
