"""Pinned display tables only. Never an archive reader or runtime authority."""
from pathlib import Path
import shutil
import hashlib
import os
import tempfile

TITLE = 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'
GENERATION = '2e9cef18613aa4e21373d91616dc19dd0e3fad3f4630796b9180d6a27c26f60d'
FILES = {
    'wardrobe_browse': ('wardrobe-prepared.json', 6312178, 'b4bdb6d6d6cf87ff85ae06fa6b492474eb5292813b27f2564f0e60ef7d012480'),
    'feature_catalogue': ('feature_catalogue.json', 102905, '1b5d9b45da5d796a61a965f3a01f607449cbbe5c4660479bde68925ad6cf7a27'),
    'user_models': ('user_models.json', 133082, '1de1c6d2b9f18f865ac0b3b431d1d10fe1d5cac9bbf48cfcf565f2527376169b'),
}


# Separate from the three session catalog files. F4 reads this projection
# from trainer-settings, including on a machine without a development profile.
SALON = ('hairstyles.txt', 11412, '4bfd31a21eb6b8c4a1c7bc113c273aa7f65e8ccf90c6a13964c3e93d1b29dee9')


def install_salon(root, settings):
    name, size, digest = SALON
    source = root/'display'/name
    if source.stat().st_size != size or hashlib.sha256(data := source.read_bytes()).hexdigest() != digest:
        raise ValueError('The hairstyle table differs from the reviewed release')
    settings.mkdir(parents=True, exist_ok=True)
    target = settings/'hairstyles.private.txt'
    if target.exists():
        if target.stat().st_size == size and target.read_bytes() == data:
            return
        # Retain a developer's prior table before upgrading the managed copy.
        with tempfile.NamedTemporaryFile(dir=settings, prefix='hairstyles-', suffix='.bak', delete=False) as backup:
            with target.open('rb') as original:
                shutil.copyfileobj(original, backup)
    with tempfile.NamedTemporaryFile(dir=settings, prefix='salon-', delete=False) as temp:
        temp.write(data)
    try:
        os.replace(temp.name, target)
    finally:
        Path(temp.name).unlink(missing_ok=True)


def check_manifest(manifest):
    # The ordinary portable integrity pass already hashed each member.
    actual = {r['path']: (r['bytes'], r['sha256']) for r in manifest['files']
              if r['path'].startswith('display/')}
    expected = {'display/'+name: (size, sha) for name, size, sha in FILES.values()}
    expected['display/'+SALON[0]] = SALON[1:]
    if manifest.get('display_catalog') != GENERATION or actual != expected:
        raise ValueError('This portable has a missing or mixed catalog. Extract a complete matching build.')


def title_stamp(game):
    path = (Path(game)/'game_scarlett_master.exe').resolve()
    st = path.stat()
    return [str(path), st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns]


def stage(root, home, bindings, stamp):
    # Reuse the supported executable SHA checked by native binding preparation.
    if bindings.get('title_sha256') != TITLE:
        raise ValueError('The installed game does not match this portable catalog')
    files = {}
    for key, (name, size, sha) in FILES.items():
        destination = home/name
        with (root/'display'/name).open('rb') as source, destination.open('xb') as target:
            shutil.copyfileobj(source, target)
        files[key] = dict(path=str(destination), bytes=size, sha256=sha)
    return dict(mode='prepared', generation=GENERATION, title_sha256=TITLE, title_stamp=stamp,
                files=files, coverage_complete=False, trainer_ready=False)


def validate_session(profile, metadata):
    if (profile.get('display_catalog') != GENERATION or metadata.get('generation') != GENERATION
            or metadata.get('title_sha256') != TITLE or metadata.get('mode') != 'prepared'
            or (profile.get('native_binding_preparation') or {}).get('title_sha256') != TITLE
            or metadata.get('title_stamp') != title_stamp(profile['game'])):
        raise ValueError('Game or display catalog changed since setup. Reopen the launcher.')
    files = metadata.get('files', {})
    if set(files) != set(FILES) or any(
            (files[k].get('bytes'), files[k].get('sha256')) != (size, sha)
            for k, (_, size, sha) in FILES.items()):
        raise ValueError('Staged display catalog differs from the portable generation')


def preparation():
    return dict(mode='prepared', source='shipped', trainer_ready=False,
                installation=dict(generation=GENERATION, state='prepared', coverage_complete=False))
