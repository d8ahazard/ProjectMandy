"""Original process-bound story-stat contracts (criminal profile, relationship,
training levels). Natives and fields follow Kerosene (MIT); see NOTICE.txt.
Span hashes cover the native handlers plus the title code that reads each
data field, so a moved field refuses qualification. No game data is stored."""
from sandbox_qualification import verify
CRIMINAL = (
    ('_0xDBC5FD94E329B1B7',0x4502060,1,91,'3d16cd9b81acab70e817e23877dba9c0b950a71569db5c07103da2b3a0ade1c9'),
    ('_0x4FA3A918D3A62600',0x4508d50,2,77,'60648fbbcdba5d0b4e8a57e7c2a21c08f875e1d46cad905096e6083bf0c6fa82'),
    ('_0x6FD083FFCF8D1155',0x4502000,1,81,'372a46aab042596c64689d3aac00a2ff9e020d7ac181c83d533e7be217f84d9e'),
    ('_0x8E7E5529D775CC9F',0x4501fa0,1,81,'987c80071d6d110c0272f47d928ad6dba73a9874db677f1863b1d0b646c74193'),
    ('_0xB99BA0E3611EFFBB',0x4508c60,2,75,'3b3b3f96160e9f2f1358d49b8a3fbf6c25d58b09840fbe0d623ee028846aaed2'),
)
# The setter reads the object pointer at image+0x0A94B7A8, its +0x190/+0x191
# block bytes and +0x18C/+0x188 range; the grade setter writes +0x194.
RELATIONSHIP = (
    ('_0x90E741FD01D39097',0x45018b0,0,86,'19a027a639666a5b7befcf963b1b590075378685b79ab722075cf2edfc8715bb'),
    ('_0xE511D254B392363D',0x4508950,2,75,'2717a292eff3c971ac50e376870c73aaac5f5ddb6b73e31d89a540158295ada4'),
    ('_0x3F29BC097139E9E0',0x4508860,1,72,'869204873200239a8a0aaa28c89a23f969e4e9609c03797900f7e608435ad2d9'),
    ('relationship-setter',0x2851bd0,None,193,'1c1da75912846bbd774acab32fccc3238505ae397b45c916f4a33e7c0442a3dd'),
    ('relationship-grade',0x2853590,None,56,'1b93f7c6e726ab204f99680efc1811b4d8590007d712f864ab054c0ef9cb4122'),
)
# The arena setup stores the story VM arena base (image+0x0ABCE178) and size
# (image+0x0ABCE1B0); the map-type user references image+0x0ABC4750.
TRAINING = (
    ('STAT_ID_IS_VALID',0x4463f40,1,83,'af24debfd5ca02f7350f03dc9d679fb28d1455595a4e07999b3cbcbf56caa0ec'),
    ('STAT_ID_GET_INT',0x4463de0,2,87,'1e7add130dd4c7a658683d929c249d01e38bf01969b1504b06f9b0e6e854e616'),
    ('STAT_ID_SET_INT',0x44640b0,2,86,'73d11fe38ed49af095b7813fe6c2750465ef41ab502c6e6dd5333653ed7a3195'),
    ('_0x0CDE8ACB5D22736D',0x45011f0,1,101,'93a3effc77b22c14c4811b7d040b6ab51b92c6134d2921f2a92ba3c2a9ebc28f'),
    ('_0x5BEA2E0B99571F5A',0x4bf3c60,2,84,'0381820f8b54a422f027d750aa13fafd72098db13351a8f29f43fe86ecd3a003'),
    ('_0xC9441974E6FA0BD7',0x4bf8730,3,79,'095f44bebf922cf96cf789e956fc04ca7ff236f7af21e529eb58f717554e040f'),
    ('training-arena-setup',0x5b53d90,None,140,'e32bed49592042e2888ad2fe341ddecfca221738b1d9ef50e75585f8b5ccc5ca'),
    ('training-map-type',0x154ddf0,None,58,'0d5acff263b88e61d7aa2ed6ddd5f5f517f00348ec0bc6c1d0e2a24b4bff155b'),
)
GROUPS = {'criminal_profile':CRIMINAL,'relationship':RELATIONSHIP,'training_levels':TRAINING}

def qualify(reader,title,table,label):
    return verify(reader,title,table,GROUPS[label])
