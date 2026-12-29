"""Pinned display tables only. Never an archive reader or runtime authority."""
from pathlib import Path
import shutil

TITLE = 'e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993'
GENERATION = '2e9cef18613aa4e21373d91616dc19dd0e3fad3f4630796b9180d6a27c26f60d'
FILES = {
    'wardrobe_browse': ('wardrobe-prepared.json', 6312178, 'b4bdb6d6d6cf87ff85ae06fa6b492474eb5292813b27f2564f0e60ef7d012480'),
    'feature_catalogue': ('feature_catalogue.json', 102905, '1b5d9b45da5d796a61a965f3a01f607449cbbe5c4660479bde68925ad6cf7a27'),
    'user_models': ('user_models.json', 133082, '1de1c6d2b9f18f865ac0b3b431d1d10fe1d5cac9bbf48cfcf565f2527376169b'),
}


def check_manifest(manifest):
    # The ordinary portable integrity pass already hashed each member.
    actual = {r['path']: (r['bytes'], r['sha256']) for r in manifest['files']
              if r['path'].startswith('display/')}
    expected = {'display/'+name: (size, sha) for name, size, sha in FILES.values()}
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
