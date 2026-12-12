"""Read-only qualification of the installed current-player model queue contract.

Original implementation: fingerprints are interoperability guards, not extracted
catalogs. A matching setter only proves enqueue semantics, never playable-model
support, queue consumption, animations, controls or a logical story handoff.
The caller owns exact process/creation-time/title/core qualification.
"""
import hashlib
import struct

SPANS = (
    ('SET_PLAYER_MODEL', 0x44FCDC0, 3, 84,
     'e37f2dbeefd1d919054ec5600f98aebf82a75a39585c004ceebfd88866adbab0'),
    ('player-model-enqueue', 0x451BDA0, None, 85,
     'e8afa04f961a18f70402abbd752e9b24ab420be47b87a3568de115d4a305d537'),
    ('PLAYER_PED_ID', 0x4504480, 0, 89,
     '3f4b40aa7b3023e88a90f2fc6ffbd9938c1cc293112089eee5747cb91d66fc00'),
    ('GET_PLAYER_INDEX', 0x4501320, 0, 73,
     'dcdcaa5bd5d3b00ac5845c7c055671c1ae6380b0b8bbabb253ce70e87e305ab3'),
    ('IS_MODEL_A_PED', 0x44604E0, 1, 83,
     'ddc812ac50b7169c96c74d36c05d39cea2ce857909b8d916a5891d6e335fc5d2'),
)

# Snapshot-only authority is independent of the dormant model setter.
OBSERVATION_SPANS = (
    ('PLAYER_PED_ID', 72369280, 0, 89, '3f4b40aa7b3023e88a90f2fc6ffbd9938c1cc293112089eee5747cb91d66fc00'),
    ('GET_PLAYER_INDEX', 72356640, 0, 73, 'dcdcaa5bd5d3b00ac5845c7c055671c1ae6380b0b8bbabb253ce70e87e305ab3'),
    ('IS_MODEL_A_PED', 71697632, 1, 83, 'ddc812ac50b7169c96c74d36c05d39cea2ce857909b8d916a5891d6e335fc5d2'),
    ('VI_GET_PLAYER_CHARACTER_HASH', 72354448, 1, 81, 'e90654a668484e10b5565364a889828a6eea368ba646e3289e0152fb03134803'),
    ('DOES_ENTITY_EXIST', 62944528, 2, 93, '11d6ca112b2f581fdc0c37358b0852fcc79eb6965c591f68fef85babd72b2667'),
    ('GET_ENTITY_MODEL', 62956640, 2, 90, '12eddbc40a752d6fdc46a7e24b29666ae437975821e959e2327709fbcdf6bf6c'),
    ('GET_ENTITY_COORDS', 62954752, 3, 113, 'b358b8b55be601aed057a9ff3fde7163feb9e1448658e991ae23393bbab8626a'),
    ('GET_ENTITY_HEADING', 62955216, 2, 127, '617dc0e5a65cb3d42220f1a9374a4391d43485561591c3d3539f68986c1928c5'),
    ('GET_ENTITY_HEALTH', 62955344, 2, 92, '32b886a96b4984443355e051fae110c72a1241c7c69538bd2218b111ab4607cd'),
    ('GET_VEHICLE_PED_IS_USING', 79646800, 3, 139, 'cfbc008d44f0b8f6931c4823793ef3231cf466fa957c96ba238680ff0c800a11'),
)

