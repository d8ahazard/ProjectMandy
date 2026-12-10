"""Reviewed display mappings, separate from installed eligibility or authority.

Only small name/identifier tables ship. Assets, saves, process addresses and
binding tables are not accepted here. Callers still qualify live definitions.
"""
from __future__ import annotations
import json
from pathlib import Path
import re

DOMAINS={'clothing','models','vehicles'}
ROOT=Path(__file__).resolve().parents[2]/'data'/'catalogs'
SCHEMA='ProjectMandy.BundledMappings'


def _hex(value,bits):
    return isinstance(value,str) and bool(re.fullmatch(r'0x[0-9a-fA-F]{'+str(bits//4)+'}',value)) and int(value,16)>0


def _text(value,limit):
    return isinstance(value,str) and bool(value) and value==value.strip() and value.isprintable() and len(value.encode('utf-8'))<=limit


def load(domain,*,title_sha256,locale='en-US',root=None):
    """Return applicable factual mappings, never runtime mutation permission.

    Missing tables and other installation/locale identities are inapplicable;
    corrupt or oversized tables are explicit errors, never partial success.
    ``und`` means the entries are locale-independent internal identifiers.
    """
    if domain not in DOMAINS:raise ValueError('Unknown bundled mapping domain')
    if not isinstance(title_sha256,str) or not re.fullmatch('[0-9a-f]{64}',title_sha256):
        raise ValueError('Exact installation identity required for bundled mappings')
    path=(Path(root) if root is not None else ROOT)/(domain+'.json')
    if not path.exists():return []
    if path.is_symlink() or not path.is_file() or not 0<path.stat().st_size<=4<<20:
        raise ValueError('Bundled mapping file is missing, linked or exceeds4MiB')
    def unique(pairs):
        out={}
        for key,value in pairs:
            if key in out:raise ValueError('Bundled mapping repeats a JSON field')
            out[key]=value
        return out
    document=json.loads(path.read_text(encoding='utf-8'),object_pairs_hook=unique)
    if (not isinstance(document,dict) or set(document)-{'schema','version','domain','title_sha256','locale','origin','entries'}
            or document.get('schema')!=SCHEMA or type(document.get('version'))is not int or document['version']!=1
            or document.get('domain')!=domain or not re.fullmatch('[0-9a-f]{64}',str(document.get('title_sha256','')))
            or not isinstance(document.get('locale'),str) or not re.fullmatch('[A-Za-z0-9_-]{1,32}',document['locale'])):
        raise ValueError('Bundled mapping header differs from the reviewed format')
    origin=document.get('origin')
    if origin is not None and (not isinstance(origin,dict) or set(origin)-{'kind','basis','record_count'}
            or not _text(origin.get('kind'),120) or not _text(origin.get('basis'),512)
            or type(origin.get('record_count'))is not int):
        raise ValueError('Bundled mapping origin is not bounded display provenance')
    rows=document.get('entries')
    if not isinstance(rows,list) or len(rows)>131072 or (origin is not None and origin['record_count']!=len(rows)):
        raise ValueError('Bundled mapping counts exceed the reviewed format')
    seen=set()
    for row in rows:
        if not isinstance(row,dict):raise ValueError('Bundled mapping entry must be an object')
        if domain=='vehicles':
            valid=(not set(row)-{'key','name','category','category_basis','model_kind','class_id'} and _hex(row.get('key'),64)
                   and isinstance(row.get('name'),str) and re.fullmatch('[A-Za-z0-9_]{1,128}',row['name'])
                   and ('category'not in row or (_text(row['category'],64) and _text(row.get('category_basis'),256)))
                   and ('category_basis'not in row or 'category'in row)
                   and all(field not in row or type(row[field])is int and 0<=row[field]<=65535
                           for field in ('model_kind','class_id')))
            identity=row.get('key','').lower() if isinstance(row.get('key'),str) else None
        elif domain=='models':
            valid=(not set(row)-{'kind','model_key','name32','internal_name','spawn_blocked_reason'}
                   and row.get('kind')=='ped' and _hex(row.get('model_key'),64) and _hex(row.get('name32'),32)
                   and isinstance(row.get('internal_name'),str) and re.fullmatch('[A-Za-z0-9_]{1,128}',row['internal_name'])
                   and ('spawn_blocked_reason'not in row or _text(row['spawn_blocked_reason'],384)))
            identity=row.get('model_key','').lower() if isinstance(row.get('model_key'),str) else None
        else:
            valid=(set(row)=={'key','category','label','scope'} and _hex(row.get('key'),32)
                   and _hex(row.get('category'),32) and _text(row.get('label'),240)
                   and row.get('scope')=='base_garment_key_category')
            identity=(str(row.get('key','')).lower(),str(row.get('category','')).lower())
        if not valid or identity in seen:raise ValueError('Bundled mapping entry is unresolved, duplicated or contains unreviewed data')
        seen.add(identity)
    if document['title_sha256']!=title_sha256 or document['locale']not in ('und',locale):return []
    return rows
