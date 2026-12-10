"""Preparation-only exact garment label lookup through qualified cached text.

The caller supplies its existing qualified reader and owned title. This helper
opens no process, invokes no native, requests no bank and performs no mutation.
It queries only actual ItemDB alias primary/qualifier keys, never a dictionary.
"""
from __future__ import annotations
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from projectmandy_catalog.prepared_garment_names import label_requirements, prepare_snapshot
from weapon_names_probe import check_profiles, collect_text, SPANS
from appearance_live_probe import TITLE_SHA256


def _digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(',', ':'),
        ensure_ascii=True, allow_nan=False).encode()).hexdigest()


def collect_wardrobe_display_names(reader, title, itemdb, locale, *, runtime_module=None, anchors):
    """Return a static PreparedGarmentNames snapshot, with every key accounted.

    Existing TextStore lookup bounds remain unchanged: <=256 requested label
    keys per batch (plus <=8 controls), <=65536 probes and <=1024 found nodes.
    At most2048 exact keys are admitted; current aliases require45, one batch.
    Bank identities must agree across all batches. Misses remain unresolved.
    """
    if (not isinstance(anchors, dict) or not 2 <= len(anchors) <= 8
            or any(type(key) is not int or not 0 < key <= 0xffffffff
                or not isinstance(text, str) or not text or len(text.encode('utf-8')) > 120
                for key, text in anchors.items())):
        raise ValueError('Two to eight existing typed text controls are required')
    if itemdb.get('title_sha256') != TITLE_SHA256:
        raise ValueError('ItemDB title differs from the supported qualified TextStore profile')
    requirements = label_requirements(itemdb)
    before = check_profiles(reader, title, runtime_module)
    wanted = sorted(requirements['keys']); rows = []; unresolved = []; ambiguous = []
    generation = None
    for offset in range(0, len(wanted), 256):
        batch = wanted[offset:offset + 256]
        capture = collect_text(reader, title, sorted(set(batch) | set(anchors)), anchors)
        current = _digest(dict(bank_tokens=capture['bank_tokens'],
            default_handle=capture['default_handle'], resource_pool_capacity=capture['resource_pool_capacity']))
        if generation is not None and generation != current:
            raise ValueError('Cached TextStore bank generation changed across wardrobe batches')
        generation = current; names = {}
        if capture.get('text_qualified') is not True: raise ValueError('Unqualified cached text capture')
        for node in capture['nodes']:
            if node.get('text_qualified') is not True: raise ValueError('Unqualified cached text node')
            key = int(node['key'], 16)
            names.setdefault(key, set()).add(node['text'])
        for key in batch:
            values = names.get(key, set())
            identity = f'0x{key:08x}'
            if len(values) > 1: ambiguous.append(identity)
            elif not values: unresolved.append(identity)
            else:
                text = next(iter(values))
                if (not text or text != text.strip() or not text.isprintable()
                        or len(text.encode('utf-8')) > 240):
                    unresolved.append(identity)
                else: rows.append(dict(label_key=identity, display_name=text, runtime_text_verified=True))
    if check_profiles(reader, title, runtime_module) != before:
        raise ValueError('Qualified TextStore accessor changed across wardrobe lookup')
    evidence = dict(accessor_profile_sha256=_digest(dict(spans=SPANS, qualification=before)),
        text_controls_sha256=_digest({f'0x{key:08x}': text for key, text in sorted(anchors.items())}),
        bank_generation_sha256=generation or _digest('No exact wardrobe label keys'))
    report = dict(schema=1, status='runtime_garment_display_names', read_only=True, no_native_calls=True,
        title_sha256=itemdb.get('title_sha256'), locale=locale,
        item_projection_sha256=requirements['item_projection_sha256'], producer_evidence=evidence,
        rows=rows, unresolved_keys=unresolved, ambiguous_keys=ambiguous)
    return prepare_snapshot(report, itemdb, locale=locale, title_sha256=itemdb.get('title_sha256'))
