"""Ready-made saved outfits added to a frozen save copy.

PlayerAppearance (code block 9653b39d) / PlayerSavedOutfits holds one entry
per character (Jason, then Lucia). Each entry's SavedOutfits array has 31 slot
records; 11 of them are the wardrobe's saved-outfit slots and the game lists
10 (never a1205245). A record names its garments (KitName, StateName), a
WardrobeName text label and a small flag. The section layout and the preset
identifiers below come from Save Garage's published research (NotHGM,
https://github.com/NotHGM/save-garage, GPL-3.0); this is an independent
implementation that only rewrites one record's text in place.
"""
from __future__ import annotations

import re
import struct

from . import codec

SECTION = 'code:9653b39d'
PLAYERS = b'"$0x32fe6867":['
ENTRIES = {'jason': 0x072b3ff4, 'lucia': 0xd058819f}
OUTFIT_SLOTS = (0x563e915a, 0x6d89bedc, 0x880274e1, 0x9c0b9d3b, 0x9dc7a0b3, 0xa1205245,
                0xb8a05664, 0xca6379ea, 0xe251a9c6, 0xfd375f91, 0xfefd631d)
HIDDEN = 0xa1205245
PLAYER_SAVED_LABEL = 0xcbe62f7c
LIMIT = 10
SLOT_COUNT = 31
BASE = 0x44e21c90

PRESETS = {
    'costume_party': {
        'who': 'jason', 'name': 'Costume Party', 'label': 0xd8f4b594,
        'kits': ((0x72909e34, BASE), (0xfc317d49, BASE), (0xbdfb6b05, BASE), (0xb01fda7c, BASE),
                 (0xbb95c020, BASE), (0x8175868d, 0x9a169951), (0xe8b80b13, BASE)),
    },
    'colossus': {
        'who': 'lucia', 'name': 'Colossus', 'label': 0x7ef06adb,
        # c620dae0 is the female-cut costume suit; the published record's 8175868d
        # is Jason's male cut, which Lucia's body clips through.
        'kits': ((0xc620dae0, BASE), (0xbdfb6b05, BASE), (0xbb95c020, BASE), (0xb01fda7c, BASE),
                 (0x72909e34, BASE), (0x5fbc5b9f, BASE), (0xe91b96f1, BASE)),
    },
}

_KIT = rb'\{"\$0x65121749":\{"\$data":"0x[0-9a-f]{8}"\},"\$0x3eaddcd7":\{"\$data":"0x[0-9a-f]{8}"\}\}'
_KIT_FIELDS = re.compile(rb'"\$0x65121749":\{"\$data":"0x([0-9a-f]{8})"\},"\$0x3eaddcd7":\{"\$data":"0x([0-9a-f]{8})"\}')
_RECORD = re.compile(rb'\{"\$key":"0x([0-9a-f]{8})","\$0xfb5bb20d":\[((?:' + _KIT + rb'(?:,' + _KIT + rb')*)?)\],'
                     rb'"\$0x890aca98":\[\],"\$0xce95106e":\{"\$data":"0x([0-9a-f]{8})"\},"\$0xd690d968":([0-9]{1,3})\}')
_ACTIVE = re.compile(rb'\],"\$0x6a7e136d":\{"\$data":"0x([0-9a-f]{8})"\}')


def record_text(slot, kits, label, flag=0):
    body = ','.join('{"$0x65121749":{"$data":"0x%08x"},"$0x3eaddcd7":{"$data":"0x%08x"}}' % kit for kit in kits)
    return ('{"$key":"0x%08x","$0xfb5bb20d":[%s],"$0x890aca98":[],"$0xce95106e":{"$data":"0x%08x"},"$0xd690d968":%d}'
            % (slot, body, label, flag)).encode('ascii')


