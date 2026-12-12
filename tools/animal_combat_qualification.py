"""Original opt-in native player melee and generic combat contract guards.

No game data or mutation authority is shipped. Full title/process identity,
existing entity/health/task observation qualification and an owning game thread
remain caller requirements. These fingerprints do not prove physical attacks.
The normal input getter compares current threshold state with its prior state;
its sample never synthesizes an input or submits a combat task.
"""
import hashlib

COMBAT_SPANS = (('TASK_COMBAT_PED', 72108432, 8, 123, '797854462f868375b310af631c59c73f231bae6edd1c3122bd567e66be403ad6'),
 ('generic-combat-guid-adapter',
  72264064,
  None,
  289,
  '1800c1d2ac2923c3ac7521c43ca764e1df0c371e71e6ea51dc67872c52bdfa05'),
 ('generic-combat-factory',
  72264368,
  None,
  242,
  'a70155fa5cf29c73cb58224987636b4da9d14775c468a061a7ae2601c24c2714'),
 ('generic-combat-root', 18395744, None, 723, '0e0f3e2a1379b3eccedcb7a0d0972f435052d78bf0680c3a962e4696f1f5f902'),
 ('generic-combat-state-dispatch',
  13703248,
  None,
  308,
  'fb8a99b61c63656e557586108f4d48e6a83e39b6a4153a72dfcd2190bca1cb10'),
 ('generic-combat-animal-state-entry',
  13715056,
  None,
  211,
  '1ebd576e0e3b05984898278d08bc2fe0ef2a0b144444d6427b1f73f976079b3c'),
 ('generic-combat-animal-child-entry',
  13721872,
  None,
  354,
  'f13c791236a6561d7f1542e0245e9ed93bad4cb14744d17ffca0ba23486673f2'),
 ('generic-combat-child',
  27762224,
  None,
  1199,
  'b25a43387522b8c7569aecdc8888fec400aa2e6c9696f1a94a7a3b7eaa207c74'),
 ('generic-combat-native-duration',
  6720848,
  None,
  522,
  'eeee52ee619d0ae831b3bda0e464356f0cb9d97ec4e8eca9326179fa9e7da648'))

INPUT_SPANS = (('IS_CONTROL_JUST_PRESSED', 79492416, 2, 85, '4abdb5af485d4ac60125791f3a243094ab2c5bf0f067e9e6bda9d720fb067fab'),
 ('animal-control-just-pressed',
  79594112,
  None,
  119,
  '412890129326a1ab781eeba1c41403db26c74a46b63b4e8d6bcd624423b220c7'),
 ('animal-input-rising-edge',
  86845728,
  None,
  71,
  '187c0d2d84a5e07dfa614d760626a4b1d4f04f8d68b9c998f1736e99043b40a5'),
 ('animal-input-current-threshold',
  86845808,
  None,
  41,
  '3ae209c3dd7c709da1cf4b3a6e4b0f08330872dd23fa60e097433f7b3c478628'),
 ('animal-input-previous-threshold',
  83999968,
  None,
  41,
  '8f3e12d52d5b255aba0107a4335a5c9f1c3b0b83dc17537a38d4e33044470693'),
 ('animal-input-edge-now-sample',
  81495616,
  None,
  49,
  'cdc1131e8fcf47f828cfe3f63e8282adde069f3f6d8c6b6c94ff039a59551418'),
 ('animal-input-edge-prior-sample',
  84000016,
  None,
  49,
  'b2fd594e87809bfc64883154c1280cf37beae96c91c14baf149812f079423566'),
 ('animal-input-threshold',
  86845856,
  None,
  41,
  '7ee778678c106841318be18df91688080199042ca4fbb57e86b853629c5e761b'))

COMBAT_SPANS += (('script-task-terminal-mask', 32278496, None, 36, '7e3b2d1cfab2d7849c71464a94cbca4560c799f117ed68e09456c22202478cc6'), ('script-task-null-observation', 32278740, None, 16, 'd3eed26fbc0db61bc50b02a842edfd7213dbb848f0fe2ee36880753338b73280'), ('script-task-null-terminal', 32278812, None, 48, '21b2b9b7d8d5408c155df56e44bec68147fdb8d2e2dd68a59c9b6dc0339bd20c'), ('script-task-status-lookup', 33016896, None, 52, '1ca6d769d6d2d7154880729e3c63e3535ebe6d7aed47e7b2f98035841be0e0fc'), ('script-task-status-publish', 20660976, None, 31, '0fb33512412ec4b0984ca7222ffb4b5e0c6d1be63a0eec84ad4d81e4b7817b2d'), ('script-task-status-normalize', 72161376, None, 12, 'efe39316946d832de44ca490e04a99d8ac4721ce0cbb13d1d1e4c5d970df7ae2'), ('script-task-status-return', 72306921, None, 37, '9e7aede7f0638e1135a33474b1bc34dd3b5151a9997e7713365e60f75f472e76'), ('script-task-registration-pending', 32277936, None, 32, '8c33fbbd4705d5793f683f5753f65b566c4e15a754432b2bfba6180ceaeb88ce'), ('script-task-lifecycle-publish', 32280171, None, 26, '39dea2183485ef3e3d646f4a6c7b5ee71eb9ed23b4a1dc2c4212f2af7fafb459'))

