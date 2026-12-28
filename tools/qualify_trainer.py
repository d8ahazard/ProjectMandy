"""Automatically qualify the fixed Project Mandy outfit wrapper using read-only process access.

No external SDK, script decoder, target execution or memory write is required.
The only output is an identity-bound receipt in this run's private SHVI_HOME.
"""
from __future__ import annotations

import argparse
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import sys
import time

sys.dont_write_bytecode = True
import appearance_live_probe as live

PROGRAM = 0x48391B87
ENTRY = 0x1395C
WRAPPER_SHA = '150164cad237c27723b14bcf272282d3985589c14b086a593386ab676783b6b0'
KIT_ENTRY = 0x13AC0
KIT_WRAPPER_SHA = 'a4d4b8a9745401f1569ae5b89f6990e6719c8c2d1092dda6ae93f7ce9fc0186c'
ROOT = Path(__file__).resolve().parents[1]


def verify_owned_identity(state):
    """Startup-safe query: limited identity access only, never VM_READ or a module walk."""
    if os.name != 'nt':
        raise live.Refusal('Owned process identity requires Windows')
    kernel = C.WinDLL('kernel32', use_last_error=True)
    definitions = {
        'OpenProcess': ([W.DWORD, W.BOOL, W.DWORD], W.HANDLE),
        'CloseHandle': ([W.HANDLE], W.BOOL),
        'QueryFullProcessImageNameW': ([W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)], W.BOOL),
        'GetProcessTimes': ([W.HANDLE] + [C.POINTER(W.FILETIME)] * 4, W.BOOL),
        'GetExitCodeProcess': ([W.HANDLE, C.POINTER(W.DWORD)], W.BOOL),
    }
    for name, (arguments, result) in definitions.items():
        getattr(kernel, name).argtypes, getattr(kernel, name).restype = arguments, result
    handle = kernel.OpenProcess(0x1000, False, int(state['pid']))  # QUERY_LIMITED_INFORMATION
    if not handle:
        raise live.Refusal('Owned process no longer available for limited identity query')
    try:
        status = W.DWORD()
        name, length = C.create_unicode_buffer(32768), W.DWORD(32768)
        times = [W.FILETIME() for _ in range(4)]
        if (not kernel.GetExitCodeProcess(handle, C.byref(status)) or status.value != 259
                or not kernel.QueryFullProcessImageNameW(handle, 0, name, C.byref(length))
                or not kernel.GetProcessTimes(handle, *[C.byref(value) for value in times])):
            raise live.Refusal('Owned process exited or limited identity query failed')
        created = (times[0].dwHighDateTime << 32) | times[0].dwLowDateTime
        if (os.path.normcase(name.value) != os.path.normcase(state['identity']['image'])
                or created != int(state['identity']['created'])):
            raise live.Refusal('Owned process identity mismatch before qualification')
    finally:
        kernel.CloseHandle(handle)


class LinkProvenance:
    """Incremental startup log reader: at most 256 KiB per poll, 8 MiB total."""
    def __init__(self):
        self.offset = 0
        self.carry = b''
        self.programs, self.globals = set(), set()
        self.offline = False

    def poll(self, path):
        try:
            size = path.stat().st_size
        except FileNotFoundError:
            return False
        if size > 8 << 20 or size < self.offset:
            raise live.Refusal('Startup log exceeded bound or was truncated')
        with path.open('rb') as file:
            file.seek(self.offset)
            block = file.read(256 << 10)
        self.offset += len(block)
        text = self.carry + block
        lines = text.splitlines(keepends=True)
        self.carry = lines.pop() if lines and not lines[-1].endswith((b'\n', b'\r')) else b''
        if len(self.carry) > 4096:
            raise live.Refusal('Startup log line exceeded bound')
        for line in lines:
            # The first offline tick can follow linking by many minutes during
            # world pipeline discovery. This only schedules the real checks.
            mode = re.fullmatch(rb'(?:\[\d\d:\d\d:\d\d\.\d+\] )?online guard: mode \w+ -> (\w+)', line.rstrip(b'\r\n'))
            if mode:
                self.offline = mode[1] == b'offline'
            self.programs.update(int(value, 16) for value in re.findall(rb'script linked ([0-9A-Fa-f]+) name 0x48391B87\b', line))
            self.globals.update(int(value, 16) for value in re.findall(rb'native base global ([0-9A-Fa-f]+)', line))
        if len(self.programs) > 1 or len(self.globals) > 1:
            raise live.Refusal('Startup linked-program provenance is ambiguous')
        return self.offset >= size and not self.carry and len(self.programs) == len(self.globals) == 1


