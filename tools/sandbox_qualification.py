"""Original read-only process qualification for sandbox native cell contracts.
Names/cell shapes corroborated against ScriptHook VI GPL3later bfb9a3e;
fingerprints independently computed from the supported original installation.
A verified wrapper is not live camera/physics acceptance or entity ownership.
"""
import hashlib

# No-offset dispatcher omits the height-addition bit; keep-task motion
# stays separate from one-shot navigation cleanup. Complete original bodies.
MOTION = (
    ('SET_ENTITY_COORDS_NO_OFFSET', 62994128, 8, 136, 'db656a8f0a3f892ecae094a43c0bb176f524a85a3c686c58bc6bc9acbe5cdbe5'),
    ('no-offset-forward', 92744800, None, 75, '0fe3aa98f998f6e5275a559573c4a805ee7f87e317f73fa6a0ce06635c5a9b31'),
    ('no-offset-dispatch', 28787776, None, 657, '269f7a88df381bade617b70c7d71a957c46da3f52e714af2793ac9399b7b335d'),
    ('no-offset-ped-dispatch', 94106688, None, 914, 'b79131bde4bac8339bec72c94ae491f97ffae2fe74694b757e42865b3649afe4'),
    ('no-offset-ped-virtual', 30059840, None, 65, 'a06cfeda43558370059b4c28d48d87fadd45bbd4a6596e4bb8738f8434a4c70c'),
    ('no-offset-ped-implementation', 30059920, None, 4149, '521485dae023adc9b5ddec579362599361ac9a35b3509bb25ad58d4eba378354'),
    ('no-offset-entity-write', 86696272, None, 663, 'c4f1b8061f348e551ff28c6238f96f46f4cfc5c39f8196c0453b355f38bd3e85'),
)

COLLISION = (
    ('GET_ENTITY_COLLISION_DISABLED',0x3c09ca0,2,93,'8140b10738b2b97c7e431caea1f0f964e511c6223c97297192c960a6a1d0f7b2'),
    ('SET_ENTITY_COLLISION',0x3c134d0,5,106,'3cecff3f7a8aa25427dbc844fec71f483360b5cf9ee78771ce0380958fd7912e'),
    ('collision-owner-ped',0x3c27ba0,None,166,'227b280df8f0136644b96b673e7d723a9e1507a71cde41d2487f0a3cd358f252'),
    ('collision-physical-body',0x20833e0,None,352,'95e816f9772d3daebbc362c311dd7b470b1f515fef78f736e472906fd143e86c'),
)

CAMERA = (
    ('CREATE_CAMERA',0x3ccfe80,2,88,'bbc537a57652e78aa481453caf2dd94b3037a5112c619a6583adad5137a22223'),
    ('DESTROY_CAM',0x3cd00e0,2,79,'8a76b1cf6739fb26be5f2bfde3c419a1426406c7b536b679f920a15f59c38321'),
    ('DOES_CAM_EXIST',0x3cd0250,1,82,'fe1836b15e4fa547e7dc54db06e03631495bbb9c4cdb23f9dff2ef2030549b16'),
    ('GET_CAM_COORD',0x3cd0b80,1,94,'165df7d439a5011c844da17da1c6dca0af3273a1c6337af40d6d89b11c169f8e'),
    ('GET_CAM_ROT',0x3cd0ca0,2,98,'2eddb3760a85c3f0428da0440d9ce77512c21e5386bac4d45d295c00bcc2f110'),
    ('GET_CAM_FOV',0x3cd0c40,1,91,'7706902ff8bffa0f23afb6ee691cc64e748a4d70a9038b6ce0a07f81247040a1'),
    ('IS_CAM_RENDERING',0x3cd3ba0,1,82,'a156d061c8fd557dc9b17b14d7e33f3591f8620a393f3824a23d8647bd6e88fe'),
    ('IS_GAMEPLAY_CAM_RENDERING',0x3cd4260,0,77,'712754efe4275273b7a6c255a224c6c61ddeaf4e05ceec1c0b6fe5b5f98d9a80'),
    ('SET_CAM_ACTIVE',0x3cd64a0,2,79,'ba112f7a58b4a0137a8b7872f576a5aebb052f1e037b5ad8aa7cefdcb599031e'),
    ('SET_CAM_COORD',0x3cd6540,4,94,'e5fa51e4477da0b9607b966d3b66af0567d125a002300da2b9bc18cfb4805e5c'),
    ('SET_CAM_ROT',0x3cd67e0,5,98,'4efe04bf4a217806c8af4c8dba09327318baafa7aae1271295519710bba079b8'),
    ('SET_CAM_FOV',0x3cd6640,2,77,'c4bd48e8c36135128290f0ad2ee86aed333314fe963b3e089420add938b059cd'),
    ('RENDER_SCRIPT_CAMS',0x3cd5ee0,6,113,'334bd2ad99de8572cdf01d3b344afc7665aebdf0871a0fbc2cdcf2591597dd0a'),
)

