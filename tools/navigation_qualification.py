"""Read-only fingerprints for the measured waypoint/collision native ABI."""
import hashlib

OWNER_NATIVE_SPANS=(
    ('GET_ID_OF_THIS_THREAD',0x4468ff0,0,76,'b82d95ac1efabfddb53b71517b86f376830b5907c7d1bf93394d5a5e01017c11'),
    ('GET_HASH_OF_THIS_SCRIPT_NAME',0x445e0b0,0,76,'96586a596000e9f56f1ab98cb3b8445fa40729ef9947daba46440dc9cd9e4048'),
)
OWNER_INTERNAL_SPANS=(
    ('freeze-ped-setter',0x3c32630,443,'efd0a98d515e486d8f64b34388a62799108666e695eca46b0a431621890dc4bd'),
    ('freeze-owner-acquire',0x1a33b30,983,'23f9b40f951dc09b81fbdfc71704b745467bb42efdf6bbb3daa54deb4b57f795'),
    ('freeze-owner-release',0x1171240,64,'b7dd3dab04a7c47910b363bc05389486fded78c288d99de6a71721b8be1b1824'),
    ('freeze-current-owner',0x4f61e80,115,'94f2708f02f28e13f634e192a4d0012793f6957fe0b427737658ccc19b1c3b55'),
    ('freeze-owner-id',0x11712a0,26,'1e4dabf98dc399a65bf6479a6691b054849afa36c2c836ae5df030b7384864f1'),
)
OWNER_LOOKUP_SPANS=(
    ('freeze-owner-uid-map',0x4f61f30,221,'fcaa368c2d36508a0328a99b9dc56b04a19249107fd1f37b9c8a52c604e2c7f7'),
    ('freeze-owner-program-field',0x20f36c0,37,'bfcf32db79613a3449ae76bf0f672e0b760b3cbbbd87c0d6822e2b7290f3d910'),
)

def verify_owner(reader,title,table,native_spans=OWNER_NATIVE_SPANS,internal_spans=OWNER_INTERNAL_SPANS):
    names=verify(reader,title,table,native_spans)
    for name,rva,size,digest in internal_spans:
        raw=reader.read(title+rva,size)
        if hashlib.sha256(raw).hexdigest()!=digest or reader.read(title+rva,size)!=raw:
            raise ValueError('Freeze owner code differs or changed: '+name)
        names.append(name)
    return names

SPANS = (
    ('IS_WAYPOINT_ACTIVE',72093152,0,77,'b63b11979d36458563aafb195d64a443eeb23506d31bcdf8636645285f4107ad'),
    ('_GET_WAYPOINT_COORDS',72082496,0,89,'bd07d1729595bdb834da383b8ba3cb897800d0c22938530b119733d280d84e16'),
    ('PLAYER_PED_ID',72369280,0,89,'3f4b40aa7b3023e88a90f2fc6ffbd9938c1cc293112089eee5747cb91d66fc00'),
    ('GET_ENTITY_COORDS',62954752,3,113,'b358b8b55be601aed057a9ff3fde7163feb9e1448658e991ae23393bbab8626a'),
    ('GET_ENTITY_MODEL',62956640,2,90,'12eddbc40a752d6fdc46a7e24b29666ae437975821e959e2327709fbcdf6bf6c'),
    ('DOES_ENTITY_EXIST',62944528,2,93,'11d6ca112b2f581fdc0c37358b0852fcc79eb6965c591f68fef85babd72b2667'),
    ('SET_ENTITY_COORDS',62994272,9,151,'41fcb13c814e137792010cbbd036cdb432c8800bd0d1f5b7c3e73e105ac25ad1'),
    ('SET_FOCUS_POS_AND_VEL',71737888,4,97,'248645cc452880b4ed7d946cd2cad6ff21a7d75976fea697d761da4aa1acbfd8'),
    ('CLEAR_FOCUS',71681872,0,62,'267fc0c332518a129d9a89ae47438e5d25ca02bd0f1955575c46f5a25b7c735b'),
    ('REQUEST_COLLISION_AT_COORD',71736960,2,83,'3aec920f6388d9c50f16a5493e3a2f772d7e064354578a8b54c9629c4a08048d'),
    ('GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD',65558800,4,77,'6a47444bb6292395b4c640af016d08cb9381fe968b89d817b2d1eb16995c6acd'),
    ('FREEZE_ENTITY_POSITION',62949888,3,90,'015132ebc781f3b44b16338a7a035711cbe421339d8952211b2f913296267d00'),
    ('_IS_ENTITY_FROZEN',62971408,2,93,'aaf75441701d609e45326e7182f4cf6efeacbeed5185ee1ebdbfdecc36b44173'),
    ('HAS_COLLISION_LOADED_AROUND_ENTITY',62967392,2,93,'7f4e7d75221632cb133ce7821cfd19854227fa883f45867ef80a1962bd288108'),
)

def verify(reader,title,table,spans=SPANS):
    names=[]
    for name,rva,cells,size,digest in spans:
        binding=table.get('natives',{}).get(name,{})
        if int(binding.get('rva','0'),0)!=rva or binding.get('args')!=cells:
            raise ValueError('Waypoint native binding differs: '+name)
        original=reader.read(title+rva,size)
        if hashlib.sha256(original).hexdigest()!=digest or reader.read(title+rva,size)!=original:
            raise ValueError('Waypoint native code differs or changed: '+name)
        names.append(name)
    return names

# Original one-shot teleport cleanup/write chain; independently fingerprinted.
TELEPORT_INTERNAL_SPANS=(
    ('teleport-dispatch',96666400,1771,'5bc71f827aba31e97c16a82d50ff869b15580e9aeb9be12175b2354f91c0febf'),
    ('teleport-ped-dispatch',94106688,914,'b79131bde4bac8339bec72c94ae491f97ffae2fe74694b757e42865b3649afe4'),
    ('teleport-ped-virtual',30059840,65,'a06cfeda43558370059b4c28d48d87fadd45bbd4a6596e4bb8738f8434a4c70c'),
    ('teleport-ped-implementation',30059920,4149,'521485dae023adc9b5ddec579362599361ac9a35b3509bb25ad58d4eba378354'),
    ('teleport-task-cleanup',29981504,519,'3453ade032cda1f575f80765da1995a41982c2b0ce15a631eac63f14b0697fb6'),
    ('teleport-task-channels',33400592,104,'21c91e4ddc914498281e66c256627f19d96af7937b93ae4f2f5017949db7661b'),
    ('teleport-task-cleanup-all',6520096,225,'5e99e1dfae1531a6cdb1184618a9add303b7553e4df7bdf6e3ca4237bd484484'),
)

def verify_navigation(reader,title,table):
    names=verify(reader,title,table)
    for name,rva,size,digest in TELEPORT_INTERNAL_SPANS:
        raw=reader.read(title+rva,size)
        if hashlib.sha256(raw).hexdigest()!=digest or reader.read(title+rva,size)!=raw:
            raise ValueError('Teleport cleanup code differs or changed: '+name)
        names.append(name)
    return names
