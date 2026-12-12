"""Read-only exact VM dispatch qualification; no claim of ECS worker exclusion."""
import hashlib
from player_transform_qualification import loader_tls_site

SPANS = (
    ('player-vm-native-handler', 0x44fcea0, 124, '83e6397b0e4e40f8db005f2e939be9032dde97bd0874d66aa1950a3dc83b0bfc'),
    ('player-vm-thread-scope', 0x3de2026, 57, 'e346fd1f0f8e7ec216ee45b0925488c653262fc032ccef6c71cd558a6d1de130'),
    ('player-vm-entry', 0x3de2550, 198, '5b3c25a15b9080bb018692d98e44addc1a3ff0c951914fe909acddc8bf1aec58'),
    ('player-vm-dispatch', 0x3de7411, 324, '832f9dd3a75f85ff88145f0b3904f45a25520d5cf4b9834a470636d596d29759'),
    ('player-vm-exit', 0x3de7d66, 37, 'b5f4b3bc397ed2014095520840b9832e4cfeafb53b1e7717e7131efb1acfbec9'),
    ('player-vm-heap-read', 0x671590, 406, '631efd573838505f6daadfe467ef69bb20977e2d68a1a3eab16be75aad90f724'),
    ('player-vm-heap-release', 0x671b00, 525, '96ba31ff137fea2d57f31051da37eeb465195389f07d3cebd4546de5643cc273'),
    ('player-vm-thunk', 0x3de2540, 5, 'ec7d2aa54ab353ae3e298f2752ca2bce4eae1ebdb8c1ddeefde03cd044576859'),
    ('player-vm-heap-enter', 0x644b10, 792, '83e1303a6e2371805d1cf90a94b4fa0128265bca731a4d03ec97d2c83fa40682'),
    ('player-vm-heap-leave', 0x644920, 479, '9b9fa47f1b577dfebcbba0b42a767cd7381cab646652b840d4149e42a414e5d8'),
)
TLS_SITES = {'player-vm-thread-scope': [(15, 0)], 'player-vm-entry': [(119, 0)], 'player-vm-dispatch': [(101, 1), (177, 1), (214, 13)], 'player-vm-heap-read': [(19, 1), (41, 0), (73, 1), (110, 1), (145, 1), (172, 1)], 'player-vm-heap-release': [(18, 1), (40, 0), (72, 1), (104, 0), (183, 1), (238, 1)], 'player-vm-heap-enter': [(24, 2), (54, 1), (137, 1), (159, 0), (191, 1), (227, 1), (252, 1), (451, 1), (514, 1), (541, 0), (591, 1)], 'player-vm-heap-leave': [(19, 2), (51, 0), (103, 1), (130, 0), (167, 2), (207, 1), (240, 1)]}


def verify(reader, title, table, *, evidence=None):
    binding = table.get('natives', {}).get('_CHANGE_PLAYER_TO_PED', {})
    number = lambda value: int(value, 0) if isinstance(value, str) else int(value)
    if number(binding.get('rva', 0)) != 0x44fcea0 or binding.get('args') != 6:
        raise ValueError('Player VM handoff binding differs')
    verified, proofs = [], []
    for name, rva, size, digest in SPANS:
        body = reader.read(title + rva, size)
        if len(body) != size:
            raise ValueError('Player VM body truncated: ' + name)
        canonical = body
        if hashlib.sha256(body).hexdigest() != digest:
            for offset, register in TLS_SITES.get(name, ()):
                high, low = register >> 3, register & 7
                original = bytes((0x65, 0x48 | high << 2, 0x8b, low << 3 | 4, 0x25, 0x58, 0, 0, 0))
                if canonical[offset:offset + 9] == original:
                    continue
                canonical, proof = loader_tls_site(reader, title, canonical, rva=rva, offset=offset, register=register)
                proofs.append(dict(span=name, **proof))
        if hashlib.sha256(canonical).hexdigest() != digest:
            raise ValueError('Player VM body differs outside declared TLS sites: ' + name)
        if reader.read(title + rva, size) != body:
            raise ValueError('Player VM body changed: ' + name)
        verified.append(name)
    if evidence is not None:
        evidence.extend(proofs)
    return verified