TARGET = (
    ('GET_PLAYER_INDEX',0x4501320,0,73,'dcdcaa5bd5d3b00ac5845c7c055671c1ae6380b0b8bbabb253ce70e87e305ab3'),
    ('GET_PLAYER_TARGET_ENTITY',0x45014d0,2,86,'53e028bc5c3a0494534f95ad6a0075f8480b738c55571491a2fe8096d8344e7a'),
    ('IS_ENTITY_AN_OBJECT',0x3c0d940,2,93,'845d4036b8b4c16569632a9d4095f41da724b53d5a700b28a9897e95c96606d5'),
    ('IS_ENTITY_A_VEHICLE',0x3c0d8e0,2,93,'75e6233d91b450a3a07ddbc59bf71703eb23996c14a8982c921fda1eef2136fb'),
)

# Exact final-rendered getters share the current rendered camera snapshot.
# Gameplay-camera values can diverge during idle/cinematic/scripted views.
RENDERED_VIEW = (
    ('GET_FINAL_RENDERED_CAM_COORD',0x3cd2f10,0,89,'99520ec8dc3005d05b884eaa826a5d3c01760eeed610f31535e58e9c4d39dd04'),
    ('GET_FINAL_RENDERED_CAM_ROT',0x3cd3090,1,94,'25cc05bcb137dae6969f487098d7d24b1561ac9647641111e4b2bc871ec63177'),
    ('GET_FINAL_RENDERED_CAM_FOV',0x3cd2fd0,0,86,'bbfc9c03ad7ec4bcf807bccd9d135c0bf3405a81ae66cefed0fe7942e293ffe4'),
)

# Original asynchronous ray lifecycle: status1 pending; status2 consumes the
# handle and writes aligned Vector16/Entity16 outputs. No cancellation native.
CAMERA_RAY = (
    ('START_SHAPE_TEST_LOS_PROBE',0x44631e0,8,134,'64a30334f9c5b6fe311bb0163b10eb39b8600dcb7537a2a95ece422c2e1c9bc2'),
    ('GET_SHAPE_TEST_RESULT',0x445f390,6,111,'4d4c4dced63a57cdf2c59b4e1bc23b532b089ecd4f198205449bc2e65e8bab7f'),
    ('camera-ray-start',0x56c3330,None,457,'8d4e12d8e04fd1f3970d90b2230a4e31d9bff86d2305f8bc16cad8116497fb84'),
    ('camera-ray-result',0x1aba1a0,None,254,'5e75c24e5a5b5e3f57930b8422d88b7110e3046fb926f7955aa9d2b2ce139c0e'),
    ('camera-ray-poll',0x1aba2a0,None,116,'71f08ddd9a35784b21e2279e9b1405664f3a96a3a110253a0709bf32dccdc85e'),
    ('camera-ray-handle',0x1aba320,None,52,'6419a93cb257248033776c0b1c2a25ed7e4a5b6720cca182a535cf314cefb1bf'),
    ('camera-ray-submit',0x4a9130,None,485,'5fd26e5ec60bcf444f60f26e91c7039d3bb2b55dff4284f53885a74a56492f6e'),
) + RENDERED_VIEW

