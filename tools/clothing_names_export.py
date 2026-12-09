"""Enrich a private qualified clothing overlay from its pinned source captures.

No process handle, game call or input is used. Original names remain private.
An item qualifier is not proof of every inherited appearance state's color.
"""
from __future__ import annotations
import argparse
import copy
import hashlib
import json
from pathlib import Path

from feature_catalogue import private, read_json, atomic_write, key
import appearance_live_probe as live


def enrich_report(base, captures):
    if (base.get('schema') != 1 or base.get('status') != 'runtime_item_display_names' or
            base.get('read_only') is not True or base.get('title_sha256') != live.TITLE_SHA256 or
            not isinstance(base.get('rows'), list) or len(base['rows']) > 32768):
        raise ValueError('Qualified bounded item-name overlay required')
    pinned = {row['sha256'] for row in base.get('provenance', [])}
    result = copy.deepcopy(base)
    by_key = {}
    for row in result['rows']:
        by_key.setdefault(key(row['key'], 32), []).append(row)
    seen = {}; receipts = []; encoding_repairs = set()
    for capture, digest in captures:
        if digest not in pinned:
            raise ValueError('Capture hash is not pinned by the qualified name overlay')
        if (capture.get('read_only') is not True or capture.get('no_native_calls') is not True or
                capture.get('pid') != base.get('pid') or
                str(capture.get('creation_filetime')) != str(base.get('creation_filetime')) or
                not isinstance(capture.get('rows'), list) or len(capture['rows']) > 32768):
            raise ValueError('Capture identity/read-only provenance differs')
        receipts.append(digest)
        for source in capture['rows']:
            ident = key(source['key'], 32)
            if source.get('runtime_text_verified') is not True: continue
            qualifier = source.get('qualifier_text')
            if not qualifier: continue
            if (not isinstance(qualifier, str) or qualifier != qualifier.strip() or
                    not qualifier.isprintable() or len(qualifier.encode('utf-8')) > 240):
                raise ValueError('Qualifier text is not bounded readable text')
            types = source.get('label_types', source.get('labels', []))
            evidence = [row for row in types if key(row['type_key'], 32) == 0x73186832]
            if len(evidence) != 1 or not evidence[0].get('values'):
                raise ValueError('Qualifier lacks exact ItemDB label-type evidence')
            candidates = by_key.get(ident, [])
            if 'category' in source:
                candidates = [row for row in candidates if key(row['category'], 32) == key(source['category'], 32)]
            elif len(candidates) != 1:
                continue
            for row in candidates:
                if row.get('item_name_text') != source.get('item_name_text'):
                    # Repair only a provable old UTF8-as-CP1252 export error,
                    # using exact text from its SHA-pinned original capture.
                    correct = source.get('item_name_text')
                    try:
                        legacy = correct.encode('utf-8').decode('cp1252') if isinstance(correct, str) else None
                    except UnicodeError:
                        legacy = None
                    if legacy != row.get('item_name_text'):
                        raise ValueError('Pinned capture name conflicts with qualified overlay')
                    row['item_name_text'] = correct
                    encoding_repairs.add((ident, key(row['category'], 32)))
                token = ident, key(row['category'], 32)
                if token in seen and seen[token] != qualifier:
                    raise ValueError('Pinned captures contain conflicting item qualifiers')
                seen[token] = qualifier
                row.update(qualifier_text=qualifier, qualifier_label_type='0x73186832',
                           item_qualifier_verified=True, state_specific_label_verified=False,
                           qualifier_scope='Exact ItemDB item qualifier; inherited state color unverified')
    result['qualifier_enrichment'] = {'qualified_items': len(seen), 'source_capture_sha256': sorted(set(receipts)),
                                    'exact_encoding_repairs': len(encoding_repairs), 'state_color_authority': False}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base-overlay', type=Path, required=True)
    parser.add_argument('--capture', type=Path, action='append', required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    if not 1 <= len(args.capture) <= 8: parser.error('One to eight explicitly selected captures required')
    out = private(args.out)
    if out.exists(): raise ValueError('New private output required; original overlay remains untouched')
    base = read_json(private(args.base_overlay)); captures = []
    for path in args.capture:
        path = private(path)
        with path.open('rb') as file: raw = file.read((16 << 20) + 1)
        if len(raw) > 16 << 20: raise ValueError('Capture byte budget exceeded')
        captures.append((json.loads(raw), hashlib.sha256(raw).hexdigest()))
    result = enrich_report(base, captures)
    out.parent.mkdir(parents=True, exist_ok=True)
    atomic_write(out, json.dumps(result, ensure_ascii=False, separators=(',', ':')) + '\n')
    print(json.dumps({'output': str(out), 'named_items': len(result['rows']),
                      'qualified_item_qualifiers': result['qualifier_enrichment']['qualified_items'],
                      'game_mutations': False}))


if __name__ == '__main__': main()
