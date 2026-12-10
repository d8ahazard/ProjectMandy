"""Launcher-owned addon-home junctions; never deletes an existing entry.

The caller first validates its qualified addon launch plan. This module checks
staging identity and filesystem ownership, not native mutation qualification.
"""
from __future__ import annotations
import json
import os
from pathlib import Path
import re
import subprocess
import uuid
import hashlib
from pm_runtime import active_titles, sha256, write_json

PAYLOADS={'core':'addon/shvi_core.dll','host_dll':'addon/ProjectMandyHost.dll',
          'trainer':'shvi/plugins/project_mandy.asi','native_bindings':'shvi/natives/1794606036.json'}


def absolute(value):
    try:path=Path(value)
    except TypeError:raise ValueError('Addon home paths must be explicit absolute paths') from None
    if not path.is_absolute() or any(c in str(path) for c in ('\0','\r','\n')):
        raise ValueError('Addon home paths must be explicit absolute paths')
    return path


def inside(path,root):
    return path==root or root in path.parents


def validate_home(home,state_root):
    home=absolute(home).resolve(strict=True)
    if home.name.lower()!='shvi' or not inside(home,state_root) or home==state_root or not home.is_dir():
        raise ValueError('Addon home must be a staged shvi directory inside the configured state root')
    session=home.parent;manifest=session/'staging-manifest.private.json'
    if not manifest.is_file() or manifest.resolve().parent!=session or not 0<manifest.stat().st_size<=256*1024:
        raise ValueError('Addon home needs its bounded same-session staging manifest')
    raw=manifest.read_bytes();value=json.loads(raw.decode('utf-8-sig'))
    if not isinstance(value,dict):raise ValueError('Addon staging manifest must be an object')
    if value.get('version')!=1 or value.get('no_old_identity_receipts') is not True or value.get('no_pending_requests_copied') is not True:
        raise ValueError('Addon home staging manifest must exclude old process receipts and pending requests')
    rows=value.get('payloads')
    if not isinstance(rows,dict) or set(rows)!=set(PAYLOADS):
        raise ValueError('Addon home requires exactly four staged payload identities')
    for name,relative in PAYLOADS.items():
        row=rows[name]
        if not isinstance(row,dict):raise ValueError('Invalid staged payload: '+name)
        expected=(session/relative).resolve(strict=True)
        supplied=absolute(row.get('path','')).resolve(strict=True)
        digest=row.get('sha256');size=row.get('bytes')
        if (supplied!=expected or not inside(expected,session) or not inside(expected,state_root)
            or not expected.is_file() or type(size)is not int or size<=0
            or not re.fullmatch('[0-9a-f]{64}',str(digest)) or expected.stat().st_size!=size
            or sha256(expected)!=digest):
            raise ValueError('Exact staged payload path/SHA/size differs: '+name)
    if manifest.read_bytes()!=raw:raise ValueError('Addon staging manifest changed during validation')
    return home,{'path':str(manifest),'sha256':sha256(manifest)}


def _manifest_ownership(manifest):
    """Bind every creation field except the one later metadata publication."""
    path=Path(manifest['path']);raw=path.read_bytes()
    if hashlib.sha256(raw).hexdigest()!=manifest['sha256']:
        raise ValueError('Addon staging manifest changed before ownership capture')
    value=json.loads(raw.decode('utf-8-sig'))
    if not isinstance(value,dict):raise ValueError('Addon staging manifest must be an object')
    base={key:entry for key,entry in value.items()if key!='prepared_metadata'}
    stable=hashlib.sha256(json.dumps(base,sort_keys=True,separators=(',',':'),
        ensure_ascii=False,allow_nan=False).encode('utf-8')).hexdigest()
    return value,dict(schema='ProjectMandy.AddonHomeOwnership',version=1,
        creation_manifest_sha256=manifest['sha256'],stable_manifest_sha256=stable)


