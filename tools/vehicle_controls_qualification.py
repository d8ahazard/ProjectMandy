"""Original read-only contracts for bounded current-driver vehicle actions.

Each action also requires vehicle_hop_qualification.SPANS. Native acceptance
does not establish repaired bodywork, clean paint or a visual handling result.
"""
from sandbox_qualification import verify

BOOST = (
    ('GET_ENTITY_FORWARD_VECTOR',0x3c09e60,2,105,'2c7c3f56406d24a5133ddb057d79c23b80405076c28107440ceaba286931c628'),
    ('vehicle-forward-vector',0x5dab210,None,68,'38f8432ac1a2c8dc0e07a38d48e17d1aaccc2c8ed06171b0407cead7d3eb1244'),
)
REPAIR = (
    ('SET_VEHICLE_FIXED',0x4a93300,2,83,'50654e8340d4d898bddddef87f397b623f8e5caf4fb9a2b7dc2590e5f2df2b64'),
    ('vehicle-repair-dispatch',0x4a9d780,None,59,'a5a97a8707c7c5506a0eeb4c168d20a5e0308cf80d4d53479d7d86303f1d45aa'),
    ('vehicle-repair-components',0x1d1b1c0,None,45,'e57cf4c6ae08f417f2650c521f757a6e17b6fa5c1c593eb1e54d58b3259e9755'),
    ('vehicle-repair-refresh',0x5b65960,None,150,'bf8d835a2afc0dd15a2d1e83abe1c8a1081814eff5bd7bfc59fe5bb577cbbb00'),
    ('GET_VEHICLE_ENGINE_HEALTH',0x4a865d0,2,102,'47d9d0734cde2fa172fed9ead67c28c76baf3a0bdc32a04c74f16e6c4b258823'),
    ('vehicle-engine-health',0x1733d60,None,44,'c38a462da0cbcaa29b73d2492168af584037555121fe5938685127fc8f668a1c'),
    ('vehicle-health-property',0x1733d90,None,137,'6b6a2ef97f7e636b8004f904e8c1a4f8146e8a17d46a0bce9e60a7b93bda5845'),
)
UPRIGHT = (
    ('SET_VEHICLE_ON_GROUND_PROPERLY',0x4a94020,5,112,'d6bdd492761b4e9cdc3359c4012cfb4e18632cc338b241cdae32d40453f80c71'),
    ('vehicle-ground-request',0xf26720,None,322,'3462fcca1e4ca0abd04f3fd82083c071065c6484bd24d224bd04060fcf9af291'),
    ('vehicle-ground-dispatch',0xf26870,None,73,'fada793285747b008a4104ee8f5a7d21c986341706e7d01c006c7868a0e62c04'),
    ('GET_ENTITY_UPRIGHT_VALUE',0x3c0aa40,2,102,'197b1fcec8fdbb51fb18b9939012cf26736982ad801de5e92daef8c0310370d1'),
    ('vehicle-up-axis',0x2084980,None,57,'f18fbbe081349ad43afd36081bd45502a430ff51ddcd9d15d96b9a9994076fe0'),
)
CLEAN = (
    ('SET_VEHICLE_DIRT_LEVEL',0x4a92aa0,3,88,'048d971ff6c478b56d79fbe11e69fb2901aa869b670a3cb1bec0da5eaec97af8'),
    ('vehicle-dirt-dispatch',0x5e8b700,None,134,'af4dd692e18781e89f02134a8b3d2fe9b574c629abb1affcc73147a12360cd46'),
    ('vehicle-dirt-setter',0x967b90,None,369,'b8f2a8487efe2292e85fdb3672a5895295a0bafa9cf81d9ffd0ccbcd01bf1ab3'),
)
