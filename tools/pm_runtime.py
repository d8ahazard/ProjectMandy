"""Project Mandy private-session utilities. No game or host dependencies."""
from __future__ import annotations
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import time
import uuid

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(REPO/'python'))
from projectmandy_paths import private_root, save_engine, inside_game_installation
PRIVATE = private_root()

def read_json(path):
    # Close the transport file before parsing so writers can replace it promptly.
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))

def sha256(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()

def portable_package_root():
    """Recognize the whole immutable app layout, never a writable exception.

    Derive from this module's own payload location. An environment variable
    cannot exempt the real source checkout. Malformed/missing manifests do not
    make a recognizable package's sibling paths safe for generated data.
    """
    data=REPO.resolve()
    if data.name.lower()!='data':return None
    return data.parent


def plain_path(path):
    """Drop the Win32 verbatim prefix the launcher's canonical paths carry, so
    containment compares like with like."""
    text = str(path)
    if text.startswith('\\\\?\\UNC\\'):
        return Path('\\\\' + text[8:])
    return Path(text[4:] if text.startswith('\\\\?\\') else text)


def private_path(path):
    result = plain_path(path).resolve()
    # Never place runtime data in either source checkout or the game directory.
    canonical = REPO.parent.parent if REPO.parent.name == '.worktrees' else REPO
    portable=portable_package_root()
    if inside_game_installation(result):
        raise ValueError('Private output must be outside the installed game directory: '+str(result))
    for forbidden in (REPO, canonical, portable):
        if forbidden is None:continue
        if result == forbidden or forbidden in result.parents:
            raise ValueError(f'Private output must be outside source/game/application package directories: {result}')
    return result


def private_output(path, *, root=None, must_be_new=False):
    """Strict output containment shared by configured-root qualification tools."""
    base=private_path(PRIVATE if root is None else root)
    result=private_path(path)
    if base not in result.parents:
        raise ValueError('Private output must be inside configured PROJECTMANDY_PRIVATE_DIR: '+str(base))
    if must_be_new and result.exists():
        raise ValueError('A new private output directory is required')
    return result

def write_json(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    pending = path.with_name(path.name + '.' + uuid.uuid4().hex + '.tmp')
    pending.write_text(json.dumps(value, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    try:
        # Windows readers without FILE_SHARE_DELETE can briefly prevent a
        # rename. Retry the same completed snapshot, never a gameplay request.
        for attempt in range(21):
            try:
                os.replace(pending, path)
                break
            except PermissionError:
                if attempt == 20:
                    raise
                time.sleep(.025)
    finally:
        pending.unlink(missing_ok=True)

def identity(pid):
    if os.name != 'nt':
        raise OSError('Project Mandy live host support requires Windows')
    from ctypes import wintypes as w
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.OpenProcess.argtypes = (w.DWORD, w.BOOL, w.DWORD)
    k.OpenProcess.restype = w.HANDLE
    k.CloseHandle.argtypes = (w.HANDLE,)
    k.GetExitCodeProcess.argtypes = (w.HANDLE, ctypes.POINTER(w.DWORD))
    k.GetProcessTimes.argtypes = (w.HANDLE, ctypes.POINTER(w.FILETIME), ctypes.POINTER(w.FILETIME), ctypes.POINTER(w.FILETIME), ctypes.POINTER(w.FILETIME))
    k.QueryFullProcessImageNameW.argtypes = (w.HANDLE, w.DWORD, w.LPWSTR, ctypes.POINTER(w.DWORD))
    handle = k.OpenProcess(0x1000, False, int(pid))
    if not handle:
        return None
    try:
        exit_code = w.DWORD()
        if not k.GetExitCodeProcess(handle, ctypes.byref(exit_code)) or exit_code.value != 259:
            return None
        created, ended, kernel, user = (w.FILETIME() for _ in range(4))
        if not k.GetProcessTimes(handle, ctypes.byref(created), ctypes.byref(ended), ctypes.byref(kernel), ctypes.byref(user)):
            return None
        text = ctypes.create_unicode_buffer(32768)
        length = w.DWORD(len(text))
        if not k.QueryFullProcessImageNameW(handle, 0, text, ctypes.byref(length)):
            return None
        return {'image': text.value, 'created': (created.dwHighDateTime << 32) | created.dwLowDateTime}
    finally:
        k.CloseHandle(handle)

LAUNCHER_WINDOW_CLASS = 'ProjectMandyLauncher'
GAME_WINDOW_CLASS = 'ProjectMandy'


def _process_windows(pid):
    """Read only top-level classes and their root owners through official Win32."""
    from ctypes import wintypes as w
    user=ctypes.WinDLL('user32',use_last_error=True)
    callback_type=ctypes.WINFUNCTYPE(w.BOOL,w.HWND,ctypes.c_ssize_t)
    user.EnumWindows.argtypes=(callback_type,ctypes.c_ssize_t);user.EnumWindows.restype=w.BOOL
    user.GetWindowThreadProcessId.argtypes=(w.HWND,ctypes.POINTER(w.DWORD));user.GetWindowThreadProcessId.restype=w.DWORD
    user.GetClassNameW.argtypes=(w.HWND,w.LPWSTR,ctypes.c_int);user.GetClassNameW.restype=ctypes.c_int
    user.GetAncestor.argtypes=(w.HWND,w.UINT);user.GetAncestor.restype=w.HWND
    user.IsWindowVisible.argtypes=(w.HWND,);user.IsWindowVisible.restype=w.BOOL
    rows=[];failed=False
    def window_owner(hwnd):
        owner=w.DWORD()
        if not user.GetWindowThreadProcessId(hwnd,ctypes.byref(owner)):raise OSError('Window identity unavailable')
        name=ctypes.create_unicode_buffer(256)
        count=user.GetClassNameW(hwnd,name,len(name))
        if not 0<count<len(name)-1:raise OSError('Window class unavailable')
        # HWND reuse during a class query must not qualify another process.
        after=w.DWORD()
        if not user.GetWindowThreadProcessId(hwnd,ctypes.byref(after)) or after.value!=owner.value:
            raise OSError('Window identity changed')
        return owner.value,name.value
    @callback_type
    def visit(hwnd,_):
        nonlocal failed
        try:
            owner=w.DWORD()
            if not user.GetWindowThreadProcessId(hwnd,ctypes.byref(owner)):return True
            if owner.value!=pid:return True
            actual,name=window_owner(hwnd)
            root=user.GetAncestor(hwnd,3) # GA_ROOTOWNER: owned dialogs retain launcher role.
            if not root:raise OSError('Window root owner unavailable')
            root_pid,root_class=window_owner(root)
            rows.append({'pid':actual,'class':name,'root_pid':root_pid,'root_class':root_class,'visible':bool(user.IsWindowVisible(hwnd))})
        except (OSError,ValueError):failed=True
        return True
    if not user.EnumWindows(visit,0) or failed:return None
    return rows


def _launcher_windows_only(pid,windows):
    """A positive launcher role, never inference from missing gameplay windows."""
    if not windows or not any(row.get('pid')==pid and row.get('class')==LAUNCHER_WINDOW_CLASS for row in windows):return False
    for row in windows:
        # Native list/tab controls own a separate tooltip window; hovering its
        # help must not turn the verified frontend into a running game.
        if (row.get('pid')==pid and row.get('class')=='tooltips_class32' and
                row.get('root_pid')==pid and row.get('root_class')=='tooltips_class32'):continue
        # Observed native launcher utilities: exact hidden classes only. The
        # combo popup's root can be the desktop, not its owning launcher.
        if row.get('pid')==pid and row.get('visible') is False and row.get('class') in {'GDI+ Hook Window Class','ComboLBox','MSCTFIME UI','IME'}:continue
        if (row.get('pid')!=pid or row.get('class')==GAME_WINDOW_CLASS or
                row.get('root_pid')!=pid or row.get('root_class')!=LAUNCHER_WINDOW_CLASS):return False
    return True


def native_launcher_ui(pid,expected):
    """Exclude only an identified native GUI, bound to one process generation."""
    if not expected or identity(pid)!=expected:return False
    try:windows=_process_windows(pid)
    except (OSError,ValueError,AttributeError):return False
    return _launcher_windows_only(pid,windows) and identity(pid)==expected


# Top-level portable frontends; ProjectMandy.exe beside Data is the pre-rename
# name. The runtime now also uses that name under Data/app/bin, which never
# has a manifest beside it.
PORTABLE_FRONTENDS = ('ProjectMandy_Launcher.exe', 'ProjectMandy.exe')


def _blocking_title(pid,executable):
    found=identity(pid)
    matched=bool(found) and Path(found['image']).name.lower()==executable.lower()
    portable=False
    frontend=next((name for name in PORTABLE_FRONTENDS if name.lower()==executable.lower()),None)
    if matched and frontend:
        try:
            image=Path(found['image']);manifest=image.parent/'Data/portable-manifest.json'
            if manifest.is_file() and 0<manifest.stat().st_size<=4*1024*1024:
                value=read_json(manifest);row=value.get('frontend',{})
                portable=(value.get('schema') in ('ProjectMandy.PrivatePortable','ProjectMandy.Portable') and value.get('version')==2
                    and row.get('path')==frontend and row.get('sha256')==sha256(image))
        except (OSError,ValueError,TypeError):pass
    if (matched and (executable.lower()=='victory.exe' or portable) and native_launcher_ui(pid,found)):
        return None
    # An inaccessible or disappearing candidate is not proof of a launcher.
    # Keep it blocking rather than silently bypassing an unknown host.
    return {'pid':pid,'identity':found}


TITLE_HOST_EXECUTABLES = frozenset((
    'victory.exe', 'projectmandy.exe', 'projectmandy_launcher.exe', 'larp.exe', 'darner.exe',
    'xvboot.exe', 'xvseries.exe',
))


def active_titles():
    """Enumerate blocking hosts; an identified GUI parent is not a running title."""
    from ctypes import wintypes as w
    class Entry(ctypes.Structure):
        _fields_ = [('dwSize', w.DWORD), ('cntUsage', w.DWORD), ('th32ProcessID', w.DWORD),
                    ('th32DefaultHeapID', ctypes.c_size_t), ('th32ModuleID', w.DWORD),
                    ('cntThreads', w.DWORD), ('th32ParentProcessID', w.DWORD),
                    ('pcPriClassBase', w.LONG), ('dwFlags', w.DWORD), ('szExeFile', w.WCHAR * 260)]
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreateToolhelp32Snapshot.argtypes = (w.DWORD, w.DWORD)
    k.CreateToolhelp32Snapshot.restype = w.HANDLE
    k.Process32FirstW.argtypes = (w.HANDLE, ctypes.POINTER(Entry))
    k.Process32NextW.argtypes = (w.HANDLE, ctypes.POINTER(Entry))
    k.CloseHandle.argtypes = (w.HANDLE,)
    handle = k.CreateToolhelp32Snapshot(2, 0)
    if handle == ctypes.c_void_p(-1).value:
        raise ctypes.WinError(ctypes.get_last_error())
    rows = []
    try:
        entry = Entry()
        entry.dwSize = ctypes.sizeof(entry)
        more = k.Process32FirstW(handle, ctypes.byref(entry))
        while more:
            if entry.szExeFile.lower() in TITLE_HOST_EXECUTABLES:
                found = _blocking_title(entry.th32ProcessID,entry.szExeFile)
                if found is not None:rows.append(found)
            more = k.Process32NextW(handle, ctypes.byref(entry))
    finally:
        k.CloseHandle(handle)
    return rows

def stop_owned(state):
    """Stop exactly the process recorded by our launcher, never a process name."""
    from ctypes import wintypes as w
    if identity(state['pid']) != state['identity']:
        raise ValueError('Recorded game identity no longer matches; no process stopped')
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.OpenProcess.argtypes = (w.DWORD, w.BOOL, w.DWORD)
    k.OpenProcess.restype = w.HANDLE
    k.TerminateProcess.argtypes = (w.HANDLE, w.UINT)
    k.WaitForSingleObject.argtypes = (w.HANDLE, w.DWORD)
    k.CloseHandle.argtypes = (w.HANDLE,)
    handle = k.OpenProcess(0x100001,False,state['pid'])
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        if identity(state['pid']) != state['identity']:
            raise ValueError('Process identity changed before stop')
        if not k.TerminateProcess(handle,0):
            raise ctypes.WinError(ctypes.get_last_error())
        k.WaitForSingleObject(handle,10000)
    finally:
        k.CloseHandle(handle)

def inventory(folder):
    root = Path(folder).resolve()
    rows = {}
    for path in sorted(root.rglob('*')):
        if path.is_symlink():
            raise ValueError('Links are not supported in private save snapshots')
        if path.is_file():
            if path.stat().st_size > 128 * 1024 * 1024:
                raise ValueError('Save file exceeds the 128 MiB bound')
            rows[path.relative_to(root).as_posix()] = {'bytes': path.stat().st_size, 'sha256': sha256(path)}
    if not rows:
        raise ValueError('Save directory is empty')
    return rows

def snapshot(source, output):
    """Capture stable on-disk data, not unsaved in-memory progress."""
    source, output = Path(source).resolve(), private_path(output)
    if source == output or source in output.parents:
        raise ValueError('Snapshot destination must not be inside its source')
    output.mkdir(parents=True, exist_ok=False)
    before = inventory(source)
    shutil.copytree(source, output / 'data')
    copied, after = inventory(output / 'data'), inventory(source)
    if before != copied or before != after:
        write_json(output / 'snapshot-failed.json', {'reason': 'Source changed during snapshot; retained for diagnosis, not accepted'})
        raise ValueError('Save changed during snapshot; retry after the game finishes saving')
    receipt = {'scope': 'Stable on-disk snapshot; not proof of an in-game save or reload',
               'source': str(source), 'data': str(output / 'data'), 'files': before,
               'created_unix': time.time(), 'runtime_qualified': False}
    write_json(output / 'snapshot.json', receipt)
    return receipt