def _manifest_match(record,manifest):
    """Accept exact identity, or prove only prepared_metadata was published.

    Legacy receipts lack a stable fingerprint. Reconstruct only the two known
    JSON writers and their LF/Windows-CRLF serialization, removing precisely
    the later prepared_metadata field. Every remaining field must reproduce
    the original SHA; current payload path/size/content checks still run first.
    """
    stored=record.get('manifest')
    if not isinstance(stored,dict)or stored.get('path')!=manifest['path']or not re.fullmatch('[0-9a-f]{64}',str(stored.get('sha256'))):return None
    if stored==manifest:return 'exact-manifest'
    value,current=_manifest_ownership(manifest)
    if 'prepared_metadata'in value and not isinstance(value['prepared_metadata'],dict):return None
    ownership=record.get('ownership')
    if ownership is not None:
        expected=dict(current,creation_manifest_sha256=stored['sha256'])
        return 'stable-creation-manifest'if ownership==expected else None
    if not isinstance(value.get('prepared_metadata'),dict):return None
    base={key:entry for key,entry in value.items()if key!='prepared_metadata'}
    for ascii_only in (True,False):
        text=json.dumps(base,indent=2,ensure_ascii=ascii_only,allow_nan=False)+'\n'
        for newline in ('\n','\r\n'):
            digest=hashlib.sha256(text.replace('\n',newline).encode('utf-8')).hexdigest()
            if digest==stored['sha256']:return 'legacy-prepared-metadata-publication'
    return None


