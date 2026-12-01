"""Explicit menu action: load a staged save in a new isolated session."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid
from pm_runtime import PRIVATE, REPO, identity, inventory, private_path, read_json, sha256, stop_owned, write_json

def prepare(state, snapshot_data, input_save, edit_dir):
    snapshot_data, input_save, edit_dir = map(lambda p:Path(p).resolve(),(snapshot_data,input_save,edit_dir))
    manifest = read_json(edit_dir/'edit-manifest.json')
    if sha256(edit_dir/'container/0') != manifest['output_sha256']:
        raise ValueError('Staged edit no longer matches its frozen source/manifest')
    # Follow staged edit ancestry so multiple menu changes compose rather than
    # silently discarding the previous field edit.
    link = manifest
    for _ in range(64):
        original = Path(link['input']).resolve()
        if sha256(original) != link['input_sha256']:
            raise ValueError('A staged edit source changed')
        if original == input_save:
            break
        if PRIVATE.resolve() not in original.parents or original.parent.name != 'container':
            raise ValueError('Edit ancestry does not reach the selected frozen checkpoint')
        parent = read_json(original.parent.parent/'edit-manifest.json')
        if parent['output_sha256'] != link['input_sha256']:
            raise ValueError('Edit ancestry hash mismatch')
        link = parent
    else:
        raise ValueError('Edit chain exceeds 64 staged changes; capture a new checkpoint')
    source_container = input_save.parents[1]
    relative = source_container.relative_to(snapshot_data)
    # All outputs are a fresh private tree. Copy only the selected story slot,
    # keeping original profiles/settings without allowing another autosave to win.
    target = private_path(PRIVATE/'staged-checkpoints'/uuid.uuid4().hex)
    data = target/'data'
    data.mkdir(parents=True,exist_ok=False)
    for item in snapshot_data.rglob('*'):
        if item.is_symlink():raise ValueError('Links are not accepted')
        if not item.is_file():continue
        rel = item.relative_to(snapshot_data)
        containers = [part for part in rel.parts if part.startswith('SARC') and '~' in part]
        if containers:continue
        dst = data/rel
        dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(item,dst)
    destination = data/relative/'v1'
    destination.mkdir(parents=True)
    for name in ('0','1','manifest'):
        shutil.copy2(edit_dir/'container'/name,destination/name)
    receipt = {'data':str(data),'files':[dict(path=p,**v) for p,v in inventory(data).items()],
               'runtime_qualified':False,'source_edit':str(edit_dir),'warning':'Staged experiment; actual fresh-process reload must be observed'}
    write_json(target/'receipt.json',receipt)
    profile = read_json(state['profile_path'])
    profile.update(seed_data=str(data),seed_receipt=str(target/'receipt.json'),seed_receipt_sha256=sha256(target/'receipt.json'),
                   seed_runtime_verified=False,policy='Fresh copy of user-selected experimental edited checkpoint; originals preserved')
    write_json(target/'profile.json',profile)
    return target/'profile.json'

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('state','snapshot-data','input-save','edit-dir'):parser.add_argument('--'+name,required=True)
    parser.add_argument('--prepare-only',action='store_true')
    args=parser.parse_args()
    state=read_json(args.state)
    profile=prepare(state,args.snapshot_data,args.input_save,args.edit_dir)
    if args.prepare_only:
        print(profile)
        return
    stop_owned(state)
    time.sleep(1)
    command=[sys.executable,str(REPO/'tools/project_mandy.py'),'launch','--profile',str(profile),'--appearance',state['appearance'],'--diagnostics']
    if state.get('experimental'):command.append('--experimental')
    result=subprocess.run(command)
    raise SystemExit(result.returncode)

if __name__=='__main__':main()
