"""Project Mandy private-session utilities. No game or host dependencies."""
from __future__ import annotations
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import time
import uuid

REPO = Path(__file__).resolve().parents[1]
PRIVATE = Path('D:/XValkyrie-cache/ProjectMandy')

def read_json(path):
    # Close the transport file before parsing so writers can replace it promptly.
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))

def sha256(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()

def private_path(path):
    result = Path(path).resolve()
    # Never place runtime data in either source checkout or the game directory.
    for forbidden in (REPO, Path('E:/XValkyrie').resolve(), Path('D:/GTA6').resolve()):
        if result == forbidden or forbidden in result.parents:
            raise ValueError(f'Private output must be outside source/game directories: {result}')
    return result

def write_json(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    pending = path.with_name(path.name + '.' + uuid.uuid4().hex + '.tmp')
    pending.write_text(json.dumps(value, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    os.replace(pending, path)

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

def active_titles():
    """Enumerate process identities; this never terminates a process."""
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
            if entry.szExeFile.lower() in ('victory.exe', 'xvboot.exe', 'xvseries.exe'):
                found = identity(entry.th32ProcessID)
                if found:
                    rows.append({'pid': entry.th32ProcessID, 'identity': found})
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
