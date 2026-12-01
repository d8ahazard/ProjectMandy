"""Read-only fingerprints for the measured waypoint/collision native ABI."""
import hashlib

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
