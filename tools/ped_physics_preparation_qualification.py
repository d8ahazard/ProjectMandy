"""Original exact task call/timer/readback guards; no gameplay calls.

Includes the normal/permanent mode, actor-state transition and timer-gated
completion path. This does not prove a selected NPC will accept the task or
recover by a fixed wall-clock deadline. Wait for actual
IS_PED_RAGDOLL, never infer it from a void task native return.
"""
from physics_impulse_qualification import verify as _verify
import physics_impulse_qualification as _base
SPANS=(
 ('TASK_KNOCKED_OUT',0x44c7010,4,94,'468e755d81daeb4c04fc869ac4d85336fe83afb5baddee56f532016ca822acc4'),
 ('npc-knockout-task',0x44e3090,None,452,'76651e5609414f3901592566a73084d6a5c92dad3055828c600d295c828599a2'),
 ('npc-knockout-duration-adjust',0x46952f0,None,35,'bafbd49bd4223b349945b58edc053db4b70752c24b41007a1ff9525ea8fae9ca'),
 ('npc-knockout-timer-read',0x46952c0,None,12,'865b1a9ed8d5cd0c5f267e21b485ce89af02b90a5b0044732eb204f503ec3357'),
 ('npc-knockout-timer-write',0x4668ce0,None,12,'262f6140df60aa9d12d13054256f3842d82f81dbe81b2e79ee6abe0deff81b1f'),
 ('npc-knockout-seconds-conversion',0x46952d0,None,18,'b41268c560e1efabd1af57f96bc5fbfcebfa783db49b98f7938568586a5ec7b8'),
 ('npc-knockout-constructor',0x1bf2860,None,644,'fd905385e6a4e2f2373f4a876952f8cc2048c1ec01e94904bc8231a97214e275'),
 ('npc-knockout-mode-write',0x4695350,None,46,'dadc5bc77b0c8d4a8887d6f51150cf2e5c4441ac95f6195e656b00d47de1cc15'),
 ('npc-knockout-actor-state-read',0x263e90,None,62,'08a4b63f45361c82a618ca4411e20ad270cac87c929d7f9d96c97b8a4c4dd5ca'),
 ('npc-knockout-actor-state-write',0x1c2b9a0,None,117,'e61426f29ceda4cd893e9cfd2da4fd7866a141e7e0b11cd086c079e76f66a0fa'),
 ('npc-knockout-completion',0x18c7790,None,1063,'4fa418f0227bf9a5ae067c346e3c0508e47ea284f8c96e767eb4b0acee528328'),
 ('npc-knockout-completion-conditions',0x18c7be0,None,173,'d02a7ebfb86c90484c16dc54c6e89001753f37492144f49e60a3d43c2544aaa5'),
 ('npc-knockout-timer-remaining',0x3bb5b10,None,187,'f006e21bf0c2e63fc90bad1f143f044e89aaec57a9055ed4457c0287dd909c33'),
 ('npc-knockout-timer-expired',0x3bb5c60,None,19,'cf5150042121b38e57b80cbba623debf2738bc30dd4aee33afc53a17e9eba404'),
 ('IS_PED_RAGDOLL',0x4bd1410,2,93,'af36575acdc41d9c9e42a1d1c1564e24635cb1496dbb0005f07a4a9c460ee725'),
 ('npc-ragdoll-state-read',0x2144a90,None,82,'4850de917ff1a52df082503360558d237c80e414d95ff9518dfd4b09e2bead2c'),
)

def verify(reader,title,table):
    # Explicit spans argument avoids mutating shared module state while other
    # independent feature qualifiers can run concurrently.
    return _base.verify_spans(reader,title,table,SPANS)

# Exact sites verified against original functions and the loader TLS bank.
TLS_SITES={'npc-knockout-constructor': ((185, 8),)}
