"""Validate static names acquired by the supervised read-only preparation job.

Names and producer fingerprints are display evidence, never process addresses,
ownership, compatibility or permission to grant/equip an item.
"""
import hashlib
import json
import re


def weapon_display_snapshot(report, wanted, *, locale, title_sha256):
    if (not isinstance(report,dict) or report.get('schema')!=1 or report.get('status')!='runtime_weapon_display_names'
        or report.get('read_only')is not True or report.get('no_native_calls')is not True
        or report.get('locale')!=locale or report.get('title_sha256')!=title_sha256):
        raise ValueError('Prepared weapon names lack their exact locale/title/read-only origin')
    if not isinstance(wanted,set)or not 0<len(wanted)<=512 or any(type(key)is not int or not 0<key<=0xffffffff for key in wanted):raise ValueError('Prepared name identity set exceeds its bound')
    rows=report.get('rows');unresolved=report.get('unresolved_keys');ambiguous=report.get('ambiguous_keys')
    if not all(isinstance(value,list)and len(value)<=512 for value in (rows,unresolved,ambiguous)):
        raise ValueError('Prepared name outcome lists exceed their bounds')
    seen=set();output=[]
    for row in rows:
        key=int(row['key'],0);label_key=int(row['label_key'],0);name=row.get('display_name')
        if (key not in wanted or key in seen or not 0<label_key<=0xffffffff or row.get('runtime_text_verified')is not True
            or not isinstance(name,str)or not name or name!=name.strip()or not name.isprintable()or len(name.encode('utf8'))>120):
            raise ValueError('Prepared weapon display outcome is invalid or duplicated')
        seen.add(key);output.append(dict(key=f'0x{key:08x}',label_key=f'0x{label_key:08x}',display_name=name,runtime_text_verified=True))
    groups=[]
    for values in (unresolved,ambiguous):
        group=[]
        for value in values:
            key=int(value,0)
            if key not in wanted or key in seen:raise ValueError('Prepared weapon outcomes overlap or invent identities')
            seen.add(key);group.append(f'0x{key:08x}')
        groups.append(group)
    if seen!=wanted:raise ValueError('Every prepared weapon name needs an explicit outcome')
    if not isinstance(report.get('code_profiles'),list)or len(report['code_profiles'])>16:raise ValueError('Prepared accessor qualification evidence is missing')
    proof=hashlib.sha256(json.dumps(report.get('code_profiles'),sort_keys=True,separators=(',',':')).encode()).hexdigest()
    return dict(schema='ProjectMandy.PreparedWeaponNames',version=1,read_only=True,no_native_calls=True,
        title_sha256=title_sha256,locale=locale,rows=output,unresolved_keys=groups[0],ambiguous_keys=groups[1],producer_sha256=proof)


def runtime_name_source(snapshot, row):
    if snapshot.get('schema')!='ProjectMandy.PreparedWeaponNames' or snapshot.get('version')!=1 or row.get('runtime_text_verified')is not True:
        raise ValueError('Prepared TextStore name source is unavailable')
    return dict(kind='localized',origin='preparation_textstore',producer='read_only_typed_TextStore',
        title_sha256=snapshot['title_sha256'],key=int(row['label_key'],0),
        producer_sha256=snapshot['producer_sha256'],runtime_text_verified=True)


def verified_name_source(source, *, title_sha256):
    if not isinstance(source,dict)or source.get('kind')not in ('localized','internal_name'):return False
    if source.get('archive')and source.get('entry'):return True
    return (source.get('kind')=='localized'and source.get('origin')=='preparation_textstore'
        and source.get('producer')=='read_only_typed_TextStore'and source.get('runtime_text_verified')is True
        and source.get('title_sha256')==title_sha256 and type(source.get('key'))is int and 0<source['key']<=0xffffffff
        and bool(re.fullmatch('[0-9a-f]{64}',str(source.get('producer_sha256','')))))
