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
