"""Original read-only proof of exact wake/world impulse call contracts.

Caller retains exact process, title and core identity qualification. This proves
translation/call shape, never observable motion or automatic NPC ragdoll.
"""
import hashlib

SPANS = (
 ('ACTIVATE_PHYSICS',0x44fbb70,2,83,'08cdf1cf4f7db77a2856d9cf0977161e4245c8d2b08c0a2bb192ca8c263431c7'),
 ('APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS',0x3c057c0,9,133,'d4a682df8314f5571303cb16065098ee764d52195c3881b43d37a59b1ca0b9ff'),
 ('DOES_ENTITY_HAVE_PHYSICS',0x3c075f0,2,93,'a40939c4f6777d94a409bb093ac27de34eac469f779595a7cc28c708b7b30b00'),
 ('physics-body-presence',0x3c34fd0,None,58,'7917471a71acbefafeeb249e93fdc9d5c0a9f18a35d1cd0c767f9d5f1b4d6a36'),
 ('physics-wake-forward',0x5e54090,None,96,'bc6b3306154ffd5cf9a7fc20e8b4e562aa3caf64dc5a7375f5bd7ad275001ae5'),
 ('physics-wake-body',0x15a7a10,None,36,'d8e055fbe80f2d5f435a8b2b252ba6acde22b40d5bafebdaa17c5cdceabcfe5a'),
 ('physics-wake-instance',0x15a7a40,None,15,'9c48c0b4308743f1dcd9642b78ea3edd4684158af1d124bf29cda9dbe1a45406'),
 ('physics-center-forward',0x3c37270,None,119,'bf1c8b13009863983a00dbab11dab7286d0e9416681dd6bd33925d602be0a5de'),
 ('physics-center-dispatch',0x3c2b200,None,475,'fc154d16c77c8e21199797a1ef1acd8ab0ab56888e625d799e5508d0f1ab32b6'),
 ('physics-center-types',0x675a120,None,24,'1d407841d2759f9687ccfeaabaaf9df74c0be6e19024820f99ef6f029d742f53'),
 ('physics-linear-impulse-forward',0x59dbb80,None,58,'fd2fe94223f87763c2a24b2af26b43e32204bfcf0d4905faa3b4961194f0935b'),
 ('physics-linear-impulse-body',0x196df30,None,376,'678054f4d9582b899a2a7e1b7a57efa5c8657c80556778d8397b595cb51103b9'),
)

def verify(reader,title,table):
    return verify_spans(reader,title,table,SPANS)

def verify_spans(reader,title,table,spans):
    proven=[]
    for name,rva,cells,size,digest in spans:
        if cells is not None:
            binding=table.get('natives',{}).get(name,{})
            value=binding.get('rva',0)
            value=int(value,0) if isinstance(value,str) else value
            if value!=rva or binding.get('args')!=cells:
                raise ValueError('Physics impulse binding differs: '+name)
        body=reader.read(title+rva,size)
        if len(body)!=size or hashlib.sha256(body).hexdigest()!=digest:
            raise ValueError('Physics impulse body differs: '+name)
        if reader.read(title+rva,size)!=body:
            raise ValueError('Physics impulse body changed: '+name)
        proven.append(name)
    return proven
