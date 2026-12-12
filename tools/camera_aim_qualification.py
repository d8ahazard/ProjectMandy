"""Original read-only contracts for one explicit gameplay-camera aim request.

The combined cut has exactly two float cells. Original yaw normalization uses
PI/2PI and relative observations use atan/asinf radians. Matching instructions
prove ABI/units, not that every camera mode accepts a request. Actual final
rendered alignment must be observed before a reticle test is authorized.
Includes the bounded diagnostic wake input contract. No native invocation or gameplay data here.
"""
from sandbox_qualification import verify as _verify

SPANS=(
    ('PLAYER_PED_ID', 72369280, 0, 89, '3f4b40aa7b3023e88a90f2fc6ffbd9938c1cc293112089eee5747cb91d66fc00'),
    ('DOES_ENTITY_EXIST', 62944528, 2, 93, '11d6ca112b2f581fdc0c37358b0852fcc79eb6965c591f68fef85babd72b2667'),
    ('GET_ENTITY_MODEL', 62956640, 2, 90, '12eddbc40a752d6fdc46a7e24b29666ae437975821e959e2327709fbcdf6bf6c'),
    ('GET_ENTITY_COORDS', 62954752, 3, 113, 'b358b8b55be601aed057a9ff3fde7163feb9e1448658e991ae23393bbab8626a'),
    ('GET_FINAL_RENDERED_CAM_COORD', 63778576, 0, 89, '99520ec8dc3005d05b884eaa826a5d3c01760eeed610f31535e58e9c4d39dd04'),
    ('GET_FINAL_RENDERED_CAM_ROT', 63778960, 1, 94, '25cc05bcb137dae6969f487098d7d24b1561ac9647641111e4b2bc871ec63177'),
    ('GET_GAMEPLAY_CAM_RELATIVE_HEADING', 63774464, 0, 86, '8eb69b420473ac5add98cdd9ab494650edd965c6c04f8fcadfea88a3961de658'),
    ('GET_GAMEPLAY_CAM_RELATIVE_PITCH', 63774560, 0, 86, '7d78f938bcc6c6565519f5c7347e49fa3f74aa7317eecce8f40464b89f25b02c'),
    ('_CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH', 63766560, 2, 79, '66eb4deb878759e2bce0ca550e55fca58f6629d418e16694e5e73a40ba65a62f'),
    ('camera-aim-combined-forward', 63847856, None, 52, '782c3c63b4a576b32623406c433d49a2be82675570ca729b53afcf3e45141a31'),
    ('camera-aim-yaw-request', 69389856, None, 66, 'd24ac682bcbd455c536b30509c9f16d4f99d22b0eb2e5cab85a900b534587c5d'),
    ('camera-aim-yaw-radian-wrap', 69389936, None, 324, '00ce92b295710fbbcc2113aeaf6c0c2fc3fb22fcc7b909a7ab6039db59b1e787'),
    ('camera-aim-pitch-request', 69390272, None, 66, '6e8f8e5b6d3da2abed4634c1102150b7f71b3f68b1cfdafa5c21046440acb054'),
    ('camera-aim-pitch-radian-copy', 69390352, None, 178, '60388bba2083d3001784d2506f90ebf7e9718e5064d5ab47edae542b72ddfeee'),
    ('camera-aim-yaw-observation-forward', 63840368, None, 5, '4a17fdf00cc0d5da45e87ca009776874fb66210f78be00ac35b8ed0eaf6ab2b7'),
    ('camera-aim-pitch-observation-forward', 63840352, None, 5, '8e7b96202e4db28b8c76c717e8d1359ee279cfedb198916a4d1db65120c8ee95'),
    ('camera-aim-yaw-radian-observation', 69388304, None, 320, 'f6e98f9e72d4d0d890eb78e421c13c910593f8d0651054497c8a9ba301a22bf9'),
    ('camera-aim-pitch-radian-observation', 69388624, None, 625, 'b7c5920fa290a90ae2d5901a72d3c427267ed306065a48410b8f99e858a66a06'),
    ('camera-aim-radian-periods', 100429696, None, 8, 'a4025dcc1a0a0fee0d523f9e5b2d533ab37877cf6eee61215488bcfeaa91b1ed'),
    ('SET_CONTROL_VALUE_NEXT_FRAME',0x4bd5e70,3,90,'20a8bf6d9f1f0b7096eafa216aaffc7f4f3c50bd61558194075f92823f40c2d6'),
    ('animal-player-input',0x4be3840,None,128,'dea304f691a7182ff356e36b91fae7c09208b5ffa61dc56c91cd2ca1a06eb5e5'),
    ('GET_CONTROL_NORMAL',0x4bca980,2,94,'57eecbcab237a4a2d26101e4ae875f284a41012c6cfea9a4b1dd125f7a1f4168'),
    ('IS_GAMEPLAY_CAM_RENDERING',0x3cd4260,0,77,'712754efe4275273b7a6c255a224c6c61ddeaf4e05ceec1c0b6fe5b5f98d9a80'),
    ('camera-wake-control-read',10696032,None,108,'e9aea70bb366a384762c7a50bfc9c5c498ac1a35c47dd7c5e471c079b459309b'),
    ('camera-wake-control-context',10696144,None,30,'8d18e0aacb2e00494a856ed8cb13ce961953935e59b89e823c15a328c28a0a91'),
    ('camera-wake-input-write',68994080,None,134,'ed9dc492f4b2e88dec66911faa9c7090ad19d06a9d65e1ae7336ca590ac65b50'),
    ('camera-wake-input-sample',68971136,None,41,'925b616ef02cb535765ff7ee5c46faf293e3dab3cf3a0de018eb2c2720c6d462'),
    ('camera-wake-move-key',102306632,None,4,'71a39df5e465432ec2ce993976297174434c36fa644471286a6a83bd6da51efb'),
    ('camera-wake-move-observer',57499256,None,251,'ce436f6bf3c3490b3e72343d75834e62ca9fe603355f1712a975929ec723d70f'),
    ('IS_CINEMATIC_IDLE_CAM_RENDERING', 63782416, 0, 77, 'd63a5fd7045adb23a0803ddc3f5f10de16ab46b71409337b00cf3f7742d023af'),
    ('camera-wake-idle-state-read', 63837120, None, 7, 'f498964437a74da44e6767572c4491f5351915b517bdb04df0be1b9c6495f3d1'),
)

def verify(reader,title,table):
    return _verify(reader,title,table,SPANS)