# Actual synchronous player recreation path, independently qualified from the
# dormant SET_PLAYER_MODEL queue. Native cells are index, GUID16, three bools.
RECREATION_SPANS = (
    ('_CHANGE_PLAYER_TO_PED', 0x44FCEA0, 6, 124, '83e6397b0e4e40f8db005f2e939be9032dde97bd0874d66aa1950a3dc83b0bfc'),
    ('player-actor-guid-replacement', 0x451BC50, None, 114, '4ffbd9a3b68a0baa62d71982e6782f1b4c8060b29a65f5604fe6208ac36c31e7'),
    ('player-actor-transfer-manager', 0x284A940, None, 204, '13e20070e9e9303f8cbb691710fe8abefe5f489346652cdbcd2af572efa74e0d'),
    ('player-actor-transfer-boundary', 0x5C72EF0, None, 28, '0a6ebc8cfe3d9f2dfa03ead6d6e3fee29d523e2639a827b51dcdb0fb9ed99e52'),
    ('player-actor-transfer', 0x1EBA830, None, 2109, '3f91a6210ee3b29409d57e51cd47af8ca1d755746d20481183bcd001917f9b5a'),
    ('player-kind-transfer', 0x5BDB450, None, 119, '8760e129087a27274cef54d4ce2fd08b9c60dcf9fe1c01eb81750f2dc7a01244'),
    ('player-kind-assignment', 0x1DD5FA0, None, 717, 'e46eb81a9562cc04b8df88837fe35cf505ed31fde3055b23ac32d984f8ffb2b9'),
    ('player-actor-register', 0x56FACA0, None, 81, '4f5750e69b21409a2a2258e1916febcbe0c58e6a0ea8a121a0cee534c672642b'),
    ('player-actor-install', 0x56FAD00, None, 70, '244cf8ee58428a1d6a5a82dfc4c9b2d7fcb91f01efa38f3a84b1cb1fa23fa350'),
    ('player-actor-camera-rebind', 0x56FAD50, None, 55, '26972e562c433a4ac7164700952088265d76effa220b6b73010270e6231b0d77'),
)


RECREATION_SPANS += (
 ('actor-control-component',0x4da6540,None,75,'c7868a22172920175a709eae5ea434298e6ee4ef2c116afff2d18923e4788a8c'),
 ('actor-control-ensure',0x5a87a70,None,87,'b33864eda071838f8ddadb9042d93030d63be67f2098e675539b89845f63d733'),
)

RECREATION_SPANS += (('replacement-old-kind-retire', 60462288, None, 143, '229e149676c42b6ef03003c018bd1434103dbb005453444b49b73ac403078ea8'), ('replacement-old-kind-retire-callback', 60462432, None, 65, '0705707eaea98ddfde7296bf8f330fff8407585ef5ed11fa408de9510ec4049a'), ('replacement-old-kind-retire-dispatch', 19189376, None, 96, 'b5b7e63532ef97e6b731ca062d4e53b8ac595ea70816ec65754d1f4992b565d8'), ('replacement-old-body-retire-adapter', 19191552, None, 33, 'e5b8f601d55e91604ebdd67fb628abf268357b2e9d331d9add8c647c9878b39c'), ('replacement-old-body-retire-queue', 38428368, None, 178, 'eba787ce2aa68aaec7256dc3da264b749f30e54d83aae4871336f1dbc79639cb'), ('replacement-old-body-retire-prepare', 37109440, None, 171, 'bd4659c064379213f8885b0d5599d8034067055bee2072e2887ffb5f3fafbaae'))


def _integer(value):
    return int(value, 0) if isinstance(value, str) else int(value)


def verify(reader, title, table):
    """Return proven names; raise on binding/body mismatch or unstable bytes."""
    verified = []
    for name, rva, cells, size, digest in SPANS:
        if cells is not None:
            binding = table.get('natives', {}).get(name, {})
            if _integer(binding.get('rva', 0)) != rva or binding.get('args') != cells:
                raise ValueError('Player transformation binding differs: ' + name)
        body = reader.read(title + rva, size)
        if len(body) != size or hashlib.sha256(body).hexdigest() != digest:
            raise ValueError('Player transformation body differs: ' + name)
        if reader.read(title + rva, size) != body:
            raise ValueError('Player transformation body changed: ' + name)
        verified.append(name)
    return verified


def _loader_tls_transfer(reader, title, body):
    """Preserve the historical single-span contract."""
    if len(body) != 2109:
        raise ValueError('Unsupported player-transfer TLS span')
    return loader_tls_site(reader, title, body, rva=0x1EBA830, offset=0x205, register=2)


