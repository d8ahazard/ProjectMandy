"""Persist addon/host overlay placement across fresh diagnostic sessions.

Only placement is restored. Saved graphics choices require the renderer's
launcher and are never silently applied by this helper.
"""
import json
import math
from pathlib import Path
import re
import tempfile

from pm_runtime import PRIVATE, private_path

POSITIONS = {'VICTORY_SETTINGS_X', 'VICTORY_SETTINGS_Y',
             'VICTORY_PANEL_X', 'VICTORY_PANEL_Y'}


def positions(text):
    result = {}
    for line in text.splitlines():
        key, equal, value = line.partition('=')
        key, value = key.strip(), value.strip()
        if equal and key in POSITIONS and (not value or
                re.fullmatch(r'[0-9]{1,3}', value) and int(value) <= 100):
            result[key] = value
    return result


def layout(data):
    if not isinstance(data, dict) or data.get('schema') != 1:
        return None
    for key in ('x', 'y'):
        value = data.get(key)
        if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
            return None
    return {'schema': 1, 'x': max(.01, min(.51, data['x'])),
            'y': max(.01, min(.325, data['y']))}


def bounded(path, limit):
    with path.open('rb') as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise ValueError('UI preference file exceeds its bound')
    return data


def publish(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        temporary = Path(stream.name)
        stream.write((json.dumps(data, indent=2) + '\n').encode('utf-8'))
    try:
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def prepare(native, shvi, directory):
    """Return a new environment and an explicit restoration receipt."""
    result = dict(native)
    receipt = {'enabled': False, 'graphics_choices_applied': False}
    if not directory:
        return result, receipt
    folder = private_path(directory)
    runs = (PRIVATE / 'runs').resolve()
    if folder.is_relative_to(runs):
        raise ValueError('Shared UI preferences must be outside per-run folders')
    shvi = Path(shvi).resolve()
    if not shvi.is_relative_to(runs) or shvi.name != 'shvi':
        raise ValueError('UI preferences require an owned per-session addon folder')
    folder.mkdir(parents=True, exist_ok=True)
    settings = folder / 'runtime-settings.txt'
    result['VICTORY_MENU_FILE'] = str(settings)
    receipt.update(enabled=True, folder=str(folder), restored_positions=[],
                   addon_layout_restored=False, warnings=[])
    defaults = folder / 'default-menu-layout.json'
    if defaults.is_file():
        try:
            saved = layout(json.loads(bounded(defaults, 4096)))
            if saved is None:
                raise ValueError('Default addon layout is invalid')
            publish(shvi / 'menu_layout.json', saved)
            receipt['addon_layout_restored'] = True
        except (OSError, UnicodeError, ValueError, TypeError) as error:
            receipt['warnings'].append(str(error))
    if settings.is_file():
        try:
            saved = positions(bounded(settings, 128 << 10).decode('utf-8-sig'))
            result.update(saved)
            receipt['restored_positions'] = sorted(saved)
        except (OSError, UnicodeError, ValueError) as error:
            receipt['warnings'].append(str(error))
    pointer = folder / 'last-overlay-session.json'
    if pointer.is_file():
        try:
            previous = json.loads(bounded(pointer, 4096))
            old = Path(previous['shvi']).resolve()
            if previous.get('schema') != 1 or not old.is_relative_to(runs) or old.name != 'shvi':
                raise ValueError('Previous UI session is not an owned addon folder')
            candidate = old / 'menu_layout.json'
            if candidate.is_file():
                saved = layout(json.loads(bounded(candidate, 4096)))
                if saved is None:
                    raise ValueError('Previous addon layout is invalid')
                publish(shvi / 'menu_layout.json', saved)
                receipt['addon_layout_restored'] = True
        except (OSError, UnicodeError, ValueError, KeyError, TypeError) as error:
            receipt['warnings'].append(str(error))
    publish(pointer, {'schema': 1, 'shvi': str(shvi)})
    return result, receipt