def wait_for_link(state, home, deadline, poll_seconds):
    provenance = LinkProvenance()
    while True:
        verify_owned_identity(state)
        if provenance.poll(home / 'shvi.log') and (
                not state.get('qualification_wait_for_offline') or provenance.offline):
            return
        if time.monotonic() >= deadline:
            raise live.Refusal('Timed out waiting for linked native program'
                               + (' and offline tick' if state.get('qualification_wait_for_offline') else '')
                               + '; no VM handle, module walk or title hashing performed')
        time.sleep(min(poll_seconds, max(0, deadline - time.monotonic())))


def wait_for_normal_receipt(state, home, deadline, poll_seconds=.5, *, identity_check=None):
    """Join one identity-bound normal checker; never start another validator.

    Version2 distinguishes its initial non-authoritative pending receipt from a
    terminal failure. Historical success receipts remain accepted only for the
    exact owned PID/creation; all actual feature guards still run afterwards.
    """
    check_identity = identity_check or verify_owned_identity
    while True:
        check_identity(state)
        try:
            path = Path(home) / 'appearance_qualification.json'
            if path.stat().st_size > 65536:
                raise live.Refusal('Qualification receipt exceeds bound')
            receipt = json.loads(path.read_text(encoding='utf-8-sig'))
            if not isinstance(receipt, dict):
                raise live.Refusal('Normal qualification receipt is not an object')
            matches = receipt.get('pid') == state['pid'] and str(receipt.get('creation_filetime', '')) == str(state['identity']['created'])
            if matches:
                if receipt.get('qualified') is True:
                    if receipt.get('lifecycle_version') == 2 and (receipt.get('state') != 'qualified' or receipt.get('terminal') is not True):
                        raise live.Refusal('Normal qualification lifecycle is inconsistent')
                    return receipt
                if receipt.get('lifecycle_version') == 2 and receipt.get('terminal') is True:
                    raise live.Refusal('Normal process qualification failed: ' + str(receipt.get('reason', 'terminal failure'))[:2048])
        except (FileNotFoundError, PermissionError, json.JSONDecodeError):
            pass
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise live.Refusal('Normal process qualification did not become ready; features remain disabled')
        time.sleep(min(poll_seconds, remaining))


def lifecycle_receipt(state, phase, reason):
    return {'qualified': False, 'pid': int(state['pid']),
            'creation_filetime': str(state['identity']['created']),
            'lifecycle_version': 2, 'state': phase, 'terminal': phase == 'failed',
            'reason': reason}


def validate_snapshot(header, wrapper, record, parent):
    """Validate only this measured profile, with no inferred Task allocation size."""
    if (len(header) != 0x150 or live.u32(header, 0x10) != PROGRAM
            or struct.unpack_from('<H', header, 0x18)[0] != 111
            or live.u32(header, 0xF8) != 0x30528 or live.u32(header, 0x2C) != 0xFBC
            or not header[0x111] & 1):
        raise live.Refusal('Unsupported linked native-program header')
    if len(wrapper) != 32 or hashlib.sha256(wrapper).hexdigest() != WRAPPER_SHA:
        raise live.Refusal('Outfit wrapper fingerprint mismatch')
    if (len(record) != 136 or len(parent) != 136
            or live.u32(record, 0x18) != 0x2E391C0B or live.u32(record, 0x1C) != 0xF80
            or live.u32(record, 0x34) != 0x8000002F or live.u32(record, 0x70) != 0x04030020
            or live.u32(parent, 0x18) != 0x478E07D0 or live.u32(parent, 0x1C) != 0x8000002E):
        raise live.Refusal('Closed outfit Task metadata mismatch')


