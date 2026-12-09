"""Exact native-wrapper and engine-policy spans for optional trainer controls.

Static/mapped ABI qualification is separate from live effect acceptance.
Only interoperability addresses/fingerprints are stored; no game data.
"""
WEAPON_GROUP_SPANS = (
    ('GET_WEAPONTYPE_GROUP', 78150752, 1, 81, '2cf4c03d5763640d435bfd0c0cdd3457eb319fd8aeda55b7a9db234bde16f59c'),
    ('weapon-group-info', 18873952, None, 27, 'd59a0014a726e7fcb97ae784e4b91e4492c56866047ba243c0168dbcac305229'),
    ('weapon-group-definition', 34849568, None, 30, '82bc903090f29b7df1a79e2aec2892688eed282f382f7a966c1c395d6239902f'),
)

NO_RELOAD_SPANS = (
    ('SET_PED_INFINITE_AMMO_CLIP', 78187568, 3, 90, '45ae2d1f50179a280cfe4802df05b7f368aca2fe5c5b7c0ed713381c039de44b'),
    ('no-reload-engine', 78252032, None, 125, 'c952326c9901eb44d826de297fbbdee53c2e409496d145d01fb2bf066f84b586'),
)

STAMINA_SPANS = (
    ('_GET_PED_STAMINA', 79485136, 2, 102, 'fae54a0a1f9e53ccac7eb26b66df88255932a1b9a0d7ba177828c26de0649d2d'),
    ('_GET_PED_MAX_STAMINA', 79483712, 2, 127, '003648560002636c2074f1d2cee0b58c849eda910f8633d758144a09c897ee19'),
    ('_GET_STAMINA_DEPLETION_MULTIPLIER', 79489360, 2, 102, '93d77855a1674e1f7c6d442aeb61a8d87acd1d2331f94d65865eb55071700a5a'),
    ('_GET_STAMINA_RECHARGE_MULTIPLIER', 79489472, 2, 102, 'bf97bef9011247cea70adfe9a28a60f0c246b36492ddb0db715a222b9d143493'),
    ('_SET_STAMINA_DEPLETION_MULTIPLIER', 79542352, 3, 88, 'ea8268ffccbbf31ab5f90143bc0da1250e52c4be9a09a69ea47c4b97499ae419'),
    ('_SET_STAMINA_RECHARGE_MULTIPLIER', 79542448, 3, 88, '9acc84dcde660967d05feb69e6b36107e1205669f8b7c4574105fc64cc15a9c2'),
    ('_RESTORE_PED_STAMINA', 79516864, 3, 129, 'eb0d605749344470d1b0cbcfd462ec46822b6acf03a6c04f3b667937c8342661'),
    ('stamina-depletion-getter', 79596608, None, 101, '6c4de31e45837a96088677915fd456d64c3c3669f237d18b0398b4119dc1993f'),
    ('stamina-depletion-setter', 79557696, None, 94, '1f7c4bf50e8af6b3d62332efba102c798317e8de2fdb8b22923ac4911544a89b'),
    ('stamina-recharge-getter', 79596496, None, 101, '73d3ab804b539608100109ecb2022d36810cbd68ce3f33b299fe545796a8ffeb'),
    ('stamina-recharge-setter', 99150848, None, 88, 'e7a00b8b417ce5523bc065442dd77c5eeaed6936b0863dedda453173f8c28159'),
    ('stamina-current-engine', 99152640, None, 126, 'd8500a643a86e0a738369164337f3baab305c518b207b220b36ba8ca711eb1b9'),
    ('stamina-restore-fraction', 95940544, None, 86, '0c85bba994a6d4340870acdcc43d08e4c550ae8b835c8df623314bf1592e22c5'),
)

