"""Read-only bounded native recipe cache diagnostics; private outputs only."""
import argparse,json,struct
from pathlib import Path
import appearance_live_probe as live

def snapshot(reader,base):
    ca,pa=base+0x7895a20,base+0x7895a28
    ch,ph=reader.read(ca,4),reader.read(pa,8);count,data=live.u32(ch),live.u64(ph)
    if not count or count>8192 or count&(count-1):raise live.Refusal('Unsupported recipe cache group count')
    groups=reader.read(data,count*272);pointers=[]
    for group in range(count):
        row=groups[group*272:(group+1)*272]
        for slot in range(16):
            if row[slot]<0x80:
                pointer=live.u64(row,24+slot*16)
                if pointer and pointer not in pointers:pointers.append(pointer)
    if len(pointers)>8192:raise live.Refusal('Cache entry count bound exceeded')
    recipes=[]
    for pointer in pointers:
        desc=reader.read(pointer+0x3e0,12);key,state,flags=struct.unpack('<III',desc)
        if flags&15!=2:continue
        head=reader.read(pointer+0x188,16);cap,n,source=struct.unpack('<IIQ',head)
        if n>128 or n>cap or cap>4096:continue
        sourcebytes=reader.read(source,n*24) if n else b''
        definitions=reader.read(pointer+0x270,16);dcap,dcount,parts=struct.unpack('<IIQ',definitions)
        if dcount>dcap or dcap>4096:raise live.Refusal('Unbounded definition header')
        item={'resource':hex(pointer),'pipeline_bytes_460_46f':reader.read(pointer+0x460,16).hex(),'operation_header_350_38f':reader.read(pointer+0x350,64).hex(),'request_prefix_00_3f':reader.read(pointer,64).hex(),'descriptor':{'key':hex(key),'state':hex(state),'flags':hex(flags)},'status_bytes_38_3f':reader.read(pointer+0x38,8).hex(),'sources':[],'definition_capacity':dcap,'definition_count':dcount,'definitions':[]}
        for i in range(n):
            k,a,b,c,context=struct.unpack_from('<IIIII',sourcebytes,i*24)
            item['sources'].append({'key':hex(k),'state':hex(a),'selected_state':hex(b),'category':hex(c),'context':hex(context),'tail':sourcebytes[i*24+20:i*24+24].hex()})
        if dcount<=128:
            db=reader.read(parts,dcount*128) if dcount else b''
            for i in range(dcount):
                at=i*128;item['definitions'].append({'key':hex(live.u32(db,at+0x50)),'state':hex(live.u32(db,at+0x3c)),'category':hex(live.u32(db,at+0x54)),'ref10':hex(live.u64(db,at+0x10)),'ref18':hex(live.u64(db,at+0x18))})
        if reader.read(pointer+0x188,16)!=head or (n and reader.read(source,n*24)!=sourcebytes) or reader.read(pointer+0x270,16)!=definitions or reader.read(pointer+0x3e0,12)!=desc:raise live.Refusal('Recipe changed during snapshot')
        recipes.append(item)
    if reader.read(ca,4)!=ch or reader.read(pa,8)!=ph or reader.read(data,count*272)!=groups:raise live.Refusal('Recipe cache changed during snapshot')
    return {'cache_groups':count,'cache_entries':len(pointers),'recipes':recipes}

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--state',type=Path,required=True);ap.add_argument('--out',type=Path,required=True);args=ap.parse_args()
    if Path('D:/XValkyrie-cache/ProjectMandy').resolve() not in args.out.resolve().parents:raise SystemExit('Private output required')
    state=json.loads(args.state.read_text(encoding='utf-8-sig'));receipt=json.loads((args.state.parent/'shvi/appearance_qualification.json').read_text())
    if receipt.get('qualified') is not True or receipt.get('pid')!=state['pid'] or str(receipt.get('creation_filetime'))!=str(state['identity']['created']):raise SystemExit('Fresh linked-program qualification required')
    process=live.Process(state)
    try:
        reader=live.BudgetReader(process.read,12<<20,40000);size,tails=live.profile(Path('D:/GTA6/game_scarlett_master.exe'));base=live.find_title(reader,process,args.state,size,tails)
        result=snapshot(reader,base);process.verify();result.update(status='snapshot',read_only=True,pid=state['pid'],identity=state['identity'],title_base=hex(base),title_sha256=live.TITLE_SHA256,bytes_read=reader.bytes_read)
    finally:process.close()
    args.out.parent.mkdir(parents=True,exist_ok=True)
    with args.out.open('x') as f:json.dump(result,f,indent=2)
    print(json.dumps({'report':str(args.out),'recipes':[{**r['descriptor'],'source_count':len(r['sources']),'definition_count':r['definition_count'],'status_bytes':r['status_bytes_38_3f']} for r in result['recipes']]}))
if __name__=='__main__':main()