def loader_tls_site(reader, title, body, *, rva, offset, register):
    """Validate a declared GS-array rewrite against the complete known bank.

    Callers supply reviewed exact sites and must still require the complete
    canonical function digest. This is read-only and confers no capability.
    """
    if not 0 <= register < 16 or register == 4 or not 0 <= offset <= len(body)-9:
        raise ValueError('Unsupported loader TLS register or site')
    site = body[offset:offset + 9]
    if site[:1] != b'\xe8' or site[5:] != b'\x0f\x1f\x40\x00':
        raise ValueError('Player-transfer TLS site is not the supported call/nop rewrite')
    target = title + rva + offset + 5 + struct.unpack_from('<i', site, 1)[0]
    bank = target - register * 32
    if (bank < 0x10000 or bank + 512 >= 0x800000000000
            or bank % 65536 or abs(bank - title) >= 1 << 30):
        raise ValueError('Player-transfer TLS bank is not the supported nearby allocation')
    raw = reader.read(bank, 512)
    if len(raw) != 512:
        raise ValueError('Player-transfer TLS bank is truncated')
    displacement = struct.unpack_from('<I', raw, register * 32 + 12)[0]
    # Conservative qualification bound; this is not a claim of a Windows-wide
    # TLS slot limit. A larger/zero/wrapped loader index remains unsupported.
    if displacement % 8 or not 0 < displacement // 8 <= 4095:
        raise ValueError('Player-transfer TLS index is unbounded or malformed')
    index = displacement // 8
    expected = bytearray()
    for reg in range(16):
        high, low = reg >> 3, reg & 7
        code = bytes((0x65, 0x48 | high << 2, 0x8B, low << 3 | 4,
                      0x25, 0x58, 0, 0, 0,
                      0x48 | high << 2 | high, 0x8D, 0x80 | low << 3 | low))
        if low == 4:
            code += b'\x24'
        code += struct.pack('<I', displacement) + b'\xc3'
        expected.extend(code.ljust(32, b'\0'))
    if raw != bytes(expected):
        raise ValueError('Player-transfer TLS thunk instructions/register/index differ')
    if reader.read(bank, 512) != raw:
        raise ValueError('Player-transfer TLS bank changed during qualification')
    canonical = bytearray(body)
    canonical[offset:offset + 9] = bytes((0x65,0x48 | (register >> 3) << 2,0x8b,((register & 7) << 3) | 4,0x25,0x58,0,0,0))
    evidence = dict(policy='larp-static-tls-array-v1', site_rva=hex(rva+offset),
                    register=('rax','rcx','rdx','rbx','rsp','rbp','rsi','rdi','r8','r9','r10','r11','r12','r13','r14','r15')[register], tls_index=index, verified_register_thunks=16,
                    bank_sha256=hashlib.sha256(raw).hexdigest(),
                    original_span_sha256=hashlib.sha256(canonical).hexdigest())
    return bytes(canonical), evidence


def verify_recreation(reader, title, table, *, evidence=None):
    """Exact recreation spans plus the fully validated loader TLS translation.

    Caller still owns process/title/core identity. This never writes a process,
    sets a capability itself or normalizes any other function/byte range.
    """
    verified, observed = [], []
    for name, rva, cells, size, digest in RECREATION_SPANS:
        if cells is not None:
            binding = table.get('natives', {}).get(name, {})
            if _integer(binding.get('rva', 0)) != rva or binding.get('args') != cells:
                raise ValueError('Player recreation binding differs: ' + name)
        body = reader.read(title + rva, size)
        if len(body) != size:
            raise ValueError('Player recreation body is truncated: ' + name)
        canonical = body
        if hashlib.sha256(body).hexdigest() != digest:
            if name == 'player-actor-transfer' and rva == 0x1EBA830:
                canonical, proof = _loader_tls_transfer(reader, title, body)
                observed.append(proof)
            elif name == 'replacement-old-kind-retire' and rva == 0x39A94D0:
                for offset,register in ((0x0b,2),(0x2c,0)):
                    canonical,proof=loader_tls_site(reader,title,canonical,rva=rva,offset=offset,register=register)
                    observed.append(dict(span=name,**proof))
            else:
                raise ValueError('Player recreation body differs: ' + name)
        if hashlib.sha256(canonical).hexdigest() != digest:
            raise ValueError('Player recreation body differs outside the proven TLS translation: ' + name)
        if reader.read(title + rva, size) != body:
            raise ValueError('Player recreation body changed: ' + name)
        verified.append(name)
    if evidence is not None:
        evidence.extend(observed)
    return verified


