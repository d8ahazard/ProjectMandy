"""Original qualification for temporary candidate/current-player collision pairs.

The five-cell native doubles BOOLtrue to flag2. Original records store an ECS
UID with its generation, owner reason and refreshed byte. Consumer flag2 keeps
and clears refreshed records, removes unrefreshed records; flag0 is persistent
and must never be requested. No global collision/freeze flags are involved.
Matching code establishes the contract, not live transformation acceptance.
"""
from sandbox_qualification import verify as _verify

SPANS = (
    ('SET_ENTITY_NO_COLLISION_ENTITY', 0x3c14850, 5, 105, '8732d5179b2170c5f85a8dd4a7d3928fcc1817832386661401b0d92e5f425ae5'),
    ('candidate-pair-guid-forwarding', 0x3c262e0, None, 148, 'b9b755fe50fd7999dcdcb8d2ef6d00e5b3501513db95f2a215fc27963784a9df'),
    ('candidate-pair-temporary-flag-producer', 0x13b7360, None, 758, 'c4ab0e16a0ba52d2658b3eb6762379a7ed33491384c6bc91fe8ef6056e16489b'),
    ('candidate-pair-refresh-expiry-consumer', 0x55056b0, None, 769, 'b625db1c2ebd26c7f2c9ed51ac8e0c4ee4be946e74708c877c0b11a3631fd1cb'),
    ('candidate-pair-expiry-flag-dispatch', 0x675a0b8, None, 16, '4b8b5b2950251ac2e44be458010b011f4ac9525b414838c7961a36fe74ab0edb'),

)

def verify(reader, title, table):
    return _verify(reader, title, table, SPANS)
