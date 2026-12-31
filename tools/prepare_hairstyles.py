"""Build a private hair-only display index once, outside game startup."""
import argparse
import json
from pathlib import Path
import sqlite3
import unicodedata
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_catalog import pedtype

HAIR = '0x864b03ae'
BASE = 0x44e21c90


def number(value):
    n = int(value, 16)
    if n <= 0 or f'0x{n:08x}' != value:
        raise ValueError('Invalid identifier')
    return n


def catalog(items, policy):
    if not pedtype.qualified(policy) or policy['mode'] == 2:
        raise ValueError('Missing body policy')
    groups = {}
    for row in items:
        if (row.get('category') != HAIR or row.get('category_kind') != 'identity'
                or row.get('availability') != 'frozen_runtime_catalogue'
                or row.get('ancestry_complete') is not True):
            continue
        body = pedtype.body({number(v) for v in row['pedtype_values']}, policy)
        if body not in ('female', 'male'):
            continue
        key, state = number(row['key']), number(row['state'])
        sex, states = groups.setdefault(key, (body[0], set()))
        if sex != body[0] or state in states:
            raise ValueError('Conflicting hair entry')
        states.add(state)
    lines = ['ProjectMandy.Hair.1']
    for key, (sex, states) in sorted(groups.items()):
        for state in sorted(states, key=lambda n: (n != BASE, n)):
            lines.append(f'{sex} {key:08x} {state:08x}')
    if not 1 < len(lines) <= 16385:
        raise ValueError('Missing or oversized hair index')
    return '\n'.join(lines) + '\n'


# Verified game state IDs for base, tieup and tieuplow. HairHidden is a
# suppression state for other equipment. It is never a selectable cut.
STYLE_STATES = (BASE, 0xc9da2588, 0xafb120bb)


def style_names(definitions, text):
    """Exact item ID -> primary label -> salon text. No parent or sibling guesses."""
    if (definitions.get('schema') != 'ProjectMandy.ItemDefinitions'
            or definitions.get('complete') is not True or definitions.get('version') != 1):
        raise ValueError('Incomplete item definitions')
    result = {}
    for item in definitions['items']:
        keys = item.get('primary_label_keys', [])
        if len(keys) != 1 or item.get('primary_label_key') != keys[0]:
            continue
        node = text.get(hex(number(keys[0])))
        if not node or node[0] != 408:
            continue
        name = node[1].replace('~case_lower~s~case_end~', 's')
        name = unicodedata.normalize('NFKD', name).encode('ascii', 'ignore').decode()
        if not 1 <= len(name) <= 72 or '~' in name or not name.isprintable():
            continue
        key = number(item['item_key'])
        if key in result:
            raise ValueError('Duplicate salon item')
        result[key] = name
    return result


def named_catalog(index, definitions, text):
    names = style_names(definitions, text)
    lines = ['ProjectMandy.Hair.2']
    for line in index.splitlines()[1:]:
        body, key, state = line.split()
        if int(key, 16) in names and int(state, 16) in STYLE_STATES:
            lines.append(f'{body} {key} {state} {names[int(key, 16)]}')
    if len(lines) == 1:
        raise ValueError('No matching salon labels')
    return '\n'.join(lines) + '\n'


def prepare(database, policy, directory, *, definitions=None, labels=None):
    with sqlite3.connect(database.resolve().as_uri() + '?mode=ro', uri=True) as db:
        rows = db.execute("SELECT value FROM item WHERE category=?", (HAIR,))
        text = catalog((json.loads(value) for value, in rows), policy)
    if definitions is not None or labels is not None:
        if not definitions or not labels:
            raise ValueError('Both item definitions and salon labels are required')
        text = named_catalog(text, definitions, labels)
    path = directory / "hairstyles.private.txt"
    directory.mkdir(parents=True, exist_ok=True)
    temp = path.with_suffix('.tmp')
    temp.write_text(text, encoding='ascii', newline='\n')
    temp.replace(path)
    return path


if __name__ == '__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('database', type=Path)
    args.add_argument('policy', type=Path)
    args.add_argument('settings', type=Path)
    args.add_argument('--definitions', type=Path, required=True)
    args.add_argument('--labels', type=Path, required=True)
    opts = args.parse_args()
    print(prepare(opts.database, json.loads(opts.policy.read_bytes()), opts.settings,
                  definitions=json.loads(opts.definitions.read_bytes()),
                  labels=json.loads(opts.labels.read_bytes())))