def read_entry(raw, who):
    """-> ({slot: record}, active slot) for one character, or SaveError for any unfamiliar layout."""
    if raw.count(PLAYERS) != 1:
        raise codec.SaveError('Saved-outfit list is missing or duplicated')
    head = b'{"$key":"0x%08x","$0x05d6ce7c":[' % ENTRIES[who]
    start = raw.find(head, raw.index(PLAYERS))
    if start < 0 or raw.count(head) != 1:
        raise codec.SaveError(f'Saved-outfit entry for {who} is missing or duplicated')
    pos, records = start + len(head), {}
    while len(records) < SLOT_COUNT:
        match = _RECORD.match(raw, pos)
        if not match:
            raise codec.SaveError(f'Unfamiliar saved-outfit record for {who}; nothing changed')
        slot = int(match[1], 16)
        if slot in records:
            raise codec.SaveError('Duplicate saved-outfit slot')
        records[slot] = {'slot': slot, 'start': match.start(), 'end': match.end(), 'label': int(match[3], 16),
                         'flag': int(match[4]), 'kits': tuple((int(k, 16), int(s, 16)) for k, s in _KIT_FIELDS.findall(match[2]))}
        pos = match.end() + (raw[match.end():match.end() + 1] == b',')
    active = _ACTIVE.match(raw, pos)
    if not active or not set(OUTFIT_SLOTS) <= records.keys():
        raise codec.SaveError(f'Saved-outfit slots for {who} differ from the known layout; nothing changed')
    return records, int(active[1], 16)


def _vacant(record):
    # A record with no garments and no player-saved name is free; the game leaves such named leftovers itself.
    return not record['kits'] and record['flag'] == 0 and record['label'] != PLAYER_SAVED_LABEL


def plan(raw, preset_id):
    preset = PRESETS.get(preset_id)
    if not preset:
        raise codec.SaveError('Unknown saved-outfit preset')
    records, active = read_entry(raw, preset['who'])
    outfits = [records[slot] for slot in OUTFIT_SLOTS]
    for record in outfits:
        if record['label'] == preset['label'] and record['kits'] == preset['kits']:
            return {'preset': preset_id, 'slot': record['slot'], 'already_present': True}
    if sum(not _vacant(record) for record in outfits) >= LIMIT:
        raise codec.SaveError(f"{preset['who'].title()} already has {LIMIT} saved outfits; delete one in game first")
    for record in outfits:
        if record['slot'] not in (HIDDEN, active) and _vacant(record):
            return {'preset': preset_id, 'slot': record['slot'], 'already_present': False, 'replaces': record}
    raise codec.SaveError('No listed saved-outfit slot is free')


def splice_block(document, key, new_raw):
    """Replace one indexed block's bytes and shift the later index offsets; the rest stays byte for byte."""
    body = document.raw
    index = next((i for i, block in enumerate(document.blocks) if block.key == key), None)
    if index is None:
        raise codec.SaveError('Save block is missing')
    block = document.blocks[index]
    delta = len(new_raw) - block.length
    out = bytearray(body[:block.offset] + new_raw + body[block.offset + block.length:])
    for i, other in enumerate(document.blocks):
        at = 16 + 20 * i
        if i == index:
            struct.pack_into('<I', out, at + 16, len(new_raw))
        elif other.offset > block.offset:
            struct.pack_into('<I', out, at + 12, other.offset + delta)
    out = out.rstrip(b'\0')
    out += b'\0' * ((-len(out)) % 16)
    out += b'\0' * max(0, len(body) - len(out))
    return bytes(out)


def add_preset(document, preset_id):
    """-> (new body, change) or (original body, change) when the outfit is already saved."""
    block = next((b for b in document.blocks if b.key == SECTION), None)
    if block is None:
        raise codec.SaveError('PlayerAppearance section is missing')
    choice = plan(block.raw, preset_id)
    preset = PRESETS[preset_id]
    change = {'what': 'saved_outfit', 'preset': preset_id, 'name': preset['name'], 'character': preset['who'],
              'slot': '%08x' % choice['slot'], 'already_present': choice['already_present']}
    if choice['already_present']:
        return document.raw, change
    old = choice['replaces']
    text = record_text(choice['slot'], preset['kits'], preset['label'])
    new_raw = block.raw[:old['start']] + text + block.raw[old['end']:]
    body = splice_block(document, SECTION, new_raw)
    checked = codec.parse_jsav(body)
    after = next(b for b in checked.blocks if b.key == SECTION).raw
    records, _ = read_entry(after, preset['who'])
    if records[choice['slot']]['kits'] != preset['kits'] or after.replace(text, block.raw[old['start']:old['end']], 1) != block.raw:
        raise codec.SaveError('Saved-outfit readback differs from the planned record; nothing written')
    for before, now in zip(document.blocks, checked.blocks):
        if before.key != SECTION and before.raw != now.raw:
            raise codec.SaveError('Another save block changed; nothing written')
    return body, change
