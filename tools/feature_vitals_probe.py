"""Mirror the six measured native vital getters with read-only process access.

Pool numbers deliberately remain unlabelled until a controlled armor application
correlates them. Raw values are never written and no native is invoked.
"""
import argparse,hashlib,json,re,struct
from pathlib import Path
import appearance_live_probe as live
from qualify_trainer import verify_owned_identity

def inspect(reader,title,player_global):
    if hashlib.sha256(reader.read(title+0x4db7b80,256)).hexdigest()!='1628a5d6559109f31fcb9cb16ca9a8e9f946070b830047448f963e935d0504cc':raise live.Refusal('Vital component accessor fingerprint differs')
    ped_word=reader.read(player_global,8);ped=live.u64(ped_word);handle_word=reader.read(ped+0x9c,4);handle=live.u32(handle_word)
    if handle&0x3e0000!=0x60000:raise live.Refusal('Expected active player ped ECS class')
    descriptor=title+0xabbf3b0+((handle>>17)&31)*0x238;header=reader.read(descriptor,0x50);stride=live.u32(header,0x14);slot=header[0x4d];indices=live.u64(header,0x20);pools=live.u64(header,0x30)
    if not 0<stride<=256 or slot==255 or slot>=stride:raise live.Refusal('No bounded vital component slot')
    at=indices+((handle&0x1ffff)*stride+slot)*2;index_word=reader.read(at,2);index=struct.unpack('<H',index_word)[0]
    if index==65535:raise live.Refusal('Current player has no vital component')
    storage_word=reader.read(pools+slot*16,16);storage,record_stride=struct.unpack('<QQ',storage_word)
    if not 0x28<=record_stride<=0x10000:raise live.Refusal('Vital component storage stride exceeds bound')
    component=storage+index*record_stride;data_word=reader.read(component+0x20,8);data=live.u64(data_word);values=reader.read(data+0x188,6*24);rows=[]
    for i in range(6):
        current,maximum=struct.unpack_from('<ff',values,i*24);definition=live.u64(values,i*24+16)
        row=dict(index=i,definition_present=bool(definition),current=current if definition else -1.0,maximum=maximum if definition else -1.0,raw_current=current,raw_maximum=maximum)
        if definition:
            metadata=reader.read(definition,8);row.update(definition=hex(definition),definition_key=f'0x{live.u32(metadata):08X}',definition_part=live.u32(metadata,4))
        rows.append(row)
    checks=[(player_global,ped_word),(ped+0x9c,handle_word),(descriptor,header),(at,index_word),(pools+slot*16,storage_word),(component+0x20,data_word),(data+0x188,values)]
    if any(reader.read(address,len(before))!=before for address,before in checks):raise live.Refusal('Active player/vital storage changed during capture')
    return dict(ped=hex(ped),ecs_handle=hex(handle),component=hex(component),data=hex(data),pools=rows,armor_index=None,armor_mapping_verified=False)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--state',type=Path,required=True);p.add_argument('--qualification',type=Path,required=True);p.add_argument('--out',type=Path,required=True);args=p.parse_args()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents:raise live.Refusal('Private output required')
    state=json.loads(args.state.read_text(encoding='utf-8-sig'));q=json.loads(args.qualification.read_text(encoding='utf-8-sig'))
    if not q.get('qualified') or q.get('pid')!=state['pid'] or int(q.get('creation_filetime',0))!=int(state['identity']['created']) or q.get('title_sha256')!=live.TITLE_SHA256:raise live.Refusal('Fresh process-bound feature qualification required')
    verify_owned_identity(state);log=(args.state.parent/'shvi/shvi.log').read_text(errors='replace')
    if len(log)>8<<20:raise live.Refusal('Log bound exceeded')
    globals_found=set(int(value,16) for value in re.findall(r'player ped global ([0-9A-Fa-f]+)',log))
    if len(globals_found)!=1:raise live.Refusal('Unique owned-run player global required')
    process=live.Process(state)
    try:
        result=inspect(live.BudgetReader(process.read,1<<20,256),int(q['title_base']),globals_found.pop());verify_owned_identity(state);result.update(pid=state['pid'],creation_filetime=str(state['identity']['created']),read_only=True,no_native_calls=True)
        args.out.write_text(json.dumps(result,indent=2,allow_nan=False)+'\n',encoding='utf-8');print(json.dumps(dict(report=str(args.out),pools=result['pools'],armor_mapping_verified=False)))
    finally:process.close()

if __name__=='__main__':main()
