"""Original, process-bound wanted escalation contract.

The installed wrapper consumes a full player GUID and an integer wanted level.
It emits the engine wanted incident, not a fabricated crime payload. Levels are
bounded by the installed cap (0 disables; the original cap setter clamps to6).
Qualification proves the call contract, not observed police arrival.
"""
SPANS = (
    ('VI_RAISE_PLAYER_WANTED_LEVEL',0x3e91db0,3,113,'9cbefa1c28ce77964aec7d04d4d2370ec7016f57c26872f863d1d50d78fadf58'),
    ('power-wanted-forward',0x3e952c0,None,26,'e8b3a4ee695b6020725a00dea77da82d38cae15be94cfbb634c8f6de12bef1c2'),
    ('power-wanted-incident',0x2367480,None,709,'2969171cd160d9fbd3033c55feb403d63ab922211af249e713d37daca6c5487f'),
    ('GET_PLAYER_WANTED_LEVEL',0x3e885a0,2,117,'3b7b715d43af5fa11ab5153fe43f8ee0280bbe280c161d23f2108b26b48dfa99'),
    ('power-wanted-level-read',0x53c100,None,72,'e2585f137df0275364a97430bdb622ddad11d8eb1bcd8eb0a6000c9010cce8b5'),
    ('GET_MAX_WANTED_LEVEL',0x3e86760,0,76,'3c67044822bc461f7d9d14a1ea35612533bb952b9276068ff303824ecd14f719'),
    ('power-wanted-cap-forward',0x3eb0d10,None,5,'745ad5144883e5b95a71758c35caf4b925621ff4dd8271a9fe6fa0b429f6ed55'),
    ('power-wanted-cap-read',0xe6b1b0,None,7,'7683c441893ef26376ab9c2bbac2a193625b9423cd917c81a6e56ffd428f044e'),
    ('power-wanted-cap-bounds',0x3e960c0,None,16,'a682083e33d5fc4d318901c381545c684438317e5dbdec1b67913655746783a3'),
)

# Exact two original GS-array loads in the wanted incident builder. Only the
# established loader rewrite is accepted: call/nop plus the complete stable
# sixteen-register thunk bank. The complete original function hash still wins.
TLS_SITES = {'power-wanted-incident': ((0x144,1),(0x15f,0))}


def verify(reader,title,table,*,evidence=None):
    from sandbox_qualification import verify as verify_spans
    return verify_spans(reader,title,table,SPANS,tls_sites=TLS_SITES,evidence=evidence)


