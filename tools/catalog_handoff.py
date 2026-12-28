"""Nonce-bound catalog progress and install/release handshake for one process.

This module never launches a process, discovers game data or submits gameplay
actions. Native installation is acknowledged separately from user-input release.
"""
from __future__ import annotations
from collections import Counter
import json
from pathlib import Path
import re
import threading
import time

from metadata_preparation import SCHEMA
from pm_runtime import identity,private_path,read_json,write_json

COUNT_KEYS=('wardrobe','models','weapons','vehicles','armor')


def cached_generation_available(profile):
    """Cheap identity probe only; full index validation still happens in-game.

    This reads archive directories and a tiny generation stamp, never parses
    the catalog, creates an index or invokes the metadata/runtime builders.
    """
    from installation_catalog import archive_inventory,catalog_key,find_catalog,MAPPER_VERSION,PRIVATE
    if profile.get('_catalog_preparation')is not None:return True
    if profile.get('qualification_catalog_manifest')is not None or profile.get('prepared_catalog_manifest')is not None:return True
    mode=profile.get('catalog_mode','installation')
    if mode not in('installation','qualification','prepared'):return False
    stamp=dict(mapper_version=MAPPER_VERSION,source=archive_inventory(profile.get('game')or profile.get('game_dir')),
        locale=profile.get('catalog_locale','en-US'),catalog_mode=mode)
    root=private_path(profile.get('catalog_directory',PRIVATE/'catalog-index'))/mode
    return find_catalog(profile,root,catalog_key(stamp))[0]is not None


def _owned(receipt,jobdir,nonce,alive=None):
    if (receipt.get('persistent_preparation')is not True or not receipt.get('identity')
            or type(receipt.get('pid'))is not int or receipt['pid']<=0
            or not isinstance(nonce,str) or not re.fullmatch('[0-9a-f]{32}',nonce)):
        raise ValueError('Fresh owned catalog handoff identity required')
    directory=private_path(jobdir)
    if not directory.is_dir() or directory.is_symlink():raise ValueError('Existing private catalog handoff directory required')
    if alive is not None and alive(receipt['pid'])!=receipt['identity']:
        raise ValueError('Owned catalog process identity changed or exited')
    return directory


def _marker(value,receipt,nonce,state):
    return (isinstance(value,dict) and value.get('schema')==SCHEMA
        and type(value.get('version'))is int and value['version']==1
        and type(value.get('pid'))is int and value['pid']==receipt['pid']
        and value.get('nonce')==nonce and value.get('state')==state)


def _counts(value):
    if (not isinstance(value,dict) or set(value)!=set(COUNT_KEYS)
            or any(type(v)is not int or not 0<=v<=1_000_000 for v in value.values())):
        raise ValueError('Installed catalog counts must account for all five bounded domains')
    return {key:value[key]for key in COUNT_KEYS}


def _read_marker(path):
    if path.is_symlink() or not path.is_file() or not 0<path.stat().st_size<=16384:
        raise ValueError('Catalog acknowledgement is absent, linked or exceeds its bound')
    return read_json(path)


PLUGIN_STARTED=b'[plugin] Project Mandy: Preparing item catalogs before gameplay'
# Matches the runtime's warm release limit: the title must load far enough to
# run the addon's script before anything can be installed.
START_LIMIT=1200


class LogMarker:
    """Incremental, bounded scan of a growing host log for one exact line."""
    def __init__(self,path,marker=PLUGIN_STARTED,*,chunk=1<<20):
        self.path=Path(path);self.marker=marker;self.chunk=chunk;self.offset=0;self.tail=b'';self.found=False

    def __call__(self):
        if self.found:return True
        try:
            with self.path.open('rb')as file:
                file.seek(self.offset);data=file.read(self.chunk)
        except FileNotFoundError:return False
        self.offset+=len(data);window=self.tail+data
        self.found=self.marker in window;self.tail=window[-len(self.marker):]
        return self.found