# A type-specific coordinate dispatch is not proof every world object is movable.
# Static, attached, and incomplete collision entities are rejected before leasing.
PHYSICS_TARGETS = (
    ('IS_ENTITY_AN_OBJECT',0x3c0d940,2,93,'845d4036b8b4c16569632a9d4095f41da724b53d5a700b28a9897e95c96606d5'),
    ('IS_ENTITY_A_VEHICLE',0x3c0d8e0,2,93,'75e6233d91b450a3a07ddbc59bf71703eb23996c14a8982c921fda1eef2136fb'),
    ('IS_ENTITY_STATIC',0x3c0e4c0,2,118,'1e83be38d7a0cf958303b6e64d9d01eea3e46085c23a30b9320e85ca0c4ae853'),
    ('IS_ENTITY_ATTACHED',0x3c0dc90,2,93,'df00b9ac82719c4dd213eba60e1e3f6e701778d491013974e718f5761e905393'),
    ('IS_ENTITY_WAITING_FOR_WORLD_COLLISION',0x3c0e830,2,93,'c172fc126f642d3b1324d180c138669e9b798fc9addca03b56d5e75ce87fd002'),
    ('target-static-state',0x3c2c0c0,None,256,'91465311859de4e38aaf4086f20d367978d93a2e588f47543bf748c0932d9784'),
    ('target-attachment-state',0x5daaca0,None,63,'9cfcd809335eae3e6f7756fe03eea3beb6dd1a0afbd001d6f949f75b0045252c'),
    ('target-collision-streaming',0x5daac60,None,55,'5e4dc6c55a0a94cf6f15ad82bf83ddead95034a7bc62244e966f0d8739fd891d'),
    ('no-offset-object-implementation',0x1e18b50,None,1556,'a0eaac8cded637763c015c0e9fbaa4c7c8bca36736ab746591fa4864fc103849'),
    ('no-offset-vehicle-implementation',0x1a5c740,None,845,'e37c47888efa73804ea2adf0747384a94d6635a52b56348e4cf182e9dbdec3c5'),
)

VELOCITY = (
    ('SET_ENTITY_VELOCITY',0x3c14f10,4,97,'0ae53da1c88e7ff6fbac167a7135d52c8d29d170ff2f2d57606381c17f39f9e5'),
    ('entity-velocity-dispatch',0x5daa7e0,None,89,'aa7b90f86811f6bc65bb5c96d005867e7f5b6439ab24d09999ecba7c98f4908c'),
    ('physical-velocity-setter',0x1e3b80,None,86,'ddf3c996cb3f46b5cba3b38297e90a87f2dee817e0e77ed797b929c72e73f7d3'),
)

# Complete original wrapper spans, independently read from the installed title.
# These allow an explicit temporary manipulation lease, never network control
# acquisition or a transfer of mission/spawn ownership.
WORLD_TARGET = (
    ('IS_ENTITY_A_PED',0x3c0d880,2,93,'89ab6ecd108e9d2b030c8ba3f343e71a7dbcacd943351e07d6f4707b2443dc3d'),
    ('IS_PED_A_PLAYER',0x4bcfb50,2,93,'8c2252b335d19231fda42acc83c4f97931466c9c4cc4986db52ab4a041edf464'),
    ('NETWORK_GET_ENTITY_IS_NETWORKED',0x4c14a70,2,73,'d8ef535c0db4846b7180af11e275885ec92bff2750c40432eacad7c8e0cfa305'),
    ('IS_ENTITY_A_MISSION_ENTITY',0x3c0d820,2,93,'cb7d75a40cae2c5683869f72288dcc9a9c716c7c239db5168abceaf432aaa7ce'),
    ('GET_VEHICLE_PED_IS_USING',0x4bf5050,3,139,'cfbc008d44f0b8f6931c4823793ef3231cf466fa957c96ba238680ff0c800a11'),
)

# Optional flight lean. Both vector wrappers use two entity cells and the
# same rotation order. The compose/decompose functions take radians.
FLIGHT_FRAME = (
    ('GET_FRAME_COUNT',0x3e85700,0,52,'01703ae7736d9bc93bb7d6948af0cecdb8ab6d8ebc24af0f8f0e1baadd9a59bf'),
    ('flight-frame-counter',0x3eb1ef0,None,7,'8266a9a225cf8122f25fadcae1acc77fcd61daf0f589b77500ab56aedfed08c3'),
)

