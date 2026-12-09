"""Bounded read-only semantic qualification of original creation wrappers.

The root caller owns process/title/core identity. Expected native RVAs must come
from separately reviewed bindings and mapped-native guards, never from this scan.
No process is opened and no target function is invoked here.
"""
import hashlib
import struct

WRAPPERS={'ped':(0x18247,13),'object':(0x1be38,10)}
LENGTHS={131:3,7:4,8:4,47:6,139:8,145:2,2:2,368:4,116:3,490:3}
TASK_TYPES={'ped':(0x517,0x11c49c1c),'object':(0x5a3,0xb03d98fd)}
AGGREGATE_PREFIX=((2,0),(368,0x201),(116,0),(490,1))
DONOR_SHA='150164cad237c27723b14bcf272282d3985589c14b086a593386ab676783b6b0'


def qualify_wrapper(reader,program,kind,expected_native_rva):
    if kind not in WRAPPERS or type(expected_native_rva)is not int or not 0<expected_native_rva<=0xffffffff:
        raise ValueError('Creation kind and separately qualified native RVA are required')
    read=reader.read if hasattr(reader,'read')else reader
    header=read(program,0x150)
    u32=lambda raw,at=0:struct.unpack_from('<I',raw,at)[0]
    u64=lambda raw,at=0:struct.unpack_from('<Q',raw,at)[0]
    if (u32(header,0x10)!=0x48391b87 or struct.unpack_from('<H',header,0x18)[0]!=111
        or u32(header,0xf8)!=0x30528 or u32(header,0x2c)!=4028):
        raise ValueError('Creation program differs from the qualified wrapper family')
    code,types=u64(header,0xe8),u64(header,0x30)
    if not code or not types or hashlib.sha256(read(code+0x1395c,32)).hexdigest()!=DONOR_SHA:
        raise ValueError('Independent original wrapper fingerprint differs')
    offset,argc=WRAPPERS[kind];raw=read(code+offset,96);encoded=bool(header[0x111]&1)
    keys=(0x85,0x94,0xa7,0xb6,0xc1,0xd0,0xe3,0xf2);inverse=pow(0x65,-1,256)
    cursor=0;loaded=[];type_token=None;called=False;entered=False;returned=False;aggregate_at=0
    while cursor<len(raw):
        op=struct.unpack_from('<H',raw,cursor)[0];op=(op*0x3315)&0xffff if encoded else op
        size=LENGTHS.get(op)
        if not size or cursor+size>len(raw):raise ValueError('Unqualified instruction in creation wrapper at '+hex(cursor))
        operand=raw[cursor+2:cursor+size]
        if encoded:operand=bytes(((byte^keys[i])*inverse)&255 for i,byte in enumerate(operand))
        value=int.from_bytes(operand,'little');cursor+=size
        if op==131:
            if entered or value!=argc<<4:raise ValueError('Creation entry argument/local layout differs')
            entered=True
        elif op in (2,368,116,490):
            # Exact compiler lowering of caller cell0 plus the two-cell Vector3
            # aggregate at1. No arbitrary aliases, field offsets or reorderings.
            if not entered or loaded or type_token is not None or called or aggregate_at>=len(AGGREGATE_PREFIX) or (op,value)!=AGGREGATE_PREFIX[aggregate_at]:
                raise ValueError('Creation aggregate argument lowering differs')
            aggregate_at+=1
            if aggregate_at==len(AGGREGATE_PREFIX):loaded=[0,1,2]
        elif op in (7,8):
            if aggregate_at not in (0,len(AGGREGATE_PREFIX)):raise ValueError('Incomplete creation aggregate lowering')
            start,count=value&255,(value>>8)&255
            if not entered or type_token is not None or called or not count or (op==8 and count>4):raise ValueError('Creation argument loading differs')
            loaded.extend(range(start,start+count))
        elif op==47:
            if type_token is not None or called or loaded!=list(range(argc)):raise ValueError('Creation task type is not preceded by every complete caller cell')
            type_token=value
        elif op==139:
            if called or type_token is None or value&0xffffffff!=expected_native_rva or value>>32!=(argc+1)|(1<<8):
                raise ValueError('Creation wrapper native identity or argument/result count differs')
            called=True
        elif op==145:
            if not called:raise ValueError('Creation returns without its qualified call')
            returned=True;break
    if not returned or type_token is None or not 0<type_token<4028:raise ValueError('Creation wrapper did not return a bounded closed task type')
    task_type=types+type_token*136;metadata=read(task_type,0x78);base=u64(metadata,0x20)
    expected_token,expected_name=TASK_TYPES[kind]
    if (u32(metadata,0x18)!=expected_name or u32(metadata,0x1c)!=expected_token or type_token!=expected_token
        or u32(metadata,0x34)!=0x8000002f or u32(metadata,0x70)!=0x00030020 or not base):
        raise ValueError('Creation task is not the exact kind-specific entity-result task layout')
    base_metadata=read(base,0x20)
    if u32(base_metadata,0x18)!=0x478e07d0 or u32(base_metadata,0x1c)!=0x8000002e:
        raise ValueError('Creation task inheritance differs')
    if read(program,len(header))!=header or read(code+offset,len(raw))!=raw or read(task_type,len(metadata))!=metadata or read(base,len(base_metadata))!=base_metadata:
        raise ValueError('Creation wrapper/type metadata changed during qualification')
    return dict(wrapper_verified=True,task_result_verified=True,read_only=True,no_native_calls=True,
        program=0x48391b87,offset=offset,argument_cells=argc,native_rva=expected_native_rva,
        wrapper_sha256=hashlib.sha256(raw[:cursor]).hexdigest(),entity_task_type=str(task_type),
        task_type_name=expected_name,task_type_handle=expected_token,aggregate_arguments=aggregate_at==len(AGGREGATE_PREFIX))