def wait_installed(receipt,jobdir,nonce,expected,*,timeout=180,started=None,start_timeout=START_LIMIT,alive=identity,clock=time.monotonic,sleep=time.sleep):
    """Observe one exact installation receipt; timeout never repeats installation.

    With `started`, the bounded installation deadline begins only once the
    addon's script is running; until then only the game's liveness and the
    start limit are checked.
    """
    expected=_counts(expected);directory=_owned(receipt,jobdir,nonce,alive)
    if type(timeout)not in(int,float)or not 0<timeout<=180:raise ValueError('Catalog installation deadline must be bounded to180 seconds')
    if type(start_timeout)not in(int,float)or not 0<start_timeout<=START_LIMIT:raise ValueError('Addon start deadline must be bounded to the runtime release limit')
    if started is not None:
        start_deadline=clock()+start_timeout
        while not started() and not (directory/'installed.json').exists():
            _owned(receipt,directory,nonce,alive)
            if clock()>=start_deadline:raise TimeoutError('The game did not load far enough to start the addon; no installation or release was resent')
            sleep(min(.25,max(0,start_deadline-clock())))
    deadline=clock()+timeout
    while clock()<deadline:
        _owned(receipt,directory,nonce,alive)
        path=directory/'installed.json'
        if path.exists():
            value=_read_marker(path)
            if _marker(value,receipt,nonce,'failed'):
                raise ValueError('Native catalog installation failed: '+str(value.get('reason','no reason supplied'))[:512])
            if not _marker(value,receipt,nonce,'installed'):raise ValueError('Installed catalog receipt has another process, nonce or state')
            if _counts(value.get('counts'))!=expected:raise ValueError('Installed catalog counts disagree with the exact staged generation')
            return value
        sleep(min(.1,max(0,deadline-clock())))
    raise TimeoutError('Native catalog installation is still pending; no installation or release was resent')


def authorize_install_only(receipt,jobdir,nonce,*,alive=identity):
    """Warm-cache authority is installation only, never export or input release."""
    directory=_owned(receipt,jobdir,nonce,alive)
    if receipt.get('explicit_env',{}).get('PROJECTMANDY_CATALOG_ONLY')!='1':
        raise ValueError('Install-only authorization requires the explicit catalog-only runtime')
    path=directory/'continue.json'
    if path.exists():raise ValueError('Catalog installation was already authorized; never resend')
    value=dict(schema=SCHEMA,version=1,pid=receipt['pid'],nonce=nonce,state='continue')
    write_json(path,value);return value


def release_staged(receipt,jobdir,nonce,*,alive=identity):
    """Release gameplay as soon as staged catalogs are authorized for install.

    The addon can only install once the title has loaded far enough to run its
    script, and it keeps its own menu closed until then, so holding the game
    for that acknowledgement only adds a pause. Its receipt is observed after.
    """
    directory=_owned(receipt,jobdir,nonce,alive)
    authorized=directory/'continue.json'
    if authorized.is_symlink() or not authorized.is_file() or read_json(authorized).get('state')!='continue':
        raise ValueError('Cannot release gameplay before catalog installation is authorized')
    path=directory/'release.json'
    if path.exists():raise ValueError('Catalog release decision already exists; reconcile it instead of resending')
    # Deliberately five scalar fields: the runtime release parser is strict.
    value=dict(schema=SCHEMA,version=1,pid=receipt['pid'],nonce=nonce,state='released')
    write_json(path,value);return value


