"""Select the host's existing keyboard prompt path from local input devices."""
from __future__ import annotations
import ctypes
import os


def controller_present():
    """Return a measured Windows gamepad presence, or None when unavailable."""
    if os.name != 'nt':
        return None
    from ctypes import wintypes as w
    checked = False
    try:
        library = ctypes.WinDLL('xinput1_4.dll', winmode=0x800)
        get_state = library.XInputGetState
        get_state.argtypes = (w.DWORD, ctypes.c_void_p)
        get_state.restype = w.DWORD
        for index in range(4):
            state = ctypes.create_string_buffer(16)
            result = get_state(index, state)
            if result == 0:
                return True
            checked |= result == 1167  # ERROR_DEVICE_NOT_CONNECTED
    except (OSError, AttributeError):
        pass
    # HID gamepads include controllers not exposed through XInput.
    try:
        class Device(ctypes.Structure):
            _fields_ = [('handle', w.HANDLE), ('kind', w.DWORD)]
        user = ctypes.WinDLL('user32', use_last_error=True)
        enumerate_devices = user.GetRawInputDeviceList
        enumerate_devices.argtypes = (ctypes.c_void_p, ctypes.POINTER(w.UINT), w.UINT)
        enumerate_devices.restype = w.UINT
        get_info = user.GetRawInputDeviceInfoW
        get_info.argtypes = (w.HANDLE, w.UINT, ctypes.c_void_p, ctypes.POINTER(w.UINT))
        get_info.restype = w.UINT
        count = w.UINT()
        if enumerate_devices(None, ctypes.byref(count), ctypes.sizeof(Device)) == 0 and count.value <= 4096:
            devices = (Device * count.value)()
            actual = enumerate_devices(devices, ctypes.byref(count), ctypes.sizeof(Device))
            if actual != 0xffffffff and actual <= len(devices):
                checked = True
                for device in devices[:actual]:
                    if device.kind != 2:
                        continue
                    info = (ctypes.c_ubyte * 32)()
                    ctypes.c_uint32.from_buffer(info).value = 32
                    size = w.UINT(32)
                    if get_info(device.handle, 0x2000000b, info, ctypes.byref(size)) == 0xffffffff:
                        continue
                    page = ctypes.c_uint16.from_buffer(info, 20).value
                    usage = ctypes.c_uint16.from_buffer(info, 22).value
                    if page == 1 and usage in (4, 5):
                        return True
    except (OSError, AttributeError, ValueError):
        pass
    return False if checked else None


def select_input_environment(native, policy='auto', present=None, independent_prompts=False):
    """Select icons without changing the title's input devices or bindings."""
    result = dict(native)
    if policy not in ('auto', 'preserve', 'keyboard', 'controller'):
        raise ValueError('input_policy must be auto, preserve, keyboard or controller')
    receipt = {'policy': policy, 'controller_present': present, 'changed': False,
               'independent_prompt_selection': independent_prompts}
    if policy == 'preserve' or (policy == 'auto' and (native.get('VICTORY_PROMPTS') in ('keyboard','gamepad','controller') or native.get('VICTORY_CONTROLS') in ('keyboard', 'gamepad', 'dualsense') or native.get('VICTORY_MNK') == '1')):
        receipt['reason'] = 'Existing explicit control mode retained'
        return result, receipt
    if not independent_prompts:
        receipt['reason'] = 'This host has no qualified independent prompt option; input routing retained'
        return result, receipt
    if policy == 'auto' and present is None:
        receipt['reason'] = 'Device presence unavailable; host input configuration retained'
        return result, receipt
    keyboard = policy == 'keyboard' or (policy == 'auto' and not present)
    result['VICTORY_PROMPTS'] = 'keyboard' if keyboard else 'gamepad'
    receipt.update(changed=result != native, keyboard_requested=keyboard,
                   keyboard_prompt_hook_expected=keyboard and not bool(result.get('VICTORY_MNK_BINDINGS')),
                   reason='Keyboard prompts selected at launch' if keyboard else 'Controller input retained')
    if keyboard and result.get('VICTORY_MNK_BINDINGS'):
        receipt['reason'] = 'Custom mouse/keyboard bindings retained; this host disables its stock icon replacement for custom bindings'
    return result, receipt