FLIGHT_POSE = (
    ('SET_IK_TARGET',0x4bd7220,11,154,'cd33f6695c91f59260fb035f032f775cf5bb49cd9ca561a19d79ae834b077c3a'),
    ('flight-hand-target',0x4be2a80,None,720,'3827a800a8b29b4aac9145283534e0fb641b543def81c7c734713a180d30c4f7'),
    ('SET_ENTITY_ROTATION',0x3c14d00,6,109,'3e042faf6c8d897e5519f668886f550c0cb82981169422c08d3c9e1e662d1f7a'),
    ('GET_ENTITY_ROTATION',0x3c0a7b0,3,109,'879cc185f8101aae494971dd0558faf1f24747950e313f13d2a04b897e86053e'),
    ('flight-rotation-write',0x3c25b40,None,896,'f71bf5e885fcb1b3574fa66c1fe6ab115159a70ccfe1a7be073436d37d088106'),
    ('flight-rotation-read',0x1b4f080,None,68,'50a79d04d5c33b775918b2e80722b78542ca8bfab6dcc56bea95adc6d91d8056'),
    ('flight-angle-read',0x1b4f0d0,None,95,'bde3c291337a549404782a1a48f8bebe6b356facd15aaec62c7acfd158c7d6ea'),
    ('flight-angle-decompose',0x1b4f1d0,None,3626,'0e2b40a9d4d7e97fa1f3bf6b70bbbf03be69139e1d2f15757d8ec7d7d38f9ff6'),
    ('flight-angle-compose',0x1b3aea0,None,2493,'328d2904e3519fe9647261084b2035f2b260d91ecd2b39941e38835facf9d8d6'),
)

# One real on-foot jump transition plus world velocity. Native state and setter
# wrappers are independently qualified; this does not establish live jump feel.
SUPER_JUMP = (
    ('IS_ENTITY_IN_AIR',0x3c0ded0,2,93,'27dbdccd57044a776601fe2f68331b4f5119e7fd8002843e43fa1bc7d10c9a1b'),
    ('IS_PED_JUMPING',0x4bd0ea0,2,118,'36cf506eabb7af857a07fc4c83b6c18d77809592016d279e8417dbb35cfd859d'),
    ('IS_PED_FALLING',0x4bd0500,2,118,'0642d2e9f724e9bc67f1bb9722c754adea5f6f1043a4a6a95244e44c77f8dc34'),
    ('GET_ENTITY_SPEED_VECTOR',0x3c0a880,3,113,'d19e426a68fc6c5882b137bfa797392dc7e2089ff13761d8bc456894bbb68508'),
    ('IS_ENTITY_DEAD',0x3c0ddb0,2,93,'58fe16b32d694592be65049c5abd33a2be5bb2a1a58fdf211f429f451f201f51'),
    ('IS_PED_RAGDOLL',0x4bd1410,2,93,'af36575acdc41d9c9e42a1d1c1564e24635cb1496dbb0005f07a4a9c460ee725'),
    ('GET_VEHICLE_PED_IS_USING',0x4bf5050,3,139,'cfbc008d44f0b8f6931c4823793ef3231cf466fa957c96ba238680ff0c800a11'),
    ('_IS_ENTITY_FROZEN',0x3c0de10,2,93,'aaf75441701d609e45326e7182f4cf6efeacbeed5185ee1ebdbfdecc36b44173'),
    ('jump-air-state',0x2084190,None,348,'8e74da595699dee556cc329443a83561dd99f673921e5dd5656b9becdf9e288b'),
    ('jump-task-state',0x4be7660,None,59,'f5067c1acdc782ded8abe1875555b67bb703cd03d9339f0e2e6e8e8f9b643931'),
    ('jump-task-predicate',0x501fbb0,None,16,'9ba37c7b659a83c307b7ea7e4fb55d153906f9647c1c7caf995b2711472de428'),
    ('jump-falling-state',0x2144e40,None,45,'8c864a2f3fe16d6375f78038b72a66a5d7d3c79b6e9de63694237e7846e2108b'),
    ('jump-world-velocity-read',0x2084af0,None,182,'cbdbad844e86f8a1bae3eaef5f83587d494016509ba1563a1f164c2a74a9ff9d'),
) + VELOCITY

def verify(reader,title,table,spans,*,tls_sites=None,evidence=None):
    names=[]
    for name,rva,cells,size,digest in spans:
        if cells is not None:
            binding=table.get("natives",{}).get(name,{})
            if int(binding.get("rva","0"),0)!=rva or binding.get("args")!=cells:
                raise ValueError("Sandbox binding differs: "+name)
        original=reader.read(title+rva,size)
        canonical=original
        if hashlib.sha256(canonical).hexdigest()!=digest and tls_sites and name in tls_sites:
            from player_transform_qualification import loader_tls_site
            for offset,register in tls_sites[name]:
                canonical,proof=loader_tls_site(reader,title,canonical,rva=rva,offset=offset,register=register)
                if evidence is not None:evidence.append(dict(span=name,**proof))
        if hashlib.sha256(canonical).hexdigest()!=digest or reader.read(title+rva,size)!=original:
            raise ValueError("Sandbox native differs or changed: "+name)
        names.append(name)
    return names
