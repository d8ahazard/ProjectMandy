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
