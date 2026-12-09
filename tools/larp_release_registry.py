"""Reviewed release identities, never inferred from a tag supplied by a profile."""
from dataclasses import dataclass
from types import MappingProxyType

@dataclass(frozen=True)
class Release:
    name:str
    backend:str
    tag:str
    revision:str
    executable_sha256:str
    archive_sha256:str|None
    preload_flush_seconds:int
    reports_writer_backlog:bool
    update_archive_sha256:str|None=None
    complete_nvidia_shadow_pack:bool=False

RELEASES=MappingProxyType({
    'v1.3.0-nvidia':Release('v1.3.0-nvidia','larp-v1.3.0-nvidia','v1.3.0',
        'f2d29fea48a920b608c2e750d25ebfe06e0288c2',
        '486050ec3b81a4688138f298db549116249ffe67e558eeb55b51638903c4115c',
        '4b8e5aa91feb90ff199679624efef402dc9864d11773533fc7d075d734873be7',120,True,
        '19497e9de1002550fe7faa16444a5367b49a94ea1d125d4dc5bb083cf5828841'),
    'v1.1.6':Release('v1.1.6','larp-v1.1.6','v1.1.6',
        'c048b3a54c9539a79e781dd6c46a09a08603256f',
        'ac64bea2f372cd341448e34cf246c9b3773b736fe71b84edc25bdbb9a5673d12',None,10,False),
    'v1.1.11-nvidia':Release('v1.1.11-nvidia','larp-v1.1.11-nvidia','v1.1.11',
        '0ef11a7f9bc6d7fec6b21563cac09da3394b3fbc',
        'f0330fea0e6a19f5d7a4a47bd44bd1f165674face3d86d352c1115620f8e79ee',
        'f17d5e59c9c5f46b2fe37daa29f7a0d4497e6aba1f246c0dc6334a668c217cfb',120,True),
    'v1.1.12-nvidia':Release('v1.1.12-nvidia','larp-v1.1.12-nvidia','v1.1.12',
        '0890fd3009923a129944a3ae8eff21adc47c72c7',
        'e5a98abc22beeed72e20d6fd81410b5b22c1e47bc2357e5b2d26c5064c804b6c',
        '26eab6af6213767b671ca43051541e0bad38ee9a826b1352a8aa4a9d1e2b02bd',120,True,
        '7c3a5dc1af123ed42d7bfe55f67b27d4af1102ba1a86f1ec17cf5b462d757a26',
        complete_nvidia_shadow_pack=True),
    'v1.2.1-nvidia':Release('v1.2.1-nvidia','larp-v1.2.1-nvidia','v1.2.1',
        '2d63cd79f312485381d2c45364ac6eadfc1e4515',
        '62930e267083c96b2f5e7ffcaf282590182edf7240eddc066b4191cf161d8626',
        'feec202e0657f18e2f76f6723fb62e2ae581b36625b145f5bddb6cd85b21e35d',120,True,
        '394d1606125342e898fea04e22cf5ec593ac0cb9103c927d16e6651344e81d45',
        complete_nvidia_shadow_pack=True),
    'v1.2.3-nvidia':Release('v1.2.3-nvidia','larp-v1.2.3-nvidia','v1.2.3',
        'eb85fe362f24b4c7379e20e68ad657e33910d0b6',
        '7f8b3a5d0e84d1d990cdd184ba95ffa207a73ffe53c0cfc7f81663567c301607',
        'fe327978f17801c4fb8e0afb344db21d95fe9382c462578db70c8adf6fd37449',120,True,
        'ff6b23208ea651117d78908fa6c2b6804b7bf2022fe4de68cdccba21e6179aca',
        complete_nvidia_shadow_pack=True),
    'v1.2.4-nvidia':Release('v1.2.4-nvidia','larp-v1.2.4-nvidia','v1.2.4',
        '00af3db58c7dd218888584cac1f94c7232286f49',
        '81c91bd9cb52651537b29d1d1e05b83b15b553514357d7ad21eeed4db2c8f897',
        'fedad17e1312dbd43ced5534c3f766c4b52fd7abc42a477ed6ff1cb60e022f67',120,True,
        '5476a555838c7bf5b4c64cec488a2ce587dc8289485619cf8f6cfadcce96bf65',
        complete_nvidia_shadow_pack=True),
})
ALIASES=MappingProxyType({'v1.1.11':'v1.1.11-nvidia','v1.1.12':'v1.1.12-nvidia','v1.2.1':'v1.2.1-nvidia','v1.2.3':'v1.2.3-nvidia','v1.2.4':'v1.2.4-nvidia','v1.3.0':'v1.3.0-nvidia'})

def get_release(name='v1.1.6'):
    if not isinstance(name,str):raise ValueError('LARP release name must be a reviewed string')
    name=ALIASES.get(name,name)
    try:return RELEASES[name]
    except (KeyError,TypeError):raise ValueError('Unreviewed LARP release/package identity') from None

def profile_release(profile):
    matches=[release for release in RELEASES.values() if release.backend==profile.get('backend')]
    if len(matches)!=1:raise ValueError('Unreviewed LARP backend identity')
    release=matches[0]
    if profile.get('source_revision')!=release.revision:raise ValueError('LARP source revision does not match reviewed release')
    if 'release' in profile and get_release(profile['release'])!=release:raise ValueError('Conflicting LARP release identity')
    return release

def capabilities(release):
    contract=('recorded creations; input hold empty3s; writer queue drains with at least1s observation, maximum120s; reported backlog must be0'
              if release.reports_writer_backlog else
              'recorded creations; input hold empty3s; fixed writer flush sleep10s; no all-file durability proof')
    return {'offline_warm_cli':False,'native_startup_preload':True,'native_preload_contract':contract,
            'native_auto_start':False,'projectmandy_skip_start':'optional integrated PROJECTMANDY_SKIP_START_V1 extension; play only',
            'startup_barrier':'stock input hold plus render-phase pipeline wait','sdk_generated_fps_log_counter':False}
