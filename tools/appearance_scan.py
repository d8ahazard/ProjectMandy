"""Bounded, read-only native function inspection. Reports stay outside Git."""
from pathlib import Path
import argparse,bisect,hashlib,json,mmap,struct

ROOT=Path(__file__).resolve().parents[1]

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('exe',type=Path)
    ap.add_argument('--out',type=Path,required=True)
    ap.add_argument('--rva',action='append',required=True,type=lambda x:int(x,0))
    ap.add_argument('--limit',type=int,default=8192)
    args=ap.parse_args()
    if not 1<=args.limit<=65536:raise SystemExit('Per-function bound must be 1..65536')
    out=args.out.resolve()
    if out==ROOT or ROOT in out.parents:raise SystemExit('Native reports must stay outside repository')
    out.mkdir(parents=True,exist_ok=False)
    from capstone import Cs,CS_ARCH_X86,CS_MODE_64
    from capstone.x86 import X86_OP_IMM,X86_OP_MEM,X86_REG_RIP
    with args.exe.open('rb')as file,mmap.mmap(file.fileno(),0,access=mmap.ACCESS_READ)as data:
        pe=struct.unpack_from('<I',data,0x3c)[0];opt=pe+24
        count=struct.unpack_from('<H',data,pe+6)[0];optbytes=struct.unpack_from('<H',data,pe+20)[0]
        assert data[pe:pe+4]==b'PE\0\0' and struct.unpack_from('<H',data,opt)[0]==0x20b
        base=struct.unpack_from('<Q',data,opt+24)[0]
        sections=[]
        for i in range(count):
            at=opt+optbytes+40*i;vs,va,rs,rp=struct.unpack_from('<IIII',data,at+8)
            sections.append(dict(name=data[at:at+8].split(b'\0')[0].decode(),rva=va,bytes=rs,offset=rp))
        def offset(rva):
            for s in sections:
                if s['rva']<=rva<s['rva']+s['bytes']:return s['offset']+rva-s['rva']
            raise ValueError(f'RVA not backed by file: {rva:x}')
        er,size=struct.unpack_from('<II',data,opt+112+3*8);at=offset(er)
        funcs=sorted(x for i in range(0,size,12)if (x:=struct.unpack_from('<III',data,at+i))[0]and x[1]>x[0])
        starts=[x[0]for x in funcs];md=Cs(CS_ARCH_X86,CS_MODE_64);md.detail=True
        rows=[]
        for target in args.rva:
            n=bisect.bisect_right(starts,target)-1
            bounds=funcs[n]if n>=0 and funcs[n][0]<=target<funcs[n][1]else None
            start,end=(bounds[:2]if bounds else(target,target+256))
            full_end=end;end=min(end,start+args.limit)
            block=data[offset(start):offset(start)+end-start]
            instructions=[];edges=[];rip=[]
            for ins in md.disasm(block,base+start):
                rva=ins.address-base
                instructions.append(dict(rva=hex(rva),size=ins.size,op=ins.mnemonic,args=ins.op_str))
                if ins.mnemonic in ('call','jmp')and ins.operands and ins.operands[0].type==X86_OP_IMM:
                    edges.append(dict(site=hex(rva),kind=ins.mnemonic,target=hex(ins.operands[0].imm-base)))
                for op in ins.operands:
                    if op.type==X86_OP_MEM and op.mem.base==X86_REG_RIP:
                        rip.append(dict(site=hex(rva),target=hex(rva+ins.size+op.mem.disp)))
                if bounds is None and ins.mnemonic in ('ret','jmp'):break
            rows.append(dict(target=hex(target),start=hex(start),end=hex(full_end),truncated=end!=full_end,
                inspected_bytes=len(block),sha256=hashlib.sha256(block).hexdigest(),edges=edges,rip=rip,instructions=instructions))
        result=dict(exe=str(args.exe.resolve()),exe_bytes=len(data),timestamp=struct.unpack_from('<I',data,pe+8)[0],
            full_exe_sha256=hashlib.sha256(data).hexdigest(),scope='Bounded static function inspection only; no live process, no semantic proof',rows=rows)
        (out/'report.private.json').write_text(json.dumps(result,indent=2)+'\n')
        for row in rows:
            (out/f"{row['target'][2:]}.private.asm").write_text('\n'.join(f"{i['rva']} {i['op']:8} {i['args']}"for i in row['instructions'])+'\n')
        print(json.dumps(dict(report=str(out/'report.private.json'),functions=[{k:v for k,v in r.items()if k not in ('instructions','rip')}for r in rows]),indent=2))

if __name__=='__main__':main()