class WindowsJunctions:
    def exists(self,path):return os.path.lexists(path)
    def target(self,path):
        if os.name!='nt':raise ValueError('Automatic addon-home setup requires Windows junction support')
        info=path.lstat()
        if getattr(info,'st_reparse_tag',0)!=0xa0000003:
            raise ValueError('Existing game shvi entry is a real folder or a non-junction; preserve/rename that entry before enabling the portable addon')
        return path.resolve(strict=True)
    def rename(self,source,target):os.rename(source,target)
    def create(self,link,target):
        if os.name!='nt':raise ValueError('Automatic addon-home setup requires Windows')
        env=os.environ.copy();env.update(PROJECTMANDY_JUNCTION_LINK=str(link),PROJECTMANDY_JUNCTION_TARGET=str(target))
        command="$ErrorActionPreference='Stop'; New-Item -ItemType Junction -Path $env:PROJECTMANDY_JUNCTION_LINK -Target $env:PROJECTMANDY_JUNCTION_TARGET | Out-Null"
        result=subprocess.run([str(windows_powershell()),'-NoProfile','-NonInteractive','-Command',command],env=env,capture_output=True,text=True,timeout=15,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
        if result.returncode:raise ValueError('Cannot create addon junction; the game folder must be writable on an NTFS volume: '+result.stderr[-1024:])


def windows_powershell():
    """Use the Windows component, independent of PATH or installed PowerShell7."""
    import ctypes
    buffer=ctypes.create_unicode_buffer(32768)
    size=ctypes.windll.kernel32.GetSystemDirectoryW(buffer,len(buffer))
    if not 0<size<len(buffer):raise ValueError('Windows system directory is unavailable for addon setup')
    executable=Path(buffer.value)/'WindowsPowerShell/v1.0/powershell.exe'
    if not executable.is_file():raise ValueError('Windows PowerShell component is missing: '+str(executable))
    return executable


def recognized_previous_home(old,game,link):
    """Recognize a prior installation by its receipt and exact staged payloads.

    Moving between portable folders must not adopt arbitrary game folders. Only
    an existing ProjectMandy-created junction with its matching durable receipt
    is eligible. The old target remains untouched and its junction is backed up.
    """
    for root in list(old.parents)[:8]:
        receipts=root/'shvi-home-links'
        if not receipts.is_dir():continue
        for receipt in list(receipts.glob('*.json'))[:256]:
            try:
                if not 0<receipt.stat().st_size<=256*1024:continue
                record=json.loads(receipt.read_text(encoding='utf-8-sig'))
                if (record.get('schema')!='ProjectMandy.OwnedAddonHome' or record.get('version')!=1
                    or record.get('status')not in ('created','retargeted','reused')):continue
                if absolute(record.get('game',''))!=game or absolute(record.get('link',''))!=link:continue
                if absolute(record.get('target','')).resolve(strict=True)!=old:continue
                _,manifest=validate_home(old,root)
                basis=_manifest_match(record,manifest)
                if not basis:continue
                return {'root':str(root),'receipt':str(receipt),'receipt_sha256':sha256(receipt),'manifest_match':basis}
            except (OSError,ValueError,TypeError):continue
    return None


def ensure_home(game,home,state_root,*,allow_recognized_migration=False,_ops=None,_active_titles=None):
    """Reuse or stage game/shvi before launch; active titles always refuse.

    Existing real folders and outside-root junctions are never moved. Retargeting
    preserves the old junction ENTRY under a UUID name, never its target data.
    Creator failures preserve partial entries and restore the original entry.
    """
    ops=_ops or WindowsJunctions();alive=_active_titles or active_titles
    def idle():
        if alive():raise ValueError('A game is alive; addon-home setup cannot change or retarget its junction')
    idle()
    game=absolute(game).resolve(strict=True);root=absolute(state_root).resolve(strict=True)
    if not game.is_dir() or not root.is_dir() or inside(root,game) or inside(game,root):
        raise ValueError('Game and private state root must be separate existing directories')
    home,manifest=validate_home(home,root);link=game/'shvi'
    _,ownership=_manifest_ownership(manifest)
    job=uuid.uuid4().hex;receipt=root/'shvi-home-links'/(job+'.json')
    record={'schema':'ProjectMandy.OwnedAddonHome','version':1,'game':str(game),'link':str(link),
            'target':str(home),'manifest':manifest,'ownership':ownership,'receipt':str(receipt),'status':'validated'}
    old=None;backup=None
    if ops.exists(link):
        try:old=ops.target(link).resolve(strict=True)
        except (ValueError,OSError) as error:raise ValueError('Existing shvi entry was left untouched: '+str(error)) from error
        if not inside(old,root):
            previous=recognized_previous_home(old,game,link) if allow_recognized_migration else None
            if not previous:raise ValueError('Existing shvi junction belongs outside this state root; it was left untouched')
            record['recognized_previous_installation']=previous
        else:validate_home(old,root)
        if old==home:
            idle();record['status']='reused';write_json(receipt,record);return record
        backup=game/('shvi.projectmandy-backup-'+job)
        if backup.parent!=game or ops.exists(backup):raise ValueError('Unique addon-home backup entry is unavailable')
        record.update(previous_target=str(old),backup_entry=str(backup))
    # Persist intent before any game-folder mutation. This is not a game asset.
    write_json(receipt,record)
    moved=False;creating=False
    try:
        if backup:
            if ops.target(link).resolve(strict=True)!=old:raise ValueError('Existing addon-home junction changed before staging')
            idle();ops.rename(link,backup);moved=True
        idle();creating=True;ops.create(link,home)
        if not ops.exists(link) or ops.target(link).resolve(strict=True)!=home:
            raise ValueError('Created addon-home junction did not resolve to its qualified staging directory')
        record['status']='created' if old is None else 'retargeted'
        write_json(receipt,record);return record
    except Exception as error:
        record.update(status='creation_failed',error=str(error))
        try:
            idle()
            if creating and ops.exists(link):
                # A creator failure can race a foreign folder/link creation.
                # Only our exact target junction is eligible for preservation.
                if ops.target(link).resolve(strict=True)!=home:
                    raise ValueError('A foreign entry appeared during junction creation; it was left untouched')
                failed=game/('shvi.projectmandy-failed-'+job)
                if failed.parent!=game or ops.exists(failed):raise ValueError('Cannot preserve failed junction entry safely')
                ops.rename(link,failed);record['failed_entry']=str(failed)
            if moved:
                idle();ops.rename(backup,link);record['status']='rolled_back'
        except Exception as rollback:
            record.update(status='recovery_required',recovery_error=str(rollback))
        write_json(receipt,record)
        raise ValueError('Addon-home setup failed; existing entries were preserved. Review '+str(receipt)+': '+str(error)) from error