# Separate read-only study. These are probes of raw values, NOT proof of
# criminal liability, an officer identity, a witness or an active pursuit.
# Only the default incident lookup (key zero, exclude inactive) is reviewed.
# See docs/POLICE_FEASIBILITY.md for static review and excluded alternatives.
OBSERVATION = (
    ('GET_MELEE_TARGET_FOR_PED',0x4bcb5b0,2,130,'03c5994e3c1f195eb2228990484f4afe983814d36b4ac2051dd2f9b4558b2b68'),
    ('police-melee-target',0x4beb080,None,434,'4e12bfd94a7aa357de3fd196e4d6be33c31b21175f5cc5fc4dd77ce4277236a0'),
    ('HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY',0x3c0d1a0,6,123,'34bc8fa84023b9e2ae4188630335bc864b05001aa6d9fa3dc62c9f1817c1e9b3'),
    ('police-pair-damage',0x20844c0,None,656,'814a204543bbb319f6ec48bce31ca7360ddc7d0aeafc5ff10e0e3e99f6e299aa'),
    ('IS_PED_SHOOTING',0x4bd1930,2,118,'66be4cb1e615c0f72a644a9894f5cb2e84379b85f75570ae852b2608d657a5d5'),
    ('police-shot-bit',0x2144960,None,44,'62e7879ce1f3a96ade8c98e7e9390d24242107b161c8da397bc6969a51883442'),
    ('police-shot-component',0x4fa1860,None,75,'805b45635a1f0527831f53c46f3b9eda3d446d7149e5e4f8a690011851046415'),
    ('_0x85BB783A449A3082',0x4bd1bb0,5,184,'4bb1778d61f4027fa7cd8af8a1258e34163113b171c6c05924fffc00c6fb6eb6'),
    ('police-pair-query',0x4be6e70,None,458,'a3afae4fcc23f10af49747c21733a1ef48c40b882457864f37d3c9eb02459018'),
    ('_0xCCDE4ED762A365A5',0x3e82af0,2,118,'9d487cdbd2427042993068f19915a4fe12a613494293b78819c0aca96891033d'),
    ('police-awareness-query',0x3eb8f60,None,39,'c368a9a2e4028004b1a9bccd2bf6c95c43661797e732038e11d5b60e307e2ae9'),
    ('police-awareness-list',0x3f1440,None,373,'753979fdafdadc84f16237b20e87dae4135647d7a117da7af4e22d5fe802fad9'),
    ('_0x6CD3654A4EA32D06',0x3e868c0,2,117,'86276174a329b368d584d8dde4a86ba3d5ee0d541ab8ab55488abc42f6eaf985'),
    ('police-count-byte',0x3eb0cb0,None,30,'5e1eedc0106b54a11d59f824a14cec803fc1707b808faf2a73b96d4f34ee2326'),
    ('_0xC6083B9EAAA46238',0x3e88160,4,135,'ec1c10bf1f1265ee73097842a62318e6e35e8c2e894ca96aff2eaabfcf567174'),
    ('police-incident-query',0x20a16f0,None,69,'e14ce342ac34773979351226621928701de20e544ca1ad84ee1c9c2971a6b8a3'),
    ('police-component-read',0x53c150,None,19,'38755262e93f38162f68e6c7b3a78ff364eafbe7e8547df525211f71245b0ed4'),
    ('police-component-map',0x4f68b80,None,75,'59583016362763a875c1a76497c9aec7f013c35fa866de447d4177885bace98d'),
    ('police-incident-slot',0x81740,None,38,'f5fbeae17a9ce818ac01c0d64d74ba037d0273b7c39664134f120c8100579a81'),
    ('police-slot-index',0xe6b1c0,None,26,'93940a0f439e3a57c428755ca48977f4c2413f839f62b4c92b048ab1241f6cea'),
    ('police-slot-key',0xc5f790,None,132,'bdf874dcf025050c9fc1e70bd2a0ced6baa252736e963eeb5e8d761473efdde9'),
    ('police-incident-resolve',0x52fb8a0,None,136,'37a0a4b6c49a084dbde610a8de2a54cc07c7d3c0f99049e231ea310ba24e890b'),
)


