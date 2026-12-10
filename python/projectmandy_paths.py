"""Original shared private-data defaults; no developer installation paths."""
from __future__ import annotations
import os
from pathlib import Path


def private_root(environment=None):
    env=os.environ if environment is None else environment
    # One public storage override across the launcher, trainer helpers and SDK.
    # Retain the legacy name only as a fallback for existing integrations.
    configured=env.get('PROJECTMANDY_DATA_DIR') or env.get('PROJECTMANDY_PRIVATE_DIR')
    if configured:return Path(configured).expanduser()
    base=env.get('LOCALAPPDATA') or env.get('XDG_DATA_HOME') or str(Path.home()/'.local/share')
    return Path(base).expanduser()/'ProjectMandy'


def save_engine(environment=None):
    env=os.environ if environment is None else environment
    configured=env.get('PROJECT_MANDY_SAVE_ENGINE')
    return Path(configured).expanduser()if configured else private_root(env)/'deps/save-engine'


def inside_game_installation(path, environment=None):
    """Protect configured installations without developer drive assumptions."""
    env=os.environ if environment is None else environment
    path=Path(path).resolve()
    roots=tuple(Path(env[key]).expanduser().resolve() for key in
                ('PROJECTMANDY_GAME_DIR','VICTORY_GAME_DIR') if env.get(key))
    return any(path==root or root in path.parents for root in roots) or any(
        (parent/'game_scarlett_master.exe').is_file() for parent in (path,*path.parents))
