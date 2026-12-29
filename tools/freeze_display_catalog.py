"""Build a portable display projection once from reviewed trainer inputs.

Run outside the launch path. Never copy a session, binding database, archive,
local provenance, ownership or live qualification into this artifact.
"""
import argparse
import hashlib
import json
from pathlib import Path

FILES = {
    'wardrobe_browse': 'wardrobe-prepared.json',
    'feature_catalogue': 'feature_catalogue.json',
    'user_models': 'user_models.json',
}
TITLE = 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'


def rows(items, keys):
    allowed = keys.split()
    return [{k: row[k] for k in allowed if k in row} for row in items]


def project(wardrobe, features, models, generation):
    if (wardrobe.get('title_sha256') != TITLE or wardrobe.get('catalog_id') != generation
            or features.get('installation_generation') != generation or features.get('build') != 1794606036
            or wardrobe.get('status') != 'available' or wardrobe.get('total_items') != len(wardrobe['items'])
            or wardrobe.get('offset') != 0 or wardrobe.get('has_more') is not False
            or models.get('schema') != 'ProjectMandy.UserModels'):
        raise ValueError('Mixed or incomplete display generation')
    # application_mapped describes a static item/state pair. The trainer still
    # checks the current player, registration, availability and fit separately.
    items = rows(wardrobe['items'], 'id label category body key state application_mapped application_blocker '
                 'variant_group variant_group_verified family_id family_verified variant_id variant_label '
                 'variant_verified style_id style_verified style_label')
    categories = rows(wardrobe['categories'], 'id label kind')
    ids = {c['id'] for c in categories}
    if (not items or len(ids) != len(categories) or len({i['id'] for i in items}) != len(items)
            or any(i.get('application_mapped') is not True or i['category'] not in ids for i in items)):
        raise ValueError('Unresolved clothing display relation')
    choices = rows(features['entries'], 'kind key state label category source label_basis group_key category_basis')
    people = rows(models['models'], 'kind key label category family_id family_label variant_label spawn_blocked_reason')
    if not people or {r['kind'] for r in choices} != {'weapon', 'vehicle'}:
        raise ValueError('Missing display domain')
    return {
        'wardrobe_browse': dict(schema='ProjectMandy.PreparedWardrobe', version=1, title_sha256=TITLE,
            catalog_id=generation, status='available', total_items=len(items), offset=0, has_more=False,
            categories=categories, items=items, coverage_complete=False, trainer_ready=False, caps={'browse': True}),
        'feature_catalogue': dict(version=1, build=1794606036, installation_generation=generation,
                                  catalog_complete=False, catalog_mode='prepared', entries=choices),
        'user_models': dict(schema='ProjectMandy.UserModels', version=1, models=people),
    }


def freeze(session, output):
    manifest = json.loads((session/'staging-manifest.private.json').read_bytes())['prepared_metadata']
    if manifest['mode'] != 'prepared' or manifest['title_sha256'] != TITLE:
        raise ValueError('Expected reviewed display-only metadata for this game build')
    inputs = []
    for key, name in FILES.items():
        record = manifest['files'][key]
        data = (session/'shvi'/name).read_bytes()
        if len(data) != record['bytes'] or hashlib.sha256(data).hexdigest() != record['sha256']:
            raise ValueError('Original staged input changed: '+key)
        inputs.append(json.loads(data))
    projected = project(*inputs, manifest['generation'])
    output.mkdir(parents=True, exist_ok=False)
    for key, name in FILES.items():
        raw = json.dumps(projected[key], ensure_ascii=False, sort_keys=True, separators=(',', ':')).encode()
        if b':\\\\' in raw or b':/' in raw or b'file://' in raw:
            raise ValueError('Path in display mapping')
        (output/name).write_bytes(raw)
        print(name, len(raw), hashlib.sha256(raw).hexdigest())


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('session', type=Path)
    p.add_argument('output', type=Path)
    a = p.parse_args()
    freeze(a.session, a.output)
