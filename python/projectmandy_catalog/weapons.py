"""Resolve typed installed weapon families without a recovered weapon list.

Only schema identities/layout relationships are code constants. Item keys,
names, models, presets and group records come from the user's decoded files.
The relationship was correlated against the inspected native registry->info->
definition chain; matching a display string alone never supplies a weapon.
"""
from __future__ import annotations
from collections import defaultdict


def joaat(text):
    result = 0
    for byte in text.encode('ascii'):
        result=(result+byte)&0xffffffff; result=(result+(result<<10))&0xffffffff; result ^= result>>6
    result=(result+(result<<3))&0xffffffff; result ^= result>>11
    return (result+(result<<15))&0xffffffff


GROUPS = {joaat('group_'+name): label for name, label in (
    ('pistol','Pistols'), ('revolver','Revolvers'), ('smg','SMGs'), ('rifle','Rifles'),
    ('mg','Machine guns'), ('shotgun','Shotguns'), ('sniper','Sniper rifles'),
    ('heavy','Machine guns'), ('launcher','Launchers'), ('melee','Melee'), ('thrown','Explosives'),
    ('stungun','Stun guns'), ('petrolcan','Special'), ('fireextinguisher','Special'))}


def collect(document, source):
    root = document.get('root') or {}
    if not isinstance(root, dict) or not isinstance(root.get('b411fa7e'), list): return []
    rows = []
    for node in root['b411fa7e']:
        if not isinstance(node, dict): continue
        if node.get('_struct') in ('bc92474a','5ad6772f','85492dc3') or '66239f17' in node:
            rows.append({'node': node, 'source': dict(source)})
    return rows


def resolve(records, labels):
    """`labels` contains independently qualified locale/key text, not guesses.

    Values are {text, source}; an ambiguous/missing bank lookup is absent. A
    caller must resolve primary-name overrides before declaring all names ready.
    """
    by_key = defaultdict(list); definitions = defaultdict(list)
    for record in records:
        node = record['node']; key = node.get('acec22be')
        if type(key) is not int or not 0 < key < 1 << 32: continue
        by_key[key].append(record)
        if node.get('_struct') == 'bc92474a': definitions[key].append(record)
    result = []
    for key, candidates in sorted(definitions.items()):
        blockers = []; definition_links={record['node'].get('a99c100b') for record in candidates}
        item = {'id':f'weapon:{key:08x}', 'domain':'weapons', 'weapon_key':key,
            'sources':[record['source'] for record in candidates], 'application_mapped':False,
            'proof':{'definition_link':False,'category_link':False,'equip_link':False}}
        if len(definition_links) != 1:
            blockers.append('Installed definitions disagree on the weapon-info relationship')
        else:
            info=[record for record in by_key[next(iter(definition_links))] if '66239f17' in record['node']]
            groups={record['node'].get('66239f17') for record in info}
            part_sets={record['node'].get('20fa4150') for record in info}
            if len(groups)!=1 or not info:
                blockers.append('Weapon-info/group relationship is absent or ambiguous')
            else:
                group=next(iter(groups)); item['weapon_group']=group
                if group not in GROUPS: blockers.append('Actual weapon group has no qualified menu category')
                else: item['category']=GROUPS[group]; item['proof']['category_link']=True
                item['proof']['definition_link']=True
            models = set()
            for part_set in part_sets:
                for record in by_key[part_set]:
                    if record['node'].get('_struct')!='5ad6772f': continue
                    slots=record['node'].get('d566f590',[])
                    # Melee part sets name their only base slot `frame` instead of `root`.
                    base=joaat('root') if any(slot.get('5cceffc2')==joaat('root') for slot in slots) else joaat('frame')
                    for slot in slots:
                        if slot.get('5cceffc2')!=base: continue
                        for option in slot.get('c87176c1',[]):
                            if option.get('86c3d806') is not None: continue
                            for model in by_key[option.get('cac8083d')]:
                                if model['node'].get('_struct')=='85492dc3':
                                    ident=model['node'].get('873ef899')
                                    if type(ident) is int and ident: models.add(ident)
            if len(models)!=1: blockers.append('Base equipped-model relationship is absent, conditional or ambiguous')
            else: item['equip_model']=next(iter(models)); item['proof']['equip_link']=True
            item['application_mapped']=all(item['proof'].values())
        name=labels.get(key)
        if name and isinstance(name.get('text'), str) and name['text'].strip():
            source=dict(name['source'],kind=name['source'].get('kind','localized'));source.setdefault('key',key)
            item.update(label=name['text'], label_source=source)
        else: blockers.append('Primary localized item-name relationship is unresolved')
        item.update(disposition='unresolved'if blockers else'selectable',blockers=blockers)
        result.append(item)
    return result
