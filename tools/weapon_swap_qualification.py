"""Original read-only carry-class proof for explicit single-weapon replacement.

No ownership, capacity or grant success is inferred from these definition rows.
All runtime rows remain private, process-bound qualification output.
"""
import struct
import appearance_live_probe as live

NATIVES={'GET_PED_WEAPON_GUID_AT_ATTACH_POINT':(0x4a853e0,5),'_REMOVE_WEAPON_FROM_PED_BY_GUID':(0x4a8d3d0,4)}
SPANS=[
 ('weapon-guid-wrapper',0x4a853e0,None,149,'b3161452076b7f48b5f50dc57041c8492ae184f3605daf175dfed78fdd47d681'),
 ('weapon-remove-wrapper',0x4a8d3d0,None,100,'deb0f2cf8319d9a66fecd9220a0f958177a4ad56af9db65c2a254a6fcce6f329'),
 ('weapon-guid-current-requested',0x1079670,None,143,'43a9c3c719eca3cc1d201e6bb7ba33c63b6b312d5a414e3548ba28ade8508dc0'),
 ('weapon-attach-bounds',0x5097680,None,36,'8f8cbb0858d51621f279cd98fb1abf3a38d9e5eee064825406b72db3312238ae'),
 ('weapon-remove-engine',0x4aa4f90,None,164,'1f9c08dce6bcc33014c3b2c0f8bef8ad3672db2ff3acc09d4571d36f3296d6ec'),
 ('weapon-remove-reason-policy',0x2ec0392,None,26,'1a38f6315efc34452edd9efb70aa34fd9de0e14f235b22ca58618e6bde695553'),
 ('weapon-remove-quantity-one',0x2ec0c50,None,179,'229f5a37a6f93d61c641fe70abc4edd59a85ce97e3681786c2e91a207d599109'),
 ('weapon-carry-class-policy',0x1614b50,None,460,'9d42180d367d76271c392717ed2112fda92105a7f192284ab10f6187638d730a'),
 ('weapon-class-one-exemption',0x1138050,None,75,'14a5bb06a988f2a87a8bf26482b833196b76071c406fa77a1daee5f65e97a62c'),
 ('weapon-definition-flag',0x50e1330,None,18,'826defd87d9804d604563093524c3deebddbb1c69b120c4c9e1fce31b29b3888'),
]

def rules(reader,title,expected_keys):
    observed=[]
    def rd(at,size):
        if not 0x10000<=at<0x800000000000 or at+size>=0x800000000000:raise live.Refusal('Weapon definition pointer unavailable')
        value=reader.read(at,size);observed.append((at,value));return value
    root=live.u64(rd(title+0xa922fc0,8));base=live.u64(rd(title+0xab83ec0,8))
    header=rd(root,40);count=live.u32(header,0x14);array=live.u64(header,0x18)
    if not 0<count<=4096:raise live.Refusal('Weapon carry registry exceeds bound')
    slots=rd(array,count*4);result=[];keys=set()
    for index in range(count):
        relative=live.u32(slots,index*4)
        if not relative:raise live.Refusal('Null weapon definition')
        definition=rd(base+relative,0x88);key=live.u32(definition,0x20);child=live.u64(definition,0x28)
        if not key or key in keys:raise live.Refusal('Invalid or duplicate weapon carry key')
        category=live.u64(rd(child+0x10,8));kind=live.u32(rd(category+0x30,4))
        if kind>4:raise live.Refusal('Unknown weapon carry class')
        keys.add(key);result.append(dict(key=f'0x{key:08X}',kind=kind,unrestricted=bool(live.u32(definition,0x84)&2)))
    if keys!=set(expected_keys):raise live.Refusal('Weapon carry catalogue differs from qualified registered keys')
    if any(reader.read(at,len(value))!=value for at,value in observed):raise live.Refusal('Weapon carry definitions changed')
    return result

def verify(reader,title,table,expected_keys,proof):
    for name,(rva,cells) in NATIVES.items():
        row=table.get('natives',{}).get(name,{})
        if int(row.get('rva','0'),0)!=rva or row.get('args')!=cells:raise live.Refusal('Weapon swap native ABI differs: '+name)
    spans=proof(reader,title,table,SPANS)
    return spans,rules(reader,title,expected_keys)