def inspect(reader, process, state_path, size, tails):
    log_path = state_path.parent / 'shvi/shvi.log'
    with log_path.open('rb') as file:
        raw = file.read((8 << 20) + 1)
    if len(raw) > 8 << 20:
        raise live.Refusal('ScriptHook log exceeds qualification bound')
    log = raw.decode('utf-8', errors='replace')
    programs = set(int(x, 16) for x in re.findall(r'script linked ([0-9A-Fa-f]+) name 0x48391B87\b', log))
    globals_found = set(int(x, 16) for x in re.findall(r'native base global ([0-9A-Fa-f]+)', log))
    if len(programs) != 1 or len(globals_found) != 1:
        raise live.Refusal('Waiting for unique linked native program and native-base provenance')
    title = live.find_title(reader, process, state_path, size, tails)
    global_address = globals_found.pop()
    if not title <= global_address < title + size - 8:
        raise live.Refusal('Native-base global is outside the verified title')
    if live.u64(reader.read(global_address, 8)) != title:
        raise live.Refusal('Fixed wrapper profile requires native base equal to verified title base')
    program = programs.pop()
    header = reader.read(program, 0x150)
    # Bounds are checked before using header-controlled code/type pointers.
    if live.u32(header, 0xF8) != 0x30528 or live.u32(header, 0x2C) != 0xFBC:
        raise live.Refusal('Native program is not yet linked to the supported profile')
    code = live.u64(header, 0xE8)
    wrapper = reader.read(code + ENTRY, 32)
    kit_wrapper = reader.read(code + KIT_ENTRY, 133)
    type_address = live.u64(header, 0x30) + 0xF80 * 136
    record = reader.read(type_address, 136)
    parent_address = live.u64(record, 0x20)
    parent = reader.read(parent_address, 136)
    validate_snapshot(header, wrapper, record, parent)
    for address, data in [(program, header), (code + ENTRY, wrapper), (code + KIT_ENTRY, kit_wrapper), (type_address, record), (parent_address, parent)]:
        if reader.read(address, len(data)) != data:
            raise live.Refusal('Linked program or Task metadata changed during qualification')
    process.verify()
    return type_address, hashlib.sha256(kit_wrapper).hexdigest() == KIT_WRAPPER_SHA


def write_receipt(path, body):
    temporary = path.with_name(path.name + '.qualifying')
    temporary.write_text(json.dumps(body, indent=2) + '\n', encoding='utf-8')
    for attempt in range(10):
        try:
            os.replace(temporary, path)
            return
        except PermissionError:
            if attempt == 9:
                raise
            time.sleep(0.025)