def observe_queue(reader, title):
    """Optional diagnostic only. No addresses or mutation authority in result.

    Ring entries may remain stale after consumption. A matching entry is NOT a
    pending/completed result. Completion requires current-player model readback.
    Must only be called after verify plus caller-owned process qualification.
    """
    address, size = title + 0x6D31698, 16 * 24 + 12
    raw = reader.read(address, size)
    if len(raw) != size or reader.read(address, size) != raw:
        raise ValueError('Player model queue changed during read')
    tail, reserved, count = struct.unpack_from('<III', raw, 16 * 24)
    if tail >= 16 or count > 16:
        raise ValueError('Player model queue bounds differ')
    # The producer writes only the new tail, count and one 24-byte slot.
    # Do not interpret the intervening word as a head/consumer cursor: no
    # corresponding consumer contract has been established for this title.
    slot = raw[tail * 24:(tail + 1) * 24]
    latest = {'player_index': slot[0],
              'entity_token': struct.unpack_from('<I', slot, 4)[0],
              'model': struct.unpack_from('<Q', slot, 8)[0],
              'flag': slot[16]}
    return {'schema': 'ProjectMandy.PlayerModelQueue', 'version': 1,
            'capacity': 16, 'count': count, 'tail': tail,
            'reserved': reserved, 'latest': latest,
            'snapshot_sha256': hashlib.sha256(raw).hexdigest(),
            'consumer_verified': False, 'completion_authority': False}


def compare_submission(before, after, *, player_index, model):
    """Classify paired diagnostics without granting completion/cancel authority.

    Capture immediately around one existing controller-owned native call. These
    samples are not a queue reservation: another game producer can intervene.
    A full queue is a proven producer rejection only when its complete bytes
    remained unchanged. A matching stale slot alone proves nothing.
    """
    if type(player_index) is not int or not 0 <= player_index <= 255:
        raise ValueError('Player index must fit the original producer byte')
    if type(model) is not int or not 0 < model < 1 << 64:
        raise ValueError('Requested model must be a nonzero full64 identity')
    for value in (before, after):
        if (not isinstance(value, dict)
                or value.get('schema') != 'ProjectMandy.PlayerModelQueue'
                or value.get('version') != 1 or value.get('capacity') != 16
                or type(value.get('count')) is not int or not 0 <= value['count'] <= 16
                or type(value.get('tail')) is not int or not 0 <= value['tail'] < 16
                or not isinstance(value.get('snapshot_sha256'), str)
                or len(value['snapshot_sha256']) != 64):
            raise ValueError('Unsupported player-model queue snapshot')
    same = before['snapshot_sha256'] == after['snapshot_sha256']
    latest = after.get('latest', {})
    matches = (latest.get('player_index') == player_index
               and latest.get('model') == model
               and latest.get('entity_token') == 0x1FFFF
               and latest.get('flag') == 0)
    if same and before['count'] == 16:
        state = 'full_queue_unchanged'
    elif (not same and before['count'] < 16
          and after['count'] == before['count'] + 1
          and after['tail'] == (before['tail'] + 1) % 16 and matches):
        state = 'matching_enqueue_observed'
    elif after['count'] < before['count']:
        state = 'queue_count_decreased'
    elif same:
        state = 'unchanged'
    else:
        state = 'concurrent_or_unresolved'
    return {'state': state, 'latest_matches_request': matches,
            'before_count': before['count'], 'after_count': after['count'],
            'completion_authority': False, 'cancellation_authority': False,
            'resubmission_authority': False}
