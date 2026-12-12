"""Original read-only free-seat ABI guards; live entry remains unqualified.

Specific seats are -1(driver), then0..14. The setter rechecks occupancy.
Zero passenger capacity is ambiguous with an absent component: refuse it.
The network getter is constantfalse in this supported story image; require
independent host local-session qualification, never infer online authority.
"""
import hashlib
from player_transform_qualification import loader_tls_site

SPANS=(
    ('IS_PED_HUMAN',0x4bd0a10,2,93,'4b2baae674c63d54d742c89c251aa65cd495324895cb9f73e0d00357160601ae'),
    ('seat-player-human-query',0x2144d20,None,67,'6f12e12284c4207baef8eb51bcb623c5b27431436f6d82eb07e6f2f72cea5a38'),
    ('seat-player-species-predicate',0x4ead9e0,None,33,'2a2f016449a201ae3ee706ea8b98cde65aa47bd534019f3bfbe671f07e293927'),
    ('PLAYER_PED_ID', 72369280, 0, 89, '3f4b40aa7b3023e88a90f2fc6ffbd9938c1cc293112089eee5747cb91d66fc00'),
    ('DOES_ENTITY_EXIST', 62944528, 2, 93, '11d6ca112b2f581fdc0c37358b0852fcc79eb6965c591f68fef85babd72b2667'),
    ('GET_ENTITY_MODEL', 62956640, 2, 90, '12eddbc40a752d6fdc46a7e24b29666ae437975821e959e2327709fbcdf6bf6c'),
    ('IS_ENTITY_A_VEHICLE', 62970080, 2, 93, '75e6233d91b450a3a07ddbc59bf71703eb23996c14a8982c921fda1eef2136fb'),
    ('IS_ENTITY_DEAD', 62971312, 2, 93, '58fe16b32d694592be65049c5abd33a2be5bb2a1a58fdf211f429f451f201f51'),
    ('NETWORK_GET_ENTITY_IS_NETWORKED', 79776368, 2, 73, 'd8ef535c0db4846b7180af11e275885ec92bff2750c40432eacad7c8e0cfa305'),
    ('GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS', 78136176, 2, 92, '9bc9703b630bec1e6669add091e0c70fe107fcdcaabf396fcd750627523a269c'),
    ('IS_VEHICLE_SEAT_FREE', 78161696, 3, 96, 'dc822890335ef37638d8a6a0e6fcaca2f605d47d906b4943c8aa8ddf59d00a82'),
    ('GET_PED_IN_VEHICLE_SEAT', 78139664, 3, 109, 'b7ae36b84d61eba70849e49ea93d31ac34519c5fac21c7ef921b503323eabc26'),
    ('SET_PED_INTO_VEHICLE', 79662752, 5, 130, '71bcb7c575f976eb0d6568fc2196577b05965c55938d6c17aeb4cbb6e246a110'),
    ('GET_VEHICLE_PED_IS_USING', 79646800, 3, 139, 'cfbc008d44f0b8f6931c4823793ef3231cf466fa957c96ba238680ff0c800a11'),
    ('vehicle-seat-free-query', 99138384, None, 181, '52ffab5b4ac53e39e1030c34443bb0699df7d72c97f466b82650eb1e8f3a0a26'),
    ('vehicle-seat-occupant-query', 78309632, None, 143, '8f3f62ee4c987d01fd97dfc81546dc2bbe3353d2d72b67e5346b08f06936e15d'),
    ('vehicle-seat-count', 34850976, None, 85, 'f1289efdd90e160af1ecece953bd41dd015e3fd943e4bdcde822e8c90e38e4da'),
    ('vehicle-seat-entry-forward', 79704080, None, 31, 'e6a00f85ca966fbebc47a3b775c3eca5e5393d062bfd228bd35c8a456ad20994'),
    ('vehicle-seat-entry-guard', 79704112, None, 534, '42184937c7a0f50b4f9f9027e224aae6741beec1519440353989cd1bab1f9de2'),
    ('vehicle-seat-component', 82524032, None, 101, '0c000b671cfddd6ec844ac804756950686e71e110e9ffdaa8a0513d8cff4aed6'),
    ('vehicle-seat-occupant', 81486736, None, 103, '038fa69afafdb51083372100ddaf5106f2cdd914a36eb5d4cfbc4e0bfe47f949'),
    ('vehicle-seat-type-valid', 85909168, None, 69, '04279168aed27dbc5e348d7c60bc91398a75ce6ad36d4720e3bc5d7df5affbe1'),
    ('vehicle-seat-layout-count', 81486464, None, 30, '911f43227014c962e4a2f7026a20231993b324e10ea6c0aacaf0a7a224cebdbc'),
)

def verify(reader,title,table,*,evidence=None):
    verified=[]
    for name,rva,cells,size,digest in SPANS:
        if cells is not None:
            binding=table.get('natives',{}).get(name,{})
            actual=binding.get('rva',0);actual=int(actual,0) if isinstance(actual,str) else int(actual)
            if actual!=rva or binding.get('args')!=cells:raise ValueError('Vehicle-seat binding differs: '+name)
        raw=reader.read(title+rva,size)
        if len(raw)!=size:raise ValueError('Vehicle-seat span truncated: '+name)
        canonical=raw
        if hashlib.sha256(raw).hexdigest()!=digest and name=='vehicle-seat-entry-guard':
            canonical,proof=loader_tls_site(reader,title,raw,rva=rva,offset=0xc5,register=2)
            if evidence is not None:evidence.append(dict(span=name,**proof))
        if hashlib.sha256(canonical).hexdigest()!=digest:raise ValueError('Vehicle-seat body differs: '+name)
        if reader.read(title+rva,size)!=raw:raise ValueError('Vehicle-seat body changed: '+name)
        verified.append(name)
    return verified