def qualification_receipt(pid, created, task_type, kit_prepare_qualified, merge_candidate=False, wardrobe_candidate=False):
    # Preparing a leaf does not prove that an apply adapter merges selections.
    # The old mode2 adapter replaced the whole selection. Mode1's separately
    # gated candidate must pass final coexistence and visual clothing checks.
    return {'qualified': True, 'pid': pid, 'creation_filetime': str(created),
            'lifecycle_version': 2, 'state': 'qualified', 'terminal': True,
            'game_build': live.TIMESTAMP, 'wrapper_sha256': WRAPPER_SHA,
            'task_type_hash': '2E391C0B', 'task_type_address': str(task_type),
            'program': '48391B87', 'entry': '1395C',
            'kit_prepare_qualified': kit_prepare_qualified,
            'kit_merge_candidate': False,
            'wardrobe_candidate': bool(wardrobe_candidate and kit_prepare_qualified),
            'kit_apply_qualified': False, 'kit_qualified': False,
            'kit_wrapper_sha256': KIT_WRAPPER_SHA if kit_prepare_qualified else None,
            'kit_reason': 'Separate identity requests exceed the measured 24-owner budget; use full Mandy followed by bounded clothing changes',
            'read_only': True, 'title_sha256': live.TITLE_SHA256,
            'visual_replacement_verified': False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--wait-seconds', type=float, default=600)
    parser.add_argument('--poll-seconds', type=float, default=2)
    parser.add_argument('--startup-wait-seconds', type=float, default=None,
                        help='Separate cheap link wait (1..14400s); qualification wait begins after link readiness')
    parser.add_argument('--wardrobe-candidate', action='store_true',
                        help='Enable bounded clothing operations after full Mandy; separate identity requests remain disabled')
    args = parser.parse_args()
    if not 0 <= args.wait_seconds <= 3600 or not 0.5 <= args.poll_seconds <= 10:
        parser.error('Wait must be 0..3600 seconds; poll must be 0.5..10 seconds')
    if args.startup_wait_seconds is not None and not 1 <= args.startup_wait_seconds <= 14400:
        parser.error('Separate startup wait must be 1..14400 seconds')
    state_path = args.state.resolve()
    state = json.loads(state_path.read_text(encoding='utf-8-sig'))
    home = Path(state.get('native_environment', {}).get('SHVI_HOME', state_path.parent / 'shvi')).resolve()
    if ROOT == home or ROOT in home.parents or state_path.parent not in home.parents or not home.is_dir():
        parser.error('SHVI_HOME must be an existing private directory inside this run and outside source')
    receipt = home / 'appearance_qualification.json'
    process = None
    reason = 'No qualification attempt completed'
    try:
        deadline = time.monotonic() + args.wait_seconds
        verify_owned_identity(state)
        write_receipt(receipt, lifecycle_receipt(state, 'waiting-link', 'Waiting for linked native program and offline tick' if state.get('qualification_wait_for_offline')
                                         else 'Waiting for linked native program; startup identity/log queries only'))
        startup_deadline = deadline if args.startup_wait_seconds is None else time.monotonic() + args.startup_wait_seconds
        wait_for_link(state, home, startup_deadline, args.poll_seconds)
        if args.startup_wait_seconds is not None:
            deadline = time.monotonic() + args.wait_seconds
        write_receipt(receipt, lifecycle_receipt(state, 'checking', 'Native program linked; process-bound qualification is running'))
        # Do not acquire a VM_READ handle, enumerate modules, or hash the original
        # title while it is still being loaded. Link evidence is required FIRST.
        size, tails = live.profile(args.exe)
        process = live.Process(state)
        while True:
            process.verify()
            try:
                reader = live.BudgetReader(process.read, budget=1 << 20, calls=512)
                task_type, kit_prepare_qualified = inspect(reader, process, state_path, size, tails)
                body = qualification_receipt(process.pid, state['identity']['created'], task_type, kit_prepare_qualified, False, args.wardrobe_candidate)
                process.verify()
                write_receipt(receipt, body)
                print(json.dumps({'qualified': True, 'receipt': str(receipt), 'pid': process.pid}))
                return 0
            except (live.Refusal, OSError, ValueError, KeyError, struct.error) as error:
                reason = str(error)
            if time.monotonic() >= deadline:
                break
            time.sleep(min(args.poll_seconds, max(0, deadline - time.monotonic())))
        write_receipt(receipt, lifecycle_receipt(state, 'failed', reason))
        print(json.dumps({'qualified': False, 'reason': reason}), file=sys.stderr)
        return 2
    except (live.Refusal, OSError, ValueError, KeyError, struct.error) as error:
        try:
            write_receipt(receipt, lifecycle_receipt(state, 'failed', str(error)))
        except OSError:
            pass
        raise
    finally:
        if process is not None:
            process.close()


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (live.Refusal, OSError, ValueError, KeyError, struct.error) as error:
        print(json.dumps({'qualified': False, 'reason': str(error)}), file=sys.stderr)
        sys.exit(2)
