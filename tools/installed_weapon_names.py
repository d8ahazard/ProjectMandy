"""Resolve local loadout XML weapon-spec names; ships no names or game data.

An exact internal identity is display metadata, never grant/equip authority.
"""
from __future__ import annotations
import hashlib
import re
import xml.etree.ElementTree as ET
from collections import defaultdict
from feature_catalogue import weapon_name_hash


def collect(documents,wanted,*,title_sha256):
    if title_sha256!='e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993':
        raise ValueError('Installed weapon-name title identity differs')
    if not isinstance(wanted,set)or len(wanted)>4096 or any(type(k)is not int or not 0<k<=0xffffffff for k in wanted):
        raise ValueError('Registered weapon identity set is unbounded')
    rows=defaultdict(lambda:dict(names=set(),contexts=[],sources=[]));count=0
    for text,source in documents:
        count+=1
        if count>8192 or not isinstance(text,str)or len(text.encode('utf-8'))>16<<20:
            raise ValueError('Installed XML source exceeds its bound')
        if '<!DOCTYPE' in text.upper()or '<!ENTITY' in text.upper():raise ValueError('External/entity XML is refused')
        try:root=ET.fromstring(text)
        except ET.ParseError as error:raise ValueError('Installed loadout XML is malformed')from error
        if root.tag!='CPedInventoryLoadOutManager':continue
        provenance=dict(source,sha256=hashlib.sha256(text.encode('utf-8')).hexdigest())
        for loadout in root.findall('./LoadOuts/Item'):
            context=loadout.findtext('Name')or ''
            for item in loadout.findall('./Items/Item'):
                if item.get('type')!='CLoadOutWeapon':continue
                raw=item.findtext('WeaponSpec')
                if not raw:continue
                name=raw.strip().lower()
                if not re.fullmatch(r'weaponspec_[a-z0-9_]{1,100}',name):continue
                ident=weapon_name_hash(name)
                if ident not in wanted:continue
                entry=rows[ident];entry['names'].add(name)
                if context and context not in entry['contexts']:entry['contexts'].append(context)
                if provenance not in entry['sources']:entry['sources'].append(provenance)
    resolved=[];ambiguous=[]
    for ident,entry in sorted(rows.items()):
        if len(entry['names'])!=1:ambiguous.append(f'0x{ident:08X}');continue
        resolved.append(dict(key=f'0x{ident:08X}',name=next(iter(entry['names'])),
            exact_hash_verified=True,usage_context='ped inventory loadout weapon',
            loadouts=sorted(entry['contexts']),sources=entry['sources']))
    return dict(schema=1,status='installed_weapon_internal_names',read_only=True,no_native_calls=True,
        title_sha256=title_sha256,rows=resolved,ambiguous_keys=ambiguous,
        unresolved_keys=[f'0x{k:08X}'for k in sorted(wanted-{int(r['key'],0)for r in resolved})],
        scope='Exact internal WeaponSpec literals in typed installed loadout records; no donor tables or gameplay mutation')