def staged_counts(profile):
    """Count actual staged arrays, including intentionally blocked model rows."""
    home=Path(profile['projectmandy_addon']['home'])
    documents={}
    for name,bound in (('wardrobe-prepared.json',64<<20),('user_models.json',4<<20),('feature_catalogue.json',4<<20)):
        path=home/name
        if path.is_symlink() or not path.is_file() or not 0<path.stat().st_size<=bound:
            raise ValueError('Staged catalog is absent, linked or exceeds its bound: '+name)
        documents[name]=read_json(path)
    wardrobe=documents['wardrobe-prepared.json'].get('items');models=documents['user_models.json'].get('models')
    entries=documents['feature_catalogue.json'].get('entries')
    if not isinstance(wardrobe,list) or not isinstance(models,list) or not isinstance(entries,list):
        raise ValueError('Staged catalog arrays are missing')
    if any(not isinstance(row,dict)or row.get('kind')not in('weapon','vehicle','armor')for row in entries):
        raise ValueError('Staged feature rows have an unsupported domain')
    kinds=Counter(row['kind']for row in entries)
    return _counts(dict(wardrobe=len(wardrobe),models=len(models),weapons=kinds['weapon'],vehicles=kinds['vehicle'],armor=kinds['armor']))


class ProgressPublisher:
    """At-most-once-per-second bounded heartbeat, independent of rendering."""
    def __init__(self,receipt,jobdir,nonce,*,clock=time.monotonic,interval=1.0):
        self.directory=_owned(receipt,jobdir,nonce);self.receipt=receipt;self.nonce=nonce
        if type(interval)not in(int,float)or not 1<=interval<=10:raise ValueError('Catalog progress interval must be1..10 seconds')
        self.clock=clock;self.started=clock();self.interval=interval;self.lock=threading.Lock();self.stop=threading.Event();self.worker=None
        self.value=dict(state='preparing',stage='catalogs',message='Preparing catalogs')
        self.error=None;self.last_write=None

    @staticmethod
    def _text(value,limit):
        # The renderer's bounded scalar JSON parser intentionally rejects JSON
        # escapes. Status is plain text; never persist paths or control input.
        text=' '.join(str(value).replace('\\','/').replace('"',"'").split())
        return ''.join(character for character in text if character.isprintable())[:limit]

    def _publish_locked(self):
        elapsed=max(0,int((self.clock()-self.started)*1000))
        value=dict(schema=SCHEMA,version=1,pid=self.receipt['pid'],nonce=self.nonce,**self.value,elapsed_ms=elapsed)
        raw=json.dumps(value,ensure_ascii=False,allow_nan=False).encode('utf-8')
        if len(raw)>16384:raise ValueError('Catalog progress exceeds16KiB')
        write_json(self.directory/'progress.json',value)
        self.last_write=self.clock()

    def update(self,stage,message,*,completed=None,total=None,failed=False):
        with self.lock:
            if self.error is not None:raise OSError('Catalog progress publication failed')from self.error
            self.value=dict(state='failed'if failed else'preparing',stage=self._text(stage,64),message=self._text(message,1024))
            if completed is not None and total is not None:
                if type(completed)is not int or type(total)is not int or not 0<=completed<=total<=1_000_000_000:
                    raise ValueError('Catalog progress counters are invalid')
                self.value.update(completed=completed,total=total)
            if failed or self.last_write is None or self.clock()-self.last_write>=self.interval:self._publish_locked()

    def observe(self,line):
        if line.startswith('LARP_STAGE '):
            event=json.loads(line[len('LARP_STAGE '):]);stage=event.get('stage','catalogs');message=event.get('message','Preparing catalogs')
            if message.startswith('Indexing prepared'):stage='index'
            elif message.startswith('Projecting prepared'):stage='projection'
            self.update(stage,message,completed=event.get('completed'),total=event.get('total'),failed=event.get('state')=='failed')
        elif line.startswith('LARP_PROGRESS '):
            with self.lock:stage=self.value['stage']
            self.update(stage,line[len('LARP_PROGRESS '):])

    def start(self):
        if self.worker is not None:raise ValueError('Catalog progress worker already started')
        with self.lock:self._publish_locked()
        def heartbeat():
            while not self.stop.wait(self.interval):
                try:
                    with self.lock:self._publish_locked()
                except Exception as error:self.error=error;return
        self.worker=threading.Thread(target=heartbeat,name='catalog-progress',daemon=True);self.worker.start();return self

    def close(self):
        self.stop.set()
        if self.worker is not None:self.worker.join(timeout=2)
