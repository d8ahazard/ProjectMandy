"""Original read-only driver/vehicle hop qualification. No native invocation.

The driver accessor selects the vehicle component's actual driver seat. It is
not a guessed seat index and never changes an occupant or task.
"""
from navigation_qualification import SPANS as NAVIGATION
from sandbox_qualification import SUPER_JUMP, PHYSICS_TARGETS, WORLD_TARGET, verify

DRIVER = (
    ('GET_DRIVER_OF_VEHICLE',0x4a82e70,2,105,'9eb45c52f1bd9921e4d2b7608c6a055396540f6ad3c3ead91b1cd2832ace14b2'),
    ('vehicle-driver-query',0x213cc40,None,105,'5d710d4a8bebd35a58b3f39480719d535bd60f6944af56d6e7bf55811fc91a68'),
    ('vehicle-driver-component',0x4eb3750,None,37,'e7793a53c87b2a52de5ab19fecf87e880b232536db555d55ce93643fa60d40cb'),
    ('vehicle-seat-component',0x4eb3780,None,101,'0c000b671cfddd6ec844ac804756950686e71e110e9ffdaa8a0513d8cff4aed6'),
    ('vehicle-driver-seat',0x4eb37f0,None,105,'a0413cd7b77a327ab469e006302e12a336c723a5a7efba734e53b1ef30ced66f'),
)
_USED = frozenset(('PLAYER_PED_ID','DOES_ENTITY_EXIST','GET_ENTITY_MODEL',
    'GET_VEHICLE_PED_IS_USING','IS_ENTITY_A_VEHICLE','IS_ENTITY_DEAD','_IS_ENTITY_FROZEN',
    'GET_ENTITY_COLLISION_DISABLED','IS_ENTITY_ATTACHED','NETWORK_GET_ENTITY_IS_NETWORKED',
    'HAS_COLLISION_LOADED_AROUND_ENTITY','IS_ENTITY_IN_AIR','GET_ENTITY_SPEED_VECTOR',
    'SET_ENTITY_VELOCITY','jump-air-state','jump-world-velocity-read',
    'entity-velocity-dispatch','physical-velocity-setter'))
# Getter-only collision access comes from COLLISION; no setter is qualified or used.
from sandbox_qualification import COLLISION

def _spans():
    found={}
    for row in NAVIGATION+SUPER_JUMP+PHYSICS_TARGETS+WORLD_TARGET+COLLISION:
        if row[0] in _USED:
            if row[0] in found and found[row[0]]!=row:raise ValueError('Conflicting vehicle-hop proof')
            found[row[0]]=row
    if set(found)!=_USED:raise ValueError('Vehicle-hop proof dependency is missing')
    return tuple(found.values())+DRIVER

SPANS=_spans()
