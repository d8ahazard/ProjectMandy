"""Original read-only proof of the installed normal NPC detach operation.

A matching body proves call shape, not that an engine seat/attachment will detach.
No ownership, deletion or reattachment authority is conferred.
"""
from physics_impulse_qualification import verify_spans
SPANS=(
 ('DETACH_ENTITY',0x3c071e0,4,98,'cd7293c4c99c71834f3447041fded2e9a5550811882068f18c517e54c1b0e156'),
 ('ped-detach-forward',0x3c351a0,None,288,'7fb74086bf2a81b6dd270eb7d176a310825e2665d10ce27359ff355484882290'),
 ('ped-detach-operation-thunk',0x31ebd0,None,5,'45fe922bb2b4187f1a06e80e6f269ffc3ed3c76804a20edbe4d81fa731ec3d6b'),
 ('ped-detach-operation',0x300bd10,None,3724,'bbb68d51a9c9284e4c4df8232f82af0f260da37801dd42834be4b69939b41c88'),
 ('ped-detach-preclear-thunk',0x4f1b5f0,None,8,'e562bb5a6d9279b2a7c71fd003b8e888e64cdf99a0f765044ac1d1553d8f6322'),
 ('ped-detach-preclear',0x90ca0,None,127,'16201bb58e6a7e410949515b4c80a590af5348a5efd6e2632d6ae27e56866855'),
 ('ped-detach-attachment-gate',0x4dd11b0,None,33,'a2b1b8eeecd845a0877079d5db84125f11419813b564ad07a7608061dad0d4da'),
 ('ped-detach-ped-gate',0xadf0e0,None,37,'92187f906373300001fbd5c9195408ee9bff2f1ccd13de6fa1275224029832ff'),
 ('IS_ENTITY_ATTACHED',0x3c0dc90,2,93,'df00b9ac82719c4dd213eba60e1e3f6e701778d491013974e718f5761e905393'),
 ('target-attachment-state',0x5daaca0,None,63,'9cfcd809335eae3e6f7756fe03eea3beb6dd1a0afbd001d6f949f75b0045252c'),
 ('GET_VEHICLE_PED_IS_USING',0x4bf5050,3,139,'cfbc008d44f0b8f6931c4823793ef3231cf466fa957c96ba238680ff0c800a11'),
)
def verify(reader,title,table):
    return verify_spans(reader,title,table,SPANS)

# Exact sites verified against original functions and the loader TLS bank.
TLS_SITES={'ped-detach-operation': ((228, 1), (255, 0), (458, 0), (903, 1), (1145, 8), (1887, 2))}
