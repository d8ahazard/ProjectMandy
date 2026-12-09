"""Original process-bound proof of explicit existing-body prop activation.
This verifies contracts, not a successful static-to-dynamic transition. Callers
must additionally retain qualified local-target/entity identity contracts.
"""
from physics_impulse_qualification import SPANS as IMPULSE_SPANS, verify_spans
from sandbox_qualification import COLLISION, PHYSICS_TARGETS

DYNAMIC = (
    ('SET_ENTITY_DYNAMIC',0x3c138e0,3,90,'4862da0d753c99a165b82fac734d800a280f3eeb66cf9b4d16d9bc345e75a586'),
    ('prop-dynamic-dispatch',0x3c278b0,None,159,'158bc5f62abbf146081bcf75c0c58a51d97a1946b68a2c7d402a4288ec3f6f13'),
    ('prop-dynamic-instance-forward',0x5dfaf0,None,15,'bbe76fd1bce5a3fe7d58edd7dafcafe0c1b7921029676dca3fffc5119d5ac204'),
    ('prop-dynamic-instance-flags',0x5dfb00,None,19,'a8a05cb8ef21f9507fe3775d385487f5cb35dcc77d6a1bceff123f2019597ecd'),
    ('prop-wake-counter',0x8490d0,None,7,'92eb3b367d6ee91190fb0a8be2e0959e6ee590dca281c332dfc805ffe6f846d2'),
    ('prop-wake-alternate-forward',0x53f8770,None,8,'2754ffa31774a33fa3435241686ac9478179202cabdb49440bd748a1fecade67'),
    ('prop-wake-alternate-body',0x736230,None,5373,'b75c9eded2e24d53ad851a041f5bf67fd7dc1713f5624005346e5a4c03095020'),
    ('prop-collision-disabled-state',0x2085050,None,57,'880c51d6b26db7610245cfced828889f877281eb56669d59766fddc00bcab8f3'),
 )
SPANS = DYNAMIC + COLLISION + PHYSICS_TARGETS + tuple(s for s in IMPULSE_SPANS if s[0] in {
    'ACTIVATE_PHYSICS','DOES_ENTITY_HAVE_PHYSICS','physics-body-presence',
    'physics-wake-forward','physics-wake-body','physics-wake-instance'})

def verify(reader,title,table):
    return verify_spans(reader,title,table,SPANS)

# Exact sites verified against original functions and the loader TLS bank.
TLS_SITES={'prop-wake-alternate-body': ((43, 0), (97, 1), (127, 0), (203, 1), (289, 0), (372, 0), (409, 0), (439, 0), (511, 0), (553, 1), (604, 1), (678, 0), (1037, 0), (1062, 0), (1418, 1), (1583, 1), (1618, 0), (1682, 1), (1724, 1), (1776, 1), (1795, 1), (1841, 0), (1921, 0), (2028, 0), (2096, 0), (2138, 1), (2189, 1), (2268, 0), (2416, 0), (2484, 0), (2526, 1), (2582, 1), (2680, 0), (2862, 1), (2897, 1), (2940, 0), (2965, 0), (3006, 0), (3025, 0), (3053, 0), (3078, 0), (3342, 0), (3414, 0), (3455, 1), (3514, 1), (3591, 0), (3716, 1), (3751, 1), (3794, 0), (3819, 0), (3860, 0), (3879, 0), (3907, 0), (3932, 0), (4278, 0), (4303, 0), (4372, 0), (4446, 0), (4492, 1), (4552, 1), (4649, 0), (4743, 1), (4778, 0), (4822, 0), (4847, 0), (4917, 0), (4942, 0), (4999, 0), (5043, 0), (5087, 0), (5131, 0), (5175, 0), (5226, 0), (5285, 0), (5329, 0))}
