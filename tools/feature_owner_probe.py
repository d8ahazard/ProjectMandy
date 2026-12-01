"""Read-only diagnostic of the actual VM thread owner used by feature calls.

Pinning runs after the VM restores its caller, so its logged owner must never be
substituted for this thread's own owner. No owner context is changed here.
"""
from __future__ import annotations
import argparse,json,re
from pathlib import Path
import appearance_live_probe as live
from qualify_trainer import verify_owned_identity

def inspect(reader,title,thread):
    observed=[]
    def read(at,size):
        raw=reader.read(at,size);observed.append((at,raw));return raw
    owner=live.u64(read(thread+8,8))
    identity=read(owner+0x344,16);identifier=live.u32(identity,4)
    if not identifier:raise live.Refusal('VM thread has no registered owner identifier')
    header=read(title+0x98c1840,16);count=live.u32(header);pointer=live.u64(header,8)
    if not count or count>65536:raise live.Refusal('Unbounded owner registry')
    slots=read(pointer,count*16);matches=[]
    for index in range(count):
        if live.u32(slots,index*16)==identifier:matches.append(live.u64(slots,index*16+8))
    if matches!=[owner]:raise live.Refusal('Thread owner is absent, ambiguous or changed in the engine registry')
    vtable=live.u64(read(owner,8));method=live.u64(read(vtable+0x58,8));rva=method-title
    # Independently measured methods used by 4F61E80; never call a virtual here.
    allowed=None
    if rva==0x4810 and read(method,3) in (bytes((0x31,0xc0,0xc3)),bytes((0x33,0xc0,0xc3))):allowed=False
    elif rva==0x4870 and read(method,3)==bytes((0xb0,1,0xc3)):allowed=True
    linked=live.u64(read(owner+0x378,8))
    instance_thread=live.u64(read(owner+0x388,8))
    if any(reader.read(at,len(raw))!=raw for at,raw in observed):raise live.Refusal('Owner/thread fields changed during inspection')
    return dict(thread=hex(thread),owner_address=hex(owner),owner_id=identifier,
        state=identity[0],may_create_method_rva=hex(rva),may_create=allowed,
        captured_owner_if_known=identifier if allowed and identity[0]!=7 else 0 if allowed is False or identity[0]==7 else None,
        linked_context=hex(linked),thread_matches_owner_slot=instance_thread==thread,
        read_only=True,no_native_calls=True,no_owner_changes=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--state',type=Path,required=True);parser.add_argument('--out',type=Path,required=True);args=parser.parse_args()
    private=Path('D:/XValkyrie-cache/ProjectMandy').resolve()
    if private not in args.out.resolve().parents:raise live.Refusal('Private diagnostic output required')
    state=json.loads(args.state.read_text(encoding='utf-8-sig'));home=args.state.parent/'shvi'
    receipt=json.loads((home/'feature_qualification.json').read_text(encoding='utf-8-sig'))
    if (not receipt.get('qualified') or receipt.get('pid')!=state['pid'] or int(receipt.get('creation_filetime',0))!=int(state['identity']['created']) or receipt.get('title_sha256')!=live.TITLE_SHA256):raise live.Refusal('Fresh process-bound feature receipt required')
    log=(home/'shvi.log').read_text(errors='replace')
    if len(log)>8<<20:raise live.Refusal('Owned log exceeds bound')
    entries=re.findall(r'script_function_call program 0x48391B87 .*?offset 0x([0-9A-Fa-f]+) argc (\d+) retc 1 on thread ([0-9A-Fa-f]+)',log)
    threads={int(thread,16) for _,_,thread in entries}
    if not threads or len(threads)>64:raise live.Refusal('No bounded logged VM thread set')
    verify_owned_identity(state);process=live.Process(state)
    try:
        reader=live.BudgetReader(process.read,4<<20,8192);rows=[]
        for thread in sorted(threads):
            try:row=inspect(reader,int(receipt['title_base']),thread)
            except live.Refusal as error:row=dict(thread=hex(thread),refusal=str(error))
            row['logged_calls']=[dict(entry=hex(int(offset,16)),args=int(argc)) for offset,argc,value in entries if int(value,16)==thread];rows.append(row)
        verify_owned_identity(state);args.out.parent.mkdir(parents=True,exist_ok=True);args.out.write_text(json.dumps(dict(pid=state['pid'],creation_filetime=str(state['identity']['created']),rows=rows,read_only=True),indent=2)+'\n')
        print(json.dumps(dict(report=str(args.out),threads=len(rows))))
    finally:process.close()

if __name__=='__main__':main()
