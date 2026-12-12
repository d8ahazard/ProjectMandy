"""Original native prompt contracts and same-process authored-label handshake.

Interoperability fingerprints only; no text banks, scripts or assets shipped.
The display setter uses a32-bit localization key. The64-bit identity setter is
intentionally absent. Code/marker qualification does not prove live placement.
"""
import json
from pathlib import Path

# Exact original contextual-list path. Attribute37 appends each owned prompt
# outside ordinary control-winner arbitration; the game temporarily replaces
# ordinary contextual entries, rather than increasing a global prompt limit.
# Apply only to a complete, scoped powers set; deletion restores normal selection.
CONTEXTUAL_ATTRIBUTE = 37
CONTEXTUAL_SPANS = (
    ('_UI_PROMPT_SET_ATTRIBUTE',0x450b760,3,83,'71a3832db8e41b124940538ffe7542f050d76c522fe2f91c463affdbf41a56d5'),
    ('prompt-attribute-dispatch',0x450c8b0,None,48,'4736e1b6cb0e58db8f6f27f87d757f0fa22c50b27a0c011f0c19eb0681eea42d'),
    ('prompt-attribute-bit-operation',0x508870,None,123,'8946dab1326dafdb24dcd7630389256de09bd16b5fd9eebbd51ee95c18d9f7a4'),
    ('prompt-contextual-selection',0x6f9d70,None,361,'e1c552fbaeaf7665cfccb05cf1615cef56adb75d93b4d1e312d90a8c06a21372'),
    ('prompt-arbitration-selection',0x6fa6f0,None,1118,'dd943f3a17011f460fcec9d1dfe6638ad1837167d9d49205ffcc4b886a2a8007'),
    ('prompt-arbitration-reason',0x6fcc10,None,27,'0e53c83fd65dd6e96f7512a040c455d22d7a2486c74c5337c5a501afc8a161ea'),
)

