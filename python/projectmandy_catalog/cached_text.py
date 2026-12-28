"""Bounded prelaunch text controls from already registered, typed text nodes.

No banks are loaded and no target code runs. Returned keys/text identify local
language resources; they do not supply ownership or item-application authority.
The caller must fingerprint the native TextStore accessors and process first.
"""
from __future__ import annotations
import struct

def _u32(data,at=0):return struct.unpack_from('<I',data,at)[0]
def _u64(data,at=0):return struct.unpack_from('<Q',data,at)[0]


def collect(reader,title,*,limit=64):
    if not 4<=limit<=128:raise ValueError('Text control bound must be4..128')
    source=getattr(reader,'read',reader);observed={};rows={};reads=0
    def read(at,size):
        nonlocal reads
        if type(at)is not int or not 0x10000<=at<0x800000000000 or not 0<size<=2<<20:
            raise ValueError('Cached text pointer/span exceeds bounds')
        ident=at,size
        if ident not in observed:
            reads+=1
            if reads>16384:raise ValueError('Cached text control read bound exceeded')
            raw=source(at,size)
            if len(raw)!=size:raise ValueError('Cached text control short read')
            observed[ident]=raw
        return observed[ident]
    header=read(title+0xab44480,0x60);banks=_u64(header);count=_u32(header,0x1c);capacity=_u32(header,0x18)
    if count>128 or capacity<count or capacity>65536:raise ValueError('Cached text bank bounds differ')
    if not count:return dict(schema='ProjectMandy.TextControls',version=1,read_only=True,controls=[])
    cached=read(_u64(header,0x20),count*8)
    pool=read(title+0xab44380,0x68);base=_u32(pool,8);slots=_u64(pool,0x38);stride=_u32(pool,0x40);cap=_u32(pool,0x44);bitmap=_u64(pool,0x60)
    if not 0<cap<=65536 or not 8<=stride<=4096:raise ValueError('Cached text pool is unavailable or unbounded')
    def layer_table(refs,layer):
        handle=_u32(refs,layer*8+4);index=(handle-base)&0x3fffff
        if ((~handle)&0x0fffffff)==0 or index>=cap:return None
        if not read(bitmap+index//8,1)[0]&(1<<(index&7)):return None
        resource=_u64(read(slots+index*stride,8))
        table=_u64(read(resource,8))if resource else 0
        if not table:return None
        meta=read(table,16);groups=_u32(meta);data=_u64(meta,8)
        if not groups or groups>32768 or groups&(groups-1):raise ValueError('Cached text map bounds differ')
        return groups,data
    def defines(table,key):
        groups,data=table;group=(key>>7)&(groups-1)
        for _ in range(min(groups,64)):
            block=read(data+group*272,272)
            if any(block[j]==key&127 and _u32(block,16+j*16)==key for j in range(16)):return True
            if 128 in block[:16]:return False
            group=(group+1)&(groups-1)
        return False
    # Sample every cached bank: the newest ones alone can all come from banks
    # outside the installed language families.
    per_bank=max(2,limit//count)
    for i in range(count-1,-1,-1):
        token=_u64(cached,i*8);bank_id=token>>32
        if not token&0xffffffff or bank_id>=4096:continue
        ptr=_u64(read(banks+bank_id*8,8))
        if not ptr:continue
        bank=read(ptr,16);layers=_u32(bank,4)
        if layers>64:raise ValueError('Cached text layers exceed bounds')
        refs=read(_u64(bank,8),layers*8)if layers else b''
        # Only the base layer carries installed bank text. Later layers add or
        # override strings, so a base key they also define is not a control.
        table=layer_table(refs,0)if layers else None
        if table is None:continue
        overrides=[t for t in (layer_table(refs,layer)for layer in range(1,layers))if t]
        groups,data=table;taken=len(rows)
        # This is a locale identity sample, not an item-name census.
        for group in range(min(groups,64)):
            block=read(data+group*272,272)
            for slot in range(16):
                at=16+slot*16;key=_u32(block,at)
                if block[slot]>=128 or block[slot]!=(key&127):continue
                node=_u64(block,at+8)
                if not node or any(defines(t,key)for t in overrides):continue
                raw=read(node,48);vtable=_u64(raw)
                if _u64(read(vtable,24),8)!=title+0x3756770:continue
                pointer=_u64(raw,8)
                if not pointer:continue
                text=bytearray()
                for off in range(0,512,16):
                    chunk=read(pointer+off,16)
                    if 0 in chunk:text.extend(chunk[:chunk.index(0)]);break
                    text.extend(chunk)
                else:continue
                value=text.decode('utf-8',errors='strict')
                if value and all(ord(c)>=32 or c in '\n\r\t'for c in value):
                    rows.setdefault(key,set()).add(value)
                if len(rows)>=limit or len(rows)-taken>=per_bank:break
            if len(rows)>=limit or len(rows)-taken>=per_bank:break
        if len(rows)>=limit:break
    for (at,size),raw in observed.items():
        if source(at,size)!=raw:raise ValueError('Cached text controls changed during preparation')
    return dict(schema='ProjectMandy.TextControls',version=1,read_only=True,no_native_calls=True,
        controls=[dict(key=f'0x{k:08x}',text=next(iter(v)))for k,v in sorted(rows.items())if len(v)==1],
        ambiguous_keys=sum(len(v)>1 for v in rows.values()))