DIRECT_MELEE_SPANS = (
 ('TASK_MELEE',72119824,1,84,'409fea771e3a24bab4e83a98b3fd00078055545342c46cc98fb9b6bbd039cca3'),
 ('animal-melee-script-forward',72226144,None,114,'e71ba9fd4ec825c0ac9eda57b5dd11ab290745656740510de893066701b4a0eb'),
 ('animal-melee-request-copy',58459984,None,199,'9ef8537d21b28e0def70c6fbeae58fffa28a05aebd619d4d25373b69ad0f6408'),
 ('animal-melee-request-resolve',58460288,None,213,'acdc75288bce5e8d3a58700e7694c6617a655088568933df6004ab5fd6463013'),
 ('animal-melee-default-options',72226272,None,50,'c09a82b422efcf2a88eca95f3d00936c32e23dbe3dafd4133e20d396a417af47'),
 ('animal-melee-factory',72219872,None,935,'c8cd5179bf54eb7fcdd67cae3226b9b9407114f59907127d36f674be9dc32b4c'),
 ('animal-melee-player-route',31566624,None,716,'093f253b7bb529932c6c8ea95293689bf1f4bdbe1c78ea60592dec9e12529043'),
 ('animal-melee-player-replacement',98141648,None,51,'07e30c0248d6ec5ab22c97477e66a1ae4d075b03fc761a0f0f1e486b00aab383'),
 ('animal-melee-task137',10822704,None,2183,'8c6b114b9db85ee21d3d706f8886483bf6951f9e6772968dede5b152855aa0a9'),
)
DIRECT_MELEE_SPANS += (
 ('GET_MELEE_TARGET_FOR_PED', 79476144, 2, 130, '03c5994e3c1f195eb2228990484f4afe983814d36b4ac2051dd2f9b4558b2b68'),
 ('animal-melee-target-read', 79605888, None, 434, '4e12bfd94a7aa357de3fd196e4d6be33c31b21175f5cc5fc4dd77ce4277236a0'),
 ('animal-player-melee-predicate', 34884816, None, 78, 'e7961c3f8c5244bae559b06c6f47b8cfd0968e21bdffaec742d1d02f769152b7'),
)
# Exact read-only3-cell active-task getter; no TLS/GS sites in either span.
DIRECT_MELEE_SPANS += (
 ('GET_IS_TASK_ACTIVE',0x44BEC30,3,125,'10b20c91468c650852c3644955b59db73210ba76ebdd06d5c8d0704b03c13426'),
 ('animal-active-task-query',0x20F4600,None,61,'87d688d15869a0bea8fe342c2ab20575840ca5c554d6a7d0c528fc9dadd80d4f'),
)
COMBAT_SPANS += DIRECT_MELEE_SPANS

SPANS = COMBAT_SPANS + INPUT_SPANS
# Declared GS-array reads can be rewritten by the existing loader. Accept only
# its completely validated16-register thunk bank, then recheck the full digest.
TLS_SITES = {
 'generic-combat-animal-child-entry': ((0xe4,1),),
 'animal-melee-request-copy': ((33,1),(63,0)),
 'animal-melee-request-resolve': ((42,1),(69,0),(107,8)),
 'animal-melee-factory': ((742,1),),
 'animal-melee-player-route': ((625,1),),
 'animal-melee-task137': ((102,1),(129,0),(812,1),(863,2),(1051,1),(1736,1)),
}


def verify(reader, title, table, *, include_input=True, evidence=None):
    """Verify exact bindings/body bytes twice; return only proven guard names."""
    checked=[]
    for name,rva,cells,size,digest in COMBAT_SPANS + (INPUT_SPANS if include_input else ()):
        if cells is not None:
            binding=table.get('natives',{}).get(name,{})
            value=binding.get('rva',0)
            try:value=int(value,0)if isinstance(value,str)else int(value)
            except (TypeError,ValueError):raise ValueError('Animal combat binding differs: '+name)from None
            if value!=rva or type(binding.get('args'))is not int or binding['args']!=cells:
                raise ValueError('Animal combat binding differs: '+name)
        body=reader.read(title+rva,size)
        if len(body)!=size:raise ValueError('Animal combat body is truncated: '+name)
        canonical=body
        if hashlib.sha256(canonical).hexdigest()!=digest and name in TLS_SITES:
            from player_transform_qualification import loader_tls_site
            for offset,register in TLS_SITES[name]:
                canonical,proof=loader_tls_site(reader,title,canonical,rva=rva,offset=offset,register=register)
                if evidence is not None:evidence.append(dict(span=name,**proof))
        if hashlib.sha256(canonical).hexdigest()!=digest:
            raise ValueError('Animal combat body differs outside proven TLS translation: '+name)
        if reader.read(title+rva,size)!=body:
            raise ValueError('Animal combat body changed: '+name)
        checked.append(name)
    return checked