SPANS = (
    ('prompt-resource-owner',0xa54d90,None,47,'c7a61eab7387110f5ca5f14baaac5fd18db113dba2e09449ee27f5e988911426'),
    ('prompt-owner-register',0xd3b910,None,49,'7136ff957d0f6035b501476b42e88ce6ae5f844e2815977a54fdce5f59768417'),
    ('prompt-factory-owner-call',0x451d0e4,None,18,'8df4b9c2320d72476f0c2c689aeb081763e73a84afd95cd45b044d8f8b823a2c'),
    ('_UI_PROMPT_SET_TYPE',0x450c050,2,75,'ff500cb59ceba5d58439d98b00058a2d7be79104635d48c67747b632c31e8b98'),
    ('prompt-gameplay-category',0x450c1a0,None,43,'18af7fc0edb9aa6eeab69abb64855b28f63b0fcfadd6983f2ce19fcd4f5712ae'),
    ('prompt-category-filter',0x1f68880,None,192,'46772b8049ad98e8b09585fde720b4609dd43a572317c1ada3ef3b167884cc0b'),
    ('prompt-category-rejection',0x6fa536,None,22,'98408e1f862e57dbb376768151c990082912f04d5e8a5729a06804cb382f4e5a'),

    ('_UI_PROMPT_REGISTER_BEGIN', 0x44FBAD0, 0, 76, 'c4c29ee441a1e907b552fe9575e1015a2eea81b74ad4e3f363edcd91030b4ca7'),
    ('_UI_PROMPT_REGISTER_END', 0x450AED0, 1, 72, '9b00d6132ca9ca8eaa62ef3ad7c6e43f6c5fb003a6311e4ae2e7a246ca763b84'),
    ('_UI_PROMPT_IS_VALID', 0x450B100, 1, 82, '95e3164a27728cb722341a9e21f4d732c82bcffbf017a1ca5ee80182f75fef81'),
    ('_UI_PROMPT_SET_CONTROL_ACTION', 0x450B7C0, 2, 84, 'bac87ad0c91fe313ac38bc12ff64029f2ac74bffa7356d648c786ef01c0e3ae9'),
    ('_UI_PROMPT_SET_STANDARD_MODE', 0x450BEC0, 2, 75, '616dee9e864daba42a4bcc11eb7d1ea921caf1babb926d96694a709d40f445e3'),
    ('_UI_PROMPT_SET_ENABLED', 0x450B8E0, 2, 79, '6e3fdca5dfc2415ffd876743ad8fdf7482b5103d035fa947a2aefef2ddcf5d8e'),
    ('_UI_PROMPT_SET_VISIBLE', 0x450C0F0, 2, 79, '3504db6fcc171298360d5ceb23136e415da127f20c43fe04cf9fd7eb2fb612ed'),
    ('_UI_PROMPT_DELETE', 0x450AE80, 1, 72, '5bb34e9688bde8e9359bf42fea182d3d1c61856ae7b2ce03d348f19481ec6a13'),
    ('_0xD1E3705136AD7FE8', 0x450BF60, 2, 76, '10c0bda005a288ed4f1a481b9a53cebcae73bc2226f873481d4ac20319d523d7'),
    ('prompt-identity', 0x508DB0, None, 25, '40d473fe51965786366fd63a186963b099b3801c9ee0761713fdbcb40685d7b4'),
    ('_0x62CFE87AB90C8339', 0x450BFB0, 2, 75, 'a114633e1e80f46ed0b0bd03c81600c027f2f25e2385a39f55f4225ddb175609'),
    ('prompt-display-text', 0x508EC0, None, 46, '80fca41daacafce73880266dc9b6b447373930940a7c8f117251c387789426f2'),
    ('prompt-display-resolve', 0x22DB6C0, None, 168, '060514581a4b7f1631f65984eeccc82bc3714f2db92b815f30a9b4d01415ce72'),
    ('prompt-entry-reference', 0x1816DD0, None, 79, 'cd74cac380990e27ec9a08bf44f9ef79afbd69318dec1f13ddf1a98400c186eb'),
    ('prompt-display-copy', 0x375DD50, None, 19, 'a8ed765a6bfa4fd9ea133f2bb0a112db687a1e56e33df5bb3f4ea2a3f0d60fdd'),
    ('prompt-owned-string-assignment', 0x79e350, None, 74, '1b5007a1239456f51ca66b4f08c9e25ab2eebd0a36a67942bf39f36e25d51a20'),
    ('prompt-text-lookup-call', 0xC3F5D0, None, 72, '935bdd21fde1b1444fc30bf6cb7b6093be6a4dd5e89c3b5119e496067d1cb7f7'),
    ('prompt-glyph-binding', 0xBB75B0, None, 559, 'a1be7d75fc62591868ce63bc021f3050cf526622e3c10e31538885b084b254c1'),
) + CONTEXTUAL_SPANS

LABEL_KEYS = tuple(range(0x71E00001, 0x71E00012))


def validate_marker(value, pid, created):
    if not isinstance(value, dict):
        raise ValueError('Native prompt labels handshake is missing')
    expected = dict(schema='ProjectMandy.NativePromptLabels', version=1,
                    pid=pid, creation_filetime=created,
                    text_lookup_arity=4, label_version=4, text_copy_version=1)
    for key, item in expected.items():
        actual = value.get(key)
        if type(actual) is not type(item) or actual != item:
            raise ValueError('Native prompt labels handshake differs: ' + key)
    labels = value.get('labels')
    if not isinstance(labels, list) or any(type(key) is not int for key in labels):
        raise ValueError('Native prompt label keys are malformed')
    if len(labels) != len(LABEL_KEYS) or set(labels) != set(LABEL_KEYS):
        raise ValueError('Native prompt authored label table differs')
    return dict(label_version=4, text_lookup_arity=4, text_copy_version=1, label_keys=list(LABEL_KEYS))


def marker(path, pid, created):
    path = Path(path)
    if path.stat().st_size > 8192:
        raise ValueError('Native prompt handshake exceeds bound')
    return validate_marker(json.loads(path.read_text(encoding='utf-8')), pid, created)