# REPORT_CRIME accepts one address, not a scalar crime enum. Qualify the
# conversion, actor association, allocation path and live lookup separately.
INCIDENT_REPORT = (
    ('report-pool-allocator',0x1e10fff,None,84,'a0198b7cea12d63b5dde91c490eeada1b39a40821e6cf382587fbcd9423cfb1c'),
    ('REPORT_CRIME',0x3e8f370,1,73,'1d2526a344e885e17f6c8aad8f278cace17e081bd7ecb154db8db5b34d6d36e4'),
    ('report-actor-dispatch',0x3e99bc0,None,300,'50f4b5249bd611f305bef6637b8eb01fb2ced3aea7e214cd9deeb9dc652b8632'),
    ('report-description',0x5bb2d70,None,1067,'32fb523d07bfbda803f8bbf69d4e3ad590e821f33bc4b7da1a2400275a55051e'),
    ('report-suspect-guid',0x5bb3290,None,93,'4228ff7e4bcc9729a02c3e56a112508646471b0f017a581b357b11483af10524'),
    ('report-actor-type',0x350170,None,49,'54774f3b863e02e0489a9b061c284f0665677e2417cf1787736625f766f99b6b'),
    ('report-actor-reference',0x19bac20,None,136,'4b62a07384aa98fa35b62d48969beaaf9bcdfdb2039d6619548f9dd1a5ab3dd9'),
    ('report-ensure-police',0x5d0e400,None,103,'a119fe354be451b01474576fc41e03a0af3e14824021b71887beb3e1127f4480'),
    ('report-ensure-response',0x5dc3530,None,104,'5669559553fbcedf3be21d476746b12ec37dedc42974726bbb11a5ce03127e58'),
    ('report-route',0x1dd72b0,None,464,'68c71fb9b0561e56f706f80bed3601072dffe4b2f5891ce46dd1a4972e5d295f'),
    ('report-type-registry',0x886630,None,26,'c9bc2dccb7f1a546108ddffe896710de2d36e3109d7c766b4b37978477872a07'),
    ('report-type-map',0x30155f0,None,119,'6682f63faa3aa187d5a2867b0906a32efe5348ab03e2f0a6d54c76dc5b605c19'),
    ('report-default',0x3015670,None,90,'f48e082cee87e9202885723c00ecb75fdeb9748152d3d45e9a5e0ab20d9af5e0'),
    ('report-classification',0x886720,None,826,'663f425068f64fdb71117d3255f7246e357d85c4c5da65e1f60e5bbd39b3c17a'),
    ('GET_WANTED_LEVEL_THRESHOLD',0x3e88540,1,81,'fb61caca37a577edcc418e162e7354b685ca20e0f3372e8d5f8e8e5bc0068f02'),
    ('report-threshold-forward',0x5dc3920,None,5,'dc41b2577f6800c2b30cedfd72dea66e7d9799e7ab23af7f39fb7d57865df4f9'),
    ('report-threshold',0x9b1520,None,29,'667b594cbca7c02874a8ab419acd4b1d0acf10deba34eaf3c7a3a5a46f16f068'),
)

# This is the default relationship group of a live ped, including occupants.
# Keep this independent of incident submission and the private study.
RESPONDER_GROUP = (
    ('GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH',0x4bcd640,2,92,'93d1382e87d5dad847cca5cc9b95ac0aada1c22337eea7f12df4abee59bbb0e2'),
    ('police-group-read',0x4be9630,None,72,'50eaea55775b383179bc8bcbcde79a60b4c09b5db4ed2c6374e31db0f8647cf4'),
    ('police-group-ped',0x526e340,None,49,'59336f8321bfd0998098fc5ef8b09c8dae530d892c6d572e3124e2d897827ffc'),
    ('police-group-entity',0x4372d0,None,361,'5555e8cc8e97e2c34c3f874dfe10f7141fd22873da5b67abb60f6cf2d75abe07'),
    ('police-group-default',0x3c60ad0,None,69,'c4b14a15e4e5e038aa5fab372ffcb7c2b41e0f1fee731e82e458c942882ca1f6'),
    ('police-group-component',0x4fc04a0,None,101,'a5fa6bf4238874d138aba18746ac2eec65157f30d09247818196be3920400b30'),
    ('police-group-key',0x3bfe220,None,15,'67ee10d4a36818196df332f2179e37d7c1765060852069b9597345fe9db02918'),
    ('police-group-fallback',0x1139d0,None,141,'c26795e4a06aff949c2cfcad6e194fe90682f9b0175035d7fefa5b74caad1589'),
    ('police-group-config',0x4e59150,None,75,'62bece7b78aaff9dac149a6b22fa04b073e61dffb66ad25dc57b81af44743832'),
    ('police-group-variants',0x285ba40,None,72,'392061f874f803bb9c6aea9345526b6ba873f870672fd00d3b9a71d3f02fd5dd'),
    ('police-group-profile',0x4ef6450,None,18,'1b35c48a4be6c1255881b57975b46183e25c724475ceacf85957259b3519eaef'),
)

CONFLICT_READS = tuple(row for row in OBSERVATION if row[0] in {
    'HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY', 'police-pair-damage', 'IS_PED_SHOOTING',
    'police-shot-bit', 'police-shot-component'}) + (
    ('GET_PED_RELATIONSHIP_GROUP_HASH',0x4bcd6a0,2,92,'b003d40ca550a2750e27b6c5faefa7ebc74c0459ed60a8a369633c49e7b2bc4d'),
    ('combat-current-ped',0x21454b0,None,70,'4acec6b62438ac64f74c9a17d18a6f198c9c749e3076743967825f57b44e20a8'),
    ('combat-current-component',0xf31190,None,73,'616b438cd20ac2a191ac47d9a656e0e78a63109aca9f0374b5826d5807d34c1b'),
    ('combat-current-key',0x3bfe230,None,20,'1b04863304cf6dba38863b5037d945c438fc2ca6b91a5049250b0e4ea75a2981'),
    ('SET_PED_RELATIONSHIP_GROUP_HASH',0x4bda5d0,3,86,'a3e69c66571769644bcc99487f4504ef281bebc2d908b4f2c86dafdabe57ab24'),
    ('combat-set-ped',0x1742a40,None,88,'c1ef3021a276557549ad7e4b5331cf43c3ca4ca307d638d82e4dd517fa1a7f6d'),
    ('combat-set-group',0x1742aa0,None,69,'a3e54920cff4561b084ee04c239009ab927c2882475fd5250c39a2f82405e242'),
    ('combat-group-lookup',0x113960,None,98,'d2efb4bbfa9f3c34aaf63262508e071b5e131e0f6f566e6b4b25c3ad5ebb2aab'),
    ('combat-set-current',0x20861b0,None,161,'e10b1b5df0560f72252501a9a691fb75264e0a65c9cd6ac8d110333153e734ee'),
    ('combat-set-index',0x154d240,None,78,'57fe88796592db2e5f3b79e37ab9609bebb18cb14a9cc60792f5dab824c411c8'),
    ('GET_RELATIONSHIP_BETWEEN_PEDS',0x4bce450,4,172,'2e8c6639940843878731119875321d745d6f0f10a7ffc3a1ac6ff298bf9b883e'),
    ('combat-pair-value',0x2145170,None,67,'b5293169bd9c6186458e390d404ff8c7db103dc1dfe4df3cb4096fe9513764b1'),
    ('combat-pair-source',0x4fc0450,None,55,'1b47058eafe50cecec3f4a91fe78dbf2f3d5b3144df5da7e358a2d2aa4f14ab6'),
    ('combat-pair-target',0x4fc00c0,None,70,'286fb57249baafca6d404a947b342acf6d2fa3292f7dc8fcc6053614868f13a2'),
    ('combat-pair-index',0x4fc0110,None,39,'5a95df1952a141aff853b4f6807562ada7b1432a7e918ee9db1f51c934f4e4c2'),
    ('SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH',0x4bda570,3,86,'fb8df898f29ffe1e0a62ff8f3516586165fcc8a0405a1c7eae825b8b3d54e8e6'),
    ('combat-default-write',0x21445d0,None,181,'ef4fc87087e908a4949bf2b9f7fbe6ab90ea085d581e6dbadc271691fcb33d52'),
    ('combat-default-key',0x154d220,None,32,'1daec9de501169c3f68e3bf14b45b6f0d5f16f8dc6aaf71722ee0e1f15d32a85'),
    ('_0xCC532654BF7AE433',0x3e8c080,2,118,'254882f726899a89f5480447727235d40db7f878fb2fcb222f7c518b338a7a82'),
    ('combat-law-check',0x5dc3680,None,41,'f19a3fa4c1f6a0610739e48cf11cc5233fe138f9627b8c3c27eee774041da4f2'),
    ('combat-law-slot',0x4e59150,None,75,'62bece7b78aaff9dac149a6b22fa04b073e61dffb66ad25dc57b81af44743832'),
    ('combat-law-bit',0x4ef62d0,None,60,'af0054639c3c4c419095c6802c0fecbe97c4733eb700c92984d308eac046047c'),
    ('combat-law-mask',0x5812650,None,109,'3157593f7e2b4defc5858b9487811018fc6507f0807288e1d7071b326363df35'),
    ('SET_BLOCKING_OF_NON_TEMPORARY_EVENTS',0x4bd5cb0,3,90,'68e8db1f3670f4e4036cb527eec4ebd09e3171f018f8a4a1132359721af7fa9c'),
    ('combat-block-ped',0x13ce0a0,None,58,'111b4dc90dd00e1201876fc099fcf003e02c402f841371920963f248e1effb9c'),
    ('combat-block-component',0x13ce0e0,None,66,'84fece129b3a81dede09f672662d215121cfc0b8925b7dd8b19c1d28b825bfff'),
    ('combat-block-route',0x13ce130,None,5,'4ea4112e74fa23dd97580805f1e8bdb7d061cb5b2b3ec49a537a6fdcc3853f69'),
    ('combat-block-update',0x4dfa80,None,18,'8eab9320fe6384ed04431c6d219e576d25a179dcedf41bf22c0dec5c26ab02fa'),
    ('_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS',0x4bca690,2,93,'b4c220092dc58ea8363f8a7b18e7aae121e29328fe7644bfc43225dfc9cca456'),
    ('combat-block-read',0x4bebde0,None,84,'3c0a7606b0cc5fb4628e022d20a695a0743ee53c88dba5e4ff6a2446e98521dd'),
    ('combat-block-test',0x51d0330,None,12,'70e93387c6add5654baddb8fb51eafa21da553d3d0baf1cf5438c5b0e536c3fb'),
    ('combat-block-fallback',0x51d0340,None,76,'1784321bd02a11608b3df573c84911fc73eda42a2da00fa11dc821841766655e'),
    ('_CLEAR_PED_COMBAT_TARGETS',0x3cd5c80,2,108,'27c5358393e2c34f036523599933a4310933ba401709ba0df49357cbc70fce13'),
    ('combat-target-component',0x3cdf470,None,43,'7c5c6317d315458801c4ca94f2d378b45ef60ca7b74cba5312292546f83eb0ad'),
    ('combat-target-clear',0x1890be0,None,66,'dce01b8ad4d1f737754f26e2433dd159e69614660d5fec6e34f5aa574a232589'),
    ('IS_PED_IN_COMBAT',0x3cd46a0,4,134,'e24f76b25f7d4eb3708ca48e1f530db33822bce9eb118826307df626dbf056b4'),
    ('combat-state-ped',0x208db90,None,76,'87b6a0c5a51c35d57461f848018dc7d65df166e88e3ea60bd0f09c30b1a450a2'),
    ('combat-state-query',0x50a0e20,None,98,'fcbdc32c465fd9e2b14d4b60198ce100a314d465fb0be90f2859a783212e147e'),
    ('combat-state-npc',0x1e7170,None,96,'b10735e943a3f4c8e3b3d0d70d8b12c418929cea731e4949953e4fa0e7e91e68'),
    ('REGISTER_HATED_TARGETS_AROUND_PED',0x3cd57d0,4,96,'15d61ad2c98af8c97cb102d716cd1eb85d99b26f4e08f18fe5e0107f08e20f31'),
    ('combat-register-origin',0x3cdfc00,None,129,'01fc4628f38724f4abaead407a8790210f90f0a2ff5ac9e5d51aac0a62896667'),
    ('combat-register-area',0x3cdf980,None,769,'9dd82f69ea3c88d2b5d66be7fff2a3e9af8bf74cc16fde7ca070b7df74b7a33b'),
    ('TASK_COMBAT_HATED_TARGETS',0x44c4890,10,147,'0872fcd53d3ca5ecc830c12dd0d1d6bccf2d84efc38413c0bbbe83cfb7a6843a'),
    ('combat-hated-adapter',0x44ead90,None,379,'644c1679a8de906b3ec1f9a2956a3b596a52cd10efe9555b15e856f228740cf9'),
    ('combat-hated-submit',0x44eaf0f,None,99,'91222bf66ef1ab31c6ca45bed17c528d694ea5426c47e77aedeed5ae133568eb'),
    ('combat-hated-task',0x1bfcf10,None,628,'06586d1ea1d11ef418661473d961f11ada90f7e4c86af1b80b19c833633f113e'),
)

CONFLICT_TLS_SITES = {"combat-state-npc": ((25, 2), (55, 0)),
                      "combat-hated-adapter": ((53, 1), (272, 1)),
                      "combat-hated-task": ((384, 1), (411, 2))}
