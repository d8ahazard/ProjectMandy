"""Read-only, process-bound qualification for original inventory/vehicle features.

Run after the normal linked-program qualifier. No SDK source, native invocation,
code installation, game catalogue in source, or target-process writes are used.
"""
from __future__ import annotations
import argparse,bisect,hashlib,json,mmap,re,struct
from pathlib import Path
import appearance_live_probe as live
from pm_runtime import private_output
from qualify_trainer import verify_owned_identity
from feature_catalogue import atomic_write
import navigation_qualification
import benchmark_qualification
import weapon_swap_qualification
import trainer_cheat_qualification
import sandbox_qualification
import physics_impulse_qualification
import ped_detach_qualification
import animal_attack_qualification
import animal_combat_qualification
import native_prompt_qualification
import power_contact_qualification
import power_crime_qualification
import reticle_vehicle_entry_qualification
import camera_aim_qualification
import lightning_qualification
import candidate_pair_qualification
import nearby_doors_qualification
import story_stats_qualification
import prop_activation_qualification
import ped_physics_preparation_qualification
import spawn_qualification
import vehicle_hop_qualification
import vehicle_controls_qualification
import player_transform_qualification
import player_handoff_vm_qualification
import animal_loadout_qualification


# The menu uses only the two actors' police counters, awareness and aim reads.
# This independent receipt never grants the private study or task commands.
TRANSFER_READS = tuple(row for row in power_crime_qualification.OBSERVATION + animal_attack_qualification.SPANS
                       if row[0] in {
                           '_0x85BB783A449A3082', 'police-pair-query', '_0xCCDE4ED762A365A5',
                           'police-awareness-query', 'police-awareness-list', '_0x6CD3654A4EA32D06',
                           'police-count-byte', '_0xC6083B9EAAA46238', 'police-incident-query',
                           'police-component-read', 'police-component-map', 'police-incident-slot',
                           'police-slot-index', 'police-slot-key', 'police-incident-resolve',
                           'GET_ENTITY_HEALTH',
                       })

# Keep the study independent of every mutation gate and the animal task contracts.
POLICE_READS = (power_crime_qualification.OBSERVATION + sandbox_qualification.WORLD_TARGET
                + vehicle_hop_qualification.DRIVER
                + tuple(row for row in power_crime_qualification.SPANS + animal_attack_qualification.SPANS
                        if row[0] in {'GET_PLAYER_WANTED_LEVEL','power-wanted-level-read','GET_ENTITY_HEALTH'}))


def prepared_weapon_keys(path):
    """Prepared identities only. This never discovers names or scans a process."""
    path=Path(path)
    if path.stat().st_size>1<<20:raise live.Refusal('Prepared feature catalog exceeds1MiB')
    value=json.loads(path.read_text(encoding='utf-8-sig'))
    if value.get('version')!=1 or value.get('build')!=1794606036 or not isinstance(value.get('entries'),list):
        raise live.Refusal('Prepared feature catalog format differs')
    keys=[];seen=set()
    for row in value['entries']:
        if not isinstance(row,dict):raise live.Refusal('Prepared feature entry must be an object')
        if row.get('kind')!='weapon':continue
        token=row.get('key')
        if not isinstance(token,str) and type(token)is not int:raise live.Refusal('Prepared weapon key must be an identity')
        try:key=int(token,0) if isinstance(token,str) else int(token)
        except (ValueError,TypeError):raise live.Refusal('Prepared weapon identity is invalid') from None
        if not 0<key<=0xffffffff or key in seen or not isinstance(row.get('label'),str) or not row['label'].strip():
            raise live.Refusal('Prepared weapon identity/name is missing or duplicated')
        keys.append(key);seen.add(key)
        if len(keys)>4096:raise live.Refusal('Prepared weapon catalog exceeds its bound')
    if not keys:raise live.Refusal('Prepared weapon catalog is empty')
    return keys


def prepared_audit_keys(path,state):
    """Explicit qualification IDs only; no name/census discovery or authority."""
    prepared=state.get('catalog_preparation')or{}
    installation=prepared.get('installation')or{}
    if (prepared.get('mode')!='qualification' or prepared.get('qualification_session')is not True
        or prepared.get('disposable_data')is not True or prepared.get('trainer_ready')is not False):
        raise live.Refusal('All-discovered identities require an explicit disposable qualification session')
    path=Path(path)
    if path.is_symlink()or path.stat().st_size>1<<20:raise live.Refusal('Prepared audit identity input exceeds its bound')
    value=json.loads(path.read_text(encoding='utf-8-sig'))
    if (value.get('schema')!='ProjectMandy.PreparedWeaponAudit' or value.get('version')!=1
        or value.get('title_sha256')!=live.TITLE_SHA256 or value.get('catalog_id')!=installation.get('generation')
        or value.get('catalog_mode')!='qualification' or value.get('qualification_session')is not True
        or value.get('disposable_data')is not True or value.get('read_only')is not True or value.get('no_mutation_authority')is not True):
        raise live.Refusal('Prepared audit identities do not match the qualification generation')
    rows=value.get('items')
    if not isinstance(rows,list)or not 0<len(rows)<=4096:raise live.Refusal('Prepared audit identity count is empty or unbounded')
    keys=[]
    for row in rows:
        token=row.get('key')if isinstance(row,dict)else None
        if not isinstance(token,str)and type(token)is not int:raise live.Refusal('Prepared audit identity is invalid')
        try:key=int(token,0)if isinstance(token,str)else token
        except ValueError:raise live.Refusal('Prepared audit identity is invalid')from None
        if not 0<key<=0xffffffff or key in keys:raise live.Refusal('Prepared audit identity is duplicated or out of range')
        keys.append(key)
    return keys


def qualification_keys(reader,title,prepared=None,*,audit=None,state=None,capabilities_only=False):
    if capabilities_only:
        if prepared is not None or audit is not None:raise live.Refusal('Capability-only qualification cannot bind or discover catalog IDs')
        return []
    if audit is not None:
        if prepared is not None:raise live.Refusal('Choose ordinary display IDs or qualification audit IDs')
        return prepared_audit_keys(audit,state or{})
    return prepared_weapon_keys(prepared) if prepared is not None else registered_weapons(reader,title)

WRAPPER_SHA='150164cad237c27723b14bcf272282d3985589c14b086a593386ab676783b6b0'
CORE_SHA='af96e9fea6fe99875c76970d2ccc79d5cc05e87efb9ea95edf9bc6abb0f1624a'
# Separately built ScriptHook VI bfb9a3e, source/dependencies/exports reviewed.
# Explicit candidate identity only; all process, title, wrapper and native-span
# proofs below still run. CPU contract tests do not establish live eligibility.
CANDIDATE_CORE_SHA='87e1abe32e89222aacce7343b3e6f565eac00742593dc4b579c39c66debde323'
# Locally reviewed ABI1.11 append-only call-status build. External source and
# 94/626 core checks plus22 status/SEH/nesting checks are retained privately
# with the native-call-status review of 10 December 2026. Existing native
# wrapper, process, signature and per-feature guards remain mandatory below.
CHECKED_STATUS_CORE_SHA='1c5dc934812ec48f8cea85bb2052429bfa30a2eb202001a2ce637276baab71ba'
REVIEWED_CORE_SHAS=frozenset((CORE_SHA,CANDIDATE_CORE_SHA,CHECKED_STATUS_CORE_SHA))
SPAWN_NATIVES={'VI_CREATE_PED_ASYNC':(0x4bc8cf0,14),'VI_CREATE_OBJECT_ASYNC':(0x4c129c0,11),
 'SET_ENTITY_AS_MISSION_ENTITY':(0x3c12f00,4),'DELETE_PED':(0x4bc9280,1),'DELETE_OBJECT':(0x4c12de0,1)}
NATIVES={
 'PLAYER_PED_ID':(0x4504480,0),'DOES_ENTITY_EXIST':(0x3c07510,2),
 'GET_ENTITY_MODEL':(0x3c0a460,2),'GET_ENTITY_COORDS':(0x3c09d00,3),
 'GET_ENTITY_HEADING':(0x3c09ed0,2),'IS_ENTITY_A_VEHICLE':(0x3c0d8e0,2),
 'REQUEST_MODEL':(0x4461060,2),'HAS_MODEL_LOADED':(0x44695e0,1),
 'IS_MODEL_VALID':(0x445f9b0,1),'IS_MODEL_A_VEHICLE':(0x4460540,1),
 'SET_MODEL_AS_NO_LONGER_NEEDED':(0x4460770,1),'IS_WEAPON_VALID':(0x4a8ba90,1),
 'HAS_PED_GOT_WEAPON':(0x4a881d0,5),'SET_CURRENT_PED_WEAPON':(0x4a8eca0,8),
 'GET_CURRENT_PED_WEAPON':(0x4a82950,5),'SET_PED_INTO_VEHICLE':(0x4bf8ea0,5),
 'GET_VEHICLE_PED_IS_USING':(0x4bf5050,3),'VI_GET_PED_VITAL':(0x4bcb960,3),
 'VI_GET_PED_VITAL_MAX':(0x4bcd1b0,3),'VI_SET_PED_VITAL':(0x4bd79e0,4),
 'VI_GIVE_ITEM_TO_PED_ASYNC':(0x4a87f20,10),'VI_CREATE_VEHICLE_ASYNC':(0x4a80260,14),
}
ARMOR_INVENTORY_NATIVES={
 'GET_PLAYER_INDEX':(0x4501320,0),'VI_GET_PLAYER_CHARACTER_HASH':(0x4500a90,1),
 '_INVENTORY_GET_INVENTORY_ID_FROM_PED':(0x3e8a2d0,2),
 'INVENTORY_GET_GUID_FROM_ITEMID':(0x3e8a200,5),'INVENTORY_GET_INVENTORY_ITEM':(0x3e8a4b0,4),
 '_INVENTORY_EQUIP_ITEM_WITH_GUID':(0x3e89dc0,4),
}
WEAPON_AMMO_NATIVES={'GET_PED_AMMO_TYPE_FROM_WEAPON':(0x4a84fb0,3),'GET_PED_AMMO_BY_TYPE':(0x4a84f50,3),'SET_PED_AMMO_BY_TYPE':(0x4a90910,5)}
DAMAGE_NATIVES={'GET_ENTITY_CAN_BE_DAMAGED':(0x3c09b60,2),'SET_ENTITY_CAN_BE_DAMAGED':(0x3c13310,3),'CLEAR_PED_BLOOD_DAMAGE':(0x4bc7ca0,2)}
WEATHER_NATIVES={'SET_RANDOM_WEATHER_TYPE':(0x3e91440,2),'CLEAR_OVERRIDE_WEATHER':(0x3e830b0,0),'CLEAR_WEATHER_TYPE_PERSIST':(0x3e83470,0)}
WEATHER_TYPE_NATIVES={'SET_WEATHER_TYPE':(0x3e920d0,7),'GET_PREV_WEATHER_TYPE_HASH_NAME':(0x3e86ec0,0),'GET_NEXT_WEATHER_TYPE_HASH_NAME':(0x3e86810,0)}
WEATHER_FREEZE_NATIVES={'_SET_WEATHER_TYPE_FROZEN':(0x3e91fc0,1)}
# Classic single-player cheats, in independent proof groups so one changed
# native leaves the others qualified.
CLASSIC_BODY_NATIVES={'SET_PED_CAN_RAGDOLL':(0x4bd83b0,3),'SET_ENTITY_VISIBLE':(0x3c14f80,3),'IS_ENTITY_VISIBLE':(0x3c0e7d0,2),'SET_PED_MOVE_RATE_OVERRIDE':(0x4bd6370,3)}
CLASSIC_IGNORE_NATIVES={'SET_POLICE_IGNORE_PLAYER':(0x3e90ff0,3),'SET_EVERYONE_IGNORE_PLAYER':(0x3e90490,3)}
CLASSIC_WANTED_NATIVES={'_SET_DISABLE_PLAYER_WANTED_LEVEL':(0x3e91860,3),'GET_PLAYER_WANTED_LEVEL':(0x3e885a0,2),'CLEAR_PLAYER_WANTED_LEVEL':(0x3e83400,2),'VI_RAISE_PLAYER_WANTED_LEVEL':(0x3e91db0,3)}
CLASSIC_VEHICLE_NATIVES={'SET_ENTITY_INVINCIBLE':(0x3c14370,3),'SET_VEHICLE_CHEAT_POWER_INCREASE':(0x4a92630,3),'MODIFY_VEHICLE_TOP_SPEED':(0x4a8be20,3)}
CLASSIC_FUEL_NATIVES={'_0x27AF2B2CB362AC7B':(0x4a90d90,3),'_0x6B5AE56CDDA2D72A':(0x4a905b0,3)}
CLASSIC_NOKEY_NATIVES={'SET_VEHICLE_DOORS_LOCKED':(0x4a92fe0,3),'_0xE0EF4FFB6A7C23C7':(0x4a93ea0,3),'_0xEF7185CF3B34C7C6':(0x4a93f00,3)}
CLASSIC_WORLD_NATIVES={'SET_TIME_SCALE':(0x3e91720,1),'SET_WIND_SPEED':(0x3e921a0,1),'SET_CREATE_RANDOM_COPS':(0x4bd5f60,1)}
CLASSIC_CLEAR_NATIVES={'CLEAR_AREA':(0x3e82f40,4)}
CLASSIC_PRECIP_NATIVES={'SET_TRANSITION_TIMECYCLE_MODIFIER':(0x3c16820,2),'SET_TIMECYCLE_MODIFIER_STRENGTH':(0x3c16580,1),'GET_TIMECYCLE_MODIFIER_INDEX':(0x3c0c9d0,0),'CLEAR_TIMECYCLE_MODIFIER':(0x3c066f0,0)}
CLASSIC_GROUPS=[('classic_body',CLASSIC_BODY_NATIVES),('classic_ignore',CLASSIC_IGNORE_NATIVES),('classic_wanted',CLASSIC_WANTED_NATIVES),
                ('classic_vehicle',CLASSIC_VEHICLE_NATIVES),('classic_fuel',CLASSIC_FUEL_NATIVES),('classic_nokey',CLASSIC_NOKEY_NATIVES),
                ('classic_world',CLASSIC_WORLD_NATIVES),('classic_clear',CLASSIC_CLEAR_NATIVES),('classic_precip',CLASSIC_PRECIP_NATIVES)]
# Body shape (method: Modmee, built on KLVS and Z-ROX): entity lookup, its resolver, the body-control setter.
BODY_SHAPE_SPANS=[('body-entity-lookup',0x4d9fa40,27),('body-entity-resolve',0x4d9fa60,119),('body-control-setter',0x4f95310,673)]
# Live money (src/features/wallet_heat_host.cpp): the first 12 bytes of every
# game function it calls, as Kerosene (MIT) src/wallet.cpp records them; the
# host compares the same bytes again before its first call.
WALLET_SPANS=[('wallet-hud',0xb7ca60,12),('wallet-bank',0xb7c910,12),('wallet-stash',0xb7c990,12),('wallet-cash',0xb7c9e0,12),('wallet-total',0xb7ca30,12),
 ('wallet-ready',0x129270,12),('wallet-currency',0x3338d40,12),('wallet-foreach',0x2eb7360,12),('wallet-item-lookup',0x2eb6ca0,12),('wallet-copy16',0x8d04c0,12),
 ('wallet-noop',0x4380,12),('wallet-entity-from-handle',0x50ab0d0,12)]
WALLET_PAY_SPANS=[('wallet-inventory-cash',0xb7ca10,12),('wallet-pay',0x11fc930,12)]
WALLET_BANK_SPANS=[('wallet-new-transaction',0x2ec2410,12),('wallet-find-slots',0x8f8c70,12),('wallet-make-change',0x2eba520,12),('wallet-add-change',0x15a4f20,12),
 ('wallet-free-change',0xbfe920,12),('wallet-commit',0xdaaba0,12),('wallet-free',0x4d9c130,12)]
# Vehicle customisation (Kerosene, MIT). Handlers disassembled offline against build 1794606036.
VEHICLE_MODS_NATIVES={'_0x5F92584040AFFA8B':(0x4a82780,3),'_0xF8D9720AB9633C40':(0x4a7e390,3),'_0xBAF45734DD937C4E':(0x4a8cf40,3)}
VEHICLE_PRESETS_NATIVES={'_0xC16C62D9131B10A7':(0x4a85620,3),'_0x6641A3E95C5A9BCF':(0x4a7e950,3)}
# 0xF8608BD96BB7A1E7 (nitrous level) is mislabelled SET_NEXT_DESIRED_MOVE_STATE in the binding table.
VEHICLE_NITROUS_NATIVES={'_0xCAC43A3DF62352DD':(0x4a88170,2),'SET_NEXT_DESIRED_MOVE_STATE':(0x4a907b0,3)}
RUNTIME_CLOCK_NATIVES={'GET_GAME_TIMER':(0x3e85810,0),'GET_CLOCK_HOURS':(0x3cd0e10,0),'GET_CLOCK_MINUTES':(0x3cd0e60,0)}
# The complete caller contains loader-rewritten TLS reads. These two exact
# critical spans prove its delta/sign branch and both reason/call pairs without
# treating a loader rewrite outside that policy as a changed transaction policy.
AMMO_TARGET_POLICY_SPANS=[
 ('ammo-target-decrease-policy',0x11fc794,None,49,'083f7b2c204370f7847d4b1286f5a3373bdaf4a0b5af2ab06a0ae7fd8a01a190'),
 ('ammo-target-increase-policy',0x11fc80f,None,38,'e1ef923cd97f00ed126076676bc583f8c2765c479bd0cb88fc8868abac2b9da6'),
]
ARMOR_EQUIP_REASON_POLICY=('armor-equip-reason-policy',0x2f8031c,None,27,'e7cbc297c5cc738757210310e35d37b315beab1db34d910b4f1c88d4a7a4686b')
TASK_FAULT_SPAN=('task-fault-id',0x3de0560,8,'a2fcbfeda803c07624a14c8cac106fc9e9e7453cfb48820c57e00eefe72c406d')
VEHICLE_CONTEXT_SPANS=[
 ('vehicle-creation-command',0x4ab82c0,None,807,'a3eea5fb1d999b67df7542aa0e9c2b5cfd8527d4ddfe1bf56c4de15b49a9ada8'),
 ('vehicle-owner-callback',0x4ab8e10,None,79,'432402ae1e6a560244bfb05c78a409741a508237ef9ce74d489344c4a1e064e0'),
]
WEAPON_SELECTION_SPANS=[
 ('weapon-selection-query',0x213ccd0,None,356,'f48d3576c7efc03204cd0a7fa5eda6ec3bbc820dd41a6b30164c60d436f64c8a'),
 ('weapon-selection-command',0x4aa2f10,None,591,'7e920d2a0132881f4bc9b078988dbd3e35468f1cd72bde564bea5ea5e9ca35be'),
]

def optional_native_proof(reader,title,table,spans):
    proof=[]
    for name,rva,cells,length,sha in spans:
        if cells is not None:
            value=table.get('natives',{}).get(name,{})
            if int(value.get('rva','0'),0)!=rva or value.get('args')!=cells:raise live.Refusal('Optional feature binding differs: '+name)
        raw=reader.read(title+rva,length)
        if hashlib.sha256(raw).hexdigest()!=sha or reader.read(title+rva,length)!=raw:raise live.Refusal('Optional feature code differs or changed: '+name)
        proof.append(name)
    return proof

def ammo_profiles(reader,title,table,native_spans):
    natives=optional_native_proof(reader,title,table,native_spans)
    policy=optional_native_proof(reader,title,table,AMMO_TARGET_POLICY_SPANS)
    # Preserve the receipt's existing canonical policy capability only after
    # independently verifying BOTH direction-specific policy spans.
    return natives+['ammo-absolute-target-policy'],policy
ARMOR_PART_SPANS=[
 ('armor-reflection-registration',0x596a020,77,'917ce3f977adf9414462590d76696b8a62bf2d68880c093613797f66b5dc29c3'),
 ('armor-placement-constructor',0x4bb7960,45,'5c07629c95770ecb2cc1ce9130cc33dedc8cb46cf9c81e88fbdfb08b926a70ac'),
 ('armor-part-initializer',0x13adb60,17,'58f670b5845ae7eaae4470f2884d9b8141dbbc05e3250efae1ef2746740a0274'),
 ('armor-part-getter',0x2b84b60,61,'142d34bc7955ac003e8d04b84b62b07f2d9ef89b4ad298ed74827765e671f8f6'),
 ('armor-part-setter',0x2b84ba0,206,'11de69875be6c52a49c9bc0ae477cc8398fe3f8ee710116dae2336132cbfd23b'),
]
ARMOR_PROFILE_SPANS=[
 ('armor-condition-wrapper',0x3e8c160,96,'a4b4bb4086b3da825553a7253d9bf3aa3231ea5b3f679c402b24620bf18606a3'),
 ('armor-condition-engine',0x3ea02f0,108,'5705398d01b9bfa5cca8fbb65f380b5ab0eb59f994df995e3abb208a1b5437fe'),
 ('armor-profile-wrapper',0x4bd7960,113,'8bf708435f01a1a8dd83f12627b845a3642667166da0715afb66c21c227d2a1c'),
 ('armor-profile-engine',0x4be2560,140,'bf2bf5b046b8ec2c5a0ccb003f930464355de38e40021a0ea2b792552531f63d'),
 ('armor-profile-accessor',0x5049640,256,'3e8a2699f8b0070f21d9785352db813e6949667f1663ec1708c42c8609186ceb'),
]

def armor_profile_recipe(reader,title):
    observed=[]
    def record(root,key):
        header=reader.read(title+root,16);observed.append((title+root,header))
        count,pointer=live.u32(header),live.u64(header,8)
        if not count or count>8192 or count&(count-1):raise live.Refusal('Armor profile registry unavailable or unbounded')
        groups=reader.read(pointer,count*400);observed.append((pointer,groups));hits=[]
        for group in range(count):
            at=group*400
            for slot in range(16):
                row=at+16+slot*24
                if groups[at+slot]==key&127 and live.u32(groups,row)==key:
                    probe=(key>>7)&(count-1)
                    for _ in range(count):
                        if probe==group:break
                        if 128 in groups[probe*400:probe*400+16]:raise live.Refusal('Armor registry key is not lookup-reachable')
                        probe=(probe+1)&(count-1)
                    hits.append(groups[row:row+24])
        if len(hits)!=1:raise live.Refusal('Expected unique actual armor profile/definition')
        return hits[0]
    profile=record(0x7bdcfd0,0xa15c4005)
    if live.u32(profile,12)!=1 or not 1<=live.u32(profile,8)<=128:raise live.Refusal('Measured armor profile definition list differs')
    definitions=reader.read(live.u64(profile,16),4);observed.append((live.u64(profile,16),definitions))
    if live.u32(definitions)!=0x26444f04:raise live.Refusal('Measured armor profile definition key differs')
    definition=record(0x7bdcfe0,0x26444f04)
    if live.u32(definition,4)!=1 or struct.unpack_from('<f',definition,12)[0]!=150 or live.u32(definition,16)!=0xf8bb65be or live.u32(definition,20)!=0x1868c65d:
        raise live.Refusal('Measured armor pool/capacity/category/condition differs')
    if any(reader.read(at,len(raw))!=raw for at,raw in observed):raise live.Refusal('Armor profile registry changed during qualification')
    return True

def armor_profile_proof(reader,title,native_table):
    for name,rva in [('_0xEF6490AA6C162BBA',0x3e8c160),('_0x3A50383585BB93AA',0x4bd7960)]:
        binding=native_table.get('natives',{}).get(name)
        if not binding or int(binding['rva'],0)!=rva or binding['args']!=3:raise live.Refusal('Armor profile native binding differs: '+name)
    proof=[]
    for name,rva,length,sha in ARMOR_PROFILE_SPANS:
        if hashlib.sha256(reader.read(title+rva,length)).hexdigest()!=sha:raise live.Refusal('Armor profile mapped function differs: '+name)
        proof.append(name)
    armor_profile_recipe(reader,title);proof.append('armor-profile-recipe');return proof

def task_metadata(reader,types,token,name,layout):
    address=types+token*136;record=reader.read(address,136)
    parent=reader.read(live.u64(record,0x20),136)
    if (live.u32(record,0x18)!=name or live.u32(record,0x1c)!=token
        or live.u32(record,0x34)!=0x8000002f or live.u32(record,0x70)!=layout
        or live.u32(parent,0x18)!=0x478e07d0 or live.u32(parent,0x1c)!=0x8000002e):
        raise live.Refusal('Closed feature Task metadata mismatch')
    return address

def registered_weapons(reader,title):
    # Independently measured IS_WEAPON_VALID ->81790, before optional inheritance fallback.
    root=live.u64(reader.read(title+0xa922fc0,8));base=live.u64(reader.read(title+0xab83ec0,8))
    header=reader.read(root,40);count=live.u32(header,0x14);array=live.u64(header,0x18)
    if not 0<count<=4096:
        raise live.Refusal('Weapon catalogue is not linked or exceeds bound')
    slots=reader.read(array,count*4);keys=[]
    for i in range(count):
        relative=live.u32(slots,i*4)
        if not relative:
            raise live.Refusal('Null registered weapon record')
        key=live.u32(reader.read(base+relative,0x24),0x20)
        if not key or key in keys:
            raise live.Refusal('Invalid/duplicate registered weapon key')
        keys.append(key)
    if reader.read(root,40)!=header or reader.read(array,count*4)!=slots:
        raise live.Refusal('Weapon catalogue changed during capture')
    return keys

def registered_weapon_groups(reader,title,keys):
    """Read the exact GET_WEAPONTYPE_GROUP registry/info/definition chain."""
    root=live.u64(reader.read(title+0xa922fc0,8));base=live.u64(reader.read(title+0xab83ec0,8))
    header=reader.read(root,40);count=live.u32(header,0x14);array=live.u64(header,0x18)
    if count!=len(keys) or not 0<count<=4096:raise live.Refusal('Weapon group registry changed')
    slots=reader.read(array,count*4);rows=[]
    def pointer(address):
        if not 0x10000<=address<0x800000000000:raise live.Refusal('Weapon group pointer is invalid')
        return address
    for i,key in enumerate(keys):
        record_at=pointer(base+live.u32(slots,i*4));record=reader.read(record_at,0x30)
        if live.u32(record,0x20)!=key:raise live.Refusal('Weapon key changed during group lookup')
        info=live.u64(record,0x28)
        if not info:
            rows.append(dict(key=f'0x{key:08X}',group_key='0x00000000',group_basis='registered entry has no weapon-info group'));continue
        info_data=reader.read(pointer(info),0x18);definition=pointer(live.u64(info_data,0x10))
        group=reader.read(definition+0x2c,4)
        if reader.read(record_at,0x30)!=record or reader.read(info,0x18)!=info_data or reader.read(definition+0x2c,4)!=group:raise live.Refusal('Weapon group chain changed')
        rows.append(dict(key=f'0x{key:08X}',group_key=f'0x{live.u32(group):08X}',group_basis='GET_WEAPONTYPE_GROUP registry/info/definition chain'))
    if reader.read(root,40)!=header or reader.read(array,count*4)!=slots:raise live.Refusal('Weapon registry changed after group lookup')
    return rows

def original_spans(exe,bindings=None,extras=None):
    if bindings is None:bindings=NATIVES
    if extras is None:extras=[('weapon-registry',0x81790,285),('item-int-writer',0x192e19b,60)]
    with exe.open('rb') as file,mmap.mmap(file.fileno(),0,access=mmap.ACCESS_READ) as data:
        pe=live.u32(data,0x3c);opt=pe+24;sections=[]
        for i in range(struct.unpack_from('<H',data,pe+6)[0]):
            at=opt+struct.unpack_from('<H',data,pe+20)[0]+i*40
            _,rva,size,offset=struct.unpack_from('<IIII',data,at+8);sections.append((rva,size,offset))
        def offset(rva):
            for start,size,raw in sections:
                if start<=rva<start+size:return raw+rva-start
            raise live.Refusal('Native RVA not file-backed')
        er,size=struct.unpack_from('<II',data,opt+112+24);at=offset(er)
        functions=sorted(struct.unpack_from('<III',data,at+i)[:2] for i in range(0,size,12));starts=[x[0] for x in functions]
        spans=[]
        for name,(rva,argc) in bindings.items():
            i=bisect.bisect_left(starts,rva)
            if i>=len(functions) or functions[i][0]!=rva or not 0<functions[i][1]-rva<=2048:
                raise live.Refusal('Unbounded/missing native function')
            length=functions[i][1]-rva;spans.append((name,rva,argc,length,hashlib.sha256(data[offset(rva):offset(rva)+length]).hexdigest()))
        for name,rva,length in extras:
            spans.append((name,rva,None,length,hashlib.sha256(data[offset(rva):offset(rva)+length]).hexdigest()))
        return spans

def armor_profiles(reader,title,native_table,inventory_spans):
    inventory=[]
    for name,rva,argc,length,sha in inventory_spans:
        binding=native_table.get('natives',{}).get(name)
        if not binding or int(binding['rva'],0)!=rva or binding['args']!=argc:
            raise live.Refusal('Owned armor native binding differs: '+name)
        if hashlib.sha256(reader.read(title+rva,length)).hexdigest()!=sha:
            raise live.Refusal('Owned armor mapped wrapper differs: '+name)
        inventory.append(name)
    parts=[]
    for name,rva,length,sha in ARMOR_PART_SPANS:
        if hashlib.sha256(reader.read(title+rva,length)).hexdigest()!=sha:
            raise live.Refusal('ArmorParts reflection/producer mapping differs: '+name)
        parts.append(name)
    if live.u32(reader.read(title+0x6dd56a0,4))!=0xb8b2adb0:
        raise live.Refusal('Actual CArmourPart reflection type differs')
    parts.append('armor-reflection-type')
    return inventory,parts

def inspect(reader,program,title,native_table,spans):
    header=reader.read(program,0x150)
    if (live.u32(header,0x10)!=0x48391b87 or struct.unpack_from('<H',header,0x18)[0]!=111
        or live.u32(header,0xf8)!=0x30528 or live.u32(header,0x2c)!=4028
        or live.u64(reader.read(title+0x98c1810,8))!=title):
        raise live.Refusal('Unsupported feature program/native-base profile')
    code=live.u64(header,0xe8);types=live.u64(header,0x30)
    if hashlib.sha256(reader.read(code+0x1395c,32)).hexdigest()!=WRAPPER_SHA:
        raise live.Refusal('Native program fingerprint mismatch')
    item=task_metadata(reader,types,0x8c4,0xf5e9331b,0x04030018)
    vehicle=task_metadata(reader,types,0xafa,0xdc358b8f,0x00030020)
    verified=[]
    for name,rva,argc,length,sha in spans:
        if name in NATIVES:
            binding=native_table.get('natives',{}).get(name)
            if not binding or int(binding['rva'],0)!=rva or binding['args']!=argc:
                raise live.Refusal('Current host native binding differs: '+name)
        if hashlib.sha256(reader.read(title+rva,length)).hexdigest()!=sha:
            raise live.Refusal('Mapped feature function fingerprint differs: '+name)
        verified.append(name)
    return dict(native_program_address=str(program),title_base=str(title),item_task_type_address=str(item),vehicle_task_type_address=str(vehicle),verified_spans=verified)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--state',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--capabilities-only',action='store_true');p.add_argument('--weapon-capture',type=Path);p.add_argument('--prepared-catalog',type=Path);p.add_argument('--prepared-audit',type=Path);p.add_argument('--exe',type=Path,required=True);p.add_argument('--item-candidate',action='store_true');p.add_argument('--vehicle-candidate',action='store_true');p.add_argument('--weapon-swap-candidate',action='store_true');p.add_argument('--animal-loadout-models',type=Path);p.add_argument('--animal-loadout-psin',type=Path);p.add_argument('--animal-loadout-xml',type=Path);p.add_argument('--animal-model-index',type=Path);args=p.parse_args()
    try:
        args.out=private_output(args.out)
        if args.weapon_capture:args.weapon_capture=private_output(args.weapon_capture)
    except ValueError as error:raise live.Refusal(str(error)) from None
    if args.capabilities_only and (args.prepared_catalog or args.prepared_audit or args.weapon_capture):raise live.Refusal('Capability-only qualification cannot discover or replace catalogs')
    if args.prepared_catalog and args.prepared_audit:raise live.Refusal('Choose one prepared identity source')
    if (args.prepared_catalog or args.prepared_audit) and args.weapon_capture:raise live.Refusal('Prepared catalog binding cannot perform a discovery capture')
    state=json.loads(args.state.read_text(encoding='utf-8-sig'));home=args.state.parent/'shvi';prior=json.loads((home/'appearance_qualification.json').read_text(encoding='utf-8-sig'))
    if (not prior.get('qualified') or prior.get('pid')!=state['pid'] or int(prior.get('creation_filetime',0))!=int(state['identity']['created']) or prior.get('title_sha256')!=live.TITLE_SHA256):raise live.Refusal('Current process appearance qualification is required first')
    core=Path(state['native_environment']['VICTORY_LOAD_DLLS'].split(';',1)[0])
    core_sha=hashlib.sha256(core.read_bytes()).hexdigest()
    if core_sha not in REVIEWED_CORE_SHAS:raise live.Refusal('Feature wrapper profile requires its reviewed external core')
    verify_owned_identity(state);log=(home/'shvi.log').read_text(encoding='utf-8',errors='replace')
    if len(log)>8<<20:raise live.Refusal('Log bound exceeded')
    programs=set(int(x,16) for x in re.findall(r'script linked ([0-9A-Fa-f]+) name 0x48391B87\b',log))
    if len(programs)!=1:raise live.Refusal('Unique linked native program is required')
    size,tails=live.profile(args.exe);spans=original_spans(args.exe);armor_spans=original_spans(args.exe,ARMOR_INVENTORY_NATIVES,[]);ammo_spans=original_spans(args.exe,WEAPON_AMMO_NATIVES,[]);clock_spans=original_spans(args.exe,RUNTIME_CLOCK_NATIVES,[('runtime-timer-read',0x5f2ef0,7)]);damage_spans=original_spans(args.exe,DAMAGE_NATIVES,[]);weather_spans=original_spans(args.exe,WEATHER_NATIVES,[]);weather_type_spans=original_spans(args.exe,WEATHER_TYPE_NATIVES,[]);weather_freeze_spans=original_spans(args.exe,WEATHER_FREEZE_NATIVES,[]);classic_spans=[(label,original_spans(args.exe,natives,[])) for label,natives in CLASSIC_GROUPS];body_shape_spans=original_spans(args.exe,{},BODY_SHAPE_SPANS);vehicle_mods_spans=original_spans(args.exe,VEHICLE_MODS_NATIVES,[]);vehicle_presets_spans=original_spans(args.exe,VEHICLE_PRESETS_NATIVES,[]);vehicle_nitrous_spans=original_spans(args.exe,VEHICLE_NITROUS_NATIVES,[]);process=live.Process(state)
    wallet_spans=original_spans(args.exe,{},WALLET_SPANS);wallet_pay_spans=original_spans(args.exe,{},WALLET_PAY_SPANS);wallet_bank_spans=original_spans(args.exe,{},WALLET_BANK_SPANS)
    try:
        reader=live.BudgetReader(process.read,8<<20,8192);title=live.find_title(reader,process,args.state,size,tails)
        native_table=json.loads((home/'natives/1794606036.json').read_text(encoding='utf-8-sig'))
        program=programs.pop()
        result=inspect(reader,program,title,native_table,spans);keys=qualification_keys(reader,title,args.prepared_catalog,audit=args.prepared_audit,state=state,capabilities_only=args.capabilities_only);result.update(capabilities_only=args.capabilities_only,catalog_binding_only=bool(args.prepared_catalog or args.prepared_audit),prepared_weapon_count=len(keys) if args.prepared_catalog or args.prepared_audit else 0)
        result.update(qualified=True,pid=state['pid'],creation_filetime=str(state['identity']['created']),game_build=1794606036,title_sha256=live.TITLE_SHA256,core_sha256=core_sha,image_bytes=size,native_profile_verified=True,item_candidate=args.item_candidate,vehicle_candidate=args.vehicle_candidate,armor_index_verified=False,armor_index=None,armor_model='0',read_only=True,release_qualified=False,visual_verified=False)
        result.update(armor_inventory_candidate=False,armor_parts_verified=False,armor_inventory_spans=[],armor_inventory_policy_spans=[],armor_parts_spans=[],armor_profile_candidate=False,armor_profile_spans=[])
        result.update(navigation_profile_verified=False,navigation_spans=[])
        weapon_rows=[dict(key=f'0x{key:08X}') for key in keys]
        for label,optional in [('weapon_groups',trainer_cheat_qualification.WEAPON_GROUP_SPANS),('no_reload',trainer_cheat_qualification.NO_RELOAD_SPANS),('stamina',trainer_cheat_qualification.STAMINA_SPANS)]:
            result[label+'_verified']=False;result[label+'_spans']=[]
            try:
                result[label+'_spans']=optional_native_proof(reader,title,native_table,optional)
                if label=='weapon_groups' and not args.capabilities_only and args.prepared_catalog is None and args.prepared_audit is None:weapon_rows=registered_weapon_groups(reader,title,keys)
                result[label+'_verified']=True
            except live.Refusal as error:result[label+'_reason']=str(error)
        try:result.update(navigation_spans=navigation_qualification.verify_navigation(reader,title,native_table),navigation_profile_verified=True)
        except (ValueError,live.Refusal) as error:result['navigation_reason']=str(error)
        result.update(freeze_owner_context_verified=False,freeze_owner_context_spans=[])
        try:result.update(freeze_owner_context_spans=navigation_qualification.verify_owner(reader,title,native_table),freeze_owner_context_verified=True)
        except (ValueError,live.Refusal) as error:result['freeze_owner_context_reason']=str(error)
        result.update(freeze_owner_lookup_verified=False,freeze_owner_lookup_spans=[])
        try:result.update(freeze_owner_lookup_spans=navigation_qualification.verify_owner(reader,title,native_table,native_spans=(),internal_spans=navigation_qualification.OWNER_LOOKUP_SPANS),freeze_owner_lookup_verified=True)
        except (ValueError,live.Refusal) as error:result['freeze_owner_lookup_reason']=str(error)
        result.update(benchmark_native_verified=False,benchmark_spans=[])
        try:result.update(benchmark_spans=benchmark_qualification.verify(reader,title,native_table),benchmark_native_verified=True)
        except (ValueError,live.Refusal) as error:result['benchmark_reason']=str(error)
        for label,spans in [('sandbox_motion',sandbox_qualification.MOTION),
                            ('sandbox_collision',sandbox_qualification.COLLISION),
                            ('sandbox_camera',sandbox_qualification.CAMERA),
                            ('sandbox_targeting',sandbox_qualification.TARGET),
                            ('sandbox_world_targets',sandbox_qualification.WORLD_TARGET),
                            ('sandbox_velocity',sandbox_qualification.VELOCITY),
                            ('sandbox_camera_ray',sandbox_qualification.CAMERA_RAY),
                            ('sandbox_physics_targets',sandbox_qualification.PHYSICS_TARGETS),
                            ('sandbox_rendered_view',sandbox_qualification.RENDERED_VIEW),
                            ('physics_impulse',physics_impulse_qualification.SPANS),
                            ('ped_physics_preparation',ped_physics_preparation_qualification.SPANS),
                            ('ped_detach',ped_detach_qualification.SPANS),
                            ('prop_activation',prop_activation_qualification.SPANS),
                            ('nearby_doors',nearby_doors_qualification.SPANS),
                            ('criminal_profile',story_stats_qualification.CRIMINAL),
                            ('relationship',story_stats_qualification.RELATIONSHIP),
                            ('training_levels',story_stats_qualification.TRAINING),
                            ('power_contact',power_contact_qualification.SPANS),
                            ('power_crime',power_crime_qualification.SPANS),
                            ('reticle_vehicle_entry',reticle_vehicle_entry_qualification.SPANS),
                            ('camera_aim',camera_aim_qualification.SPANS),
                            ('lightning',lightning_qualification.SPANS),
                            ('candidate_pair',candidate_pair_qualification.SPANS),
                            ('animal_attack',animal_attack_qualification.SPANS),
                            ('animal_combat',animal_combat_qualification.SPANS),
                            ('native_prompts',native_prompt_qualification.SPANS),
                            ('super_jump',sandbox_qualification.SUPER_JUMP),
                            ('flight_pose',sandbox_qualification.FLIGHT_POSE),
                            ('flight_frame',sandbox_qualification.FLIGHT_FRAME),
                            ('vehicle_hop',vehicle_hop_qualification.SPANS),
                            ('vehicle_repair',vehicle_controls_qualification.REPAIR),
                            ('vehicle_upright',vehicle_controls_qualification.UPRIGHT),
                            ('vehicle_boost',vehicle_controls_qualification.BOOST),
                            ('vehicle_clean',vehicle_controls_qualification.CLEAN),
                            ('player_transform',player_transform_qualification.SPANS),
                            ('player_observation',player_transform_qualification.OBSERVATION_SPANS),
                            ('player_recreation',player_transform_qualification.RECREATION_SPANS),
                            ('player_handoff_vm',player_handoff_vm_qualification.SPANS)]:
            result[label+'_verified']=False;result[label+'_spans']=[]
            try:
                if label=='reticle_vehicle_entry':
                    tls_evidence=[]
                    result[label+'_spans']=reticle_vehicle_entry_qualification.verify(reader,title,native_table,evidence=tls_evidence)
                    result['reticle_vehicle_entry_tls_translation']=tls_evidence
                elif label=='power_crime':
                    tls_evidence=[]
                    result[label+'_spans']=power_crime_qualification.verify(reader,title,native_table,evidence=tls_evidence)
                    result['power_crime_tls_translation']=tls_evidence
                elif label=='player_handoff_vm':
                    tls_evidence=[]
                    result[label+'_spans']=player_handoff_vm_qualification.verify(reader,title,native_table,evidence=tls_evidence)
                    result['player_handoff_vm_tls_translation']=tls_evidence
                elif label=='player_recreation':
                    tls_evidence=[]
                    result[label+'_spans']=player_transform_qualification.verify_recreation(reader,title,native_table,evidence=tls_evidence)
                    result['player_recreation_tls_translation']=tls_evidence
                else:
                    module={'ped_detach':ped_detach_qualification,'prop_activation':prop_activation_qualification,'ped_physics_preparation':ped_physics_preparation_qualification,'animal_combat':animal_combat_qualification,'camera_aim':camera_aim_qualification}.get(label)
                    tls_evidence=[]
                    result[label+'_spans']=sandbox_qualification.verify(reader,title,native_table,spans,tls_sites=getattr(module,'TLS_SITES',None),evidence=tls_evidence)
                    if tls_evidence:result[label+'_tls_translation']=tls_evidence
                result[label+'_verified']=True
            except (ValueError,live.Refusal) as error:result[label+'_reason']=str(error)
        result['native_prompt_labels_verified']=False
        if result.get('native_prompts_verified'):
            try:
                result['native_prompt_labels']=native_prompt_qualification.marker(home/'projectmandy-native-prompts.json',state['pid'],int(state['identity']['created']))
                result['native_prompt_labels_verified']=True
            except (OSError,ValueError) as error:result['native_prompt_labels_reason']=str(error)
        for kind,native_name in [('ped','VI_CREATE_PED_ASYNC'),('object','VI_CREATE_OBJECT_ASYNC')]:
            label='spawn_'+kind;result[label+'_verified']=False;result[label+'_spans']=[]
            try:
                native_proof=optional_native_proof(reader,title,native_table,original_spans(args.exe,{native_name:SPAWN_NATIVES[native_name]},[]))
                wrapper=spawn_qualification.qualify_wrapper(reader,program,kind,SPAWN_NATIVES[native_name][0])
                if not wrapper.get('wrapper_verified') or not wrapper.get('task_result_verified'):
                    raise live.Refusal('Creation wrapper result type is not qualified')
                result[label+'_verified']=True;result[label+'_spans']=native_proof+[kind+'-script-wrapper'];result[label+'_wrapper']=wrapper
                result[label+'_task_type_address']=wrapper['entity_task_type']
            except (ValueError,live.Refusal) as error:result[label+'_reason']=str(error)
        result['spawn_cleanup_verified']=False;result['spawn_cleanup_spans']=[]
        try:
            cleanup={name:binding for name,binding in SPAWN_NATIVES.items() if name not in ('VI_CREATE_PED_ASYNC','VI_CREATE_OBJECT_ASYNC')}
            result['spawn_cleanup_spans']=optional_native_proof(reader,title,native_table,original_spans(args.exe,cleanup,[]));result['spawn_cleanup_verified']=True
        except (ValueError,live.Refusal) as error:result['spawn_cleanup_reason']=str(error)
        result.update(weapon_ammo_verified=False,weapon_ammo_spans=[],task_fault_id_verified=False,task_fault_spans=[])
        result.update(weapon_selection_verified=False,weapon_selection_spans=[])
        result.update(weapon_swap_candidate=False,weapon_swap_spans=[],weapon_carry_rules=[])
        if args.weapon_swap_candidate and not args.capabilities_only:
            try:
                swap_spans,carry_rules=weapon_swap_qualification.verify(reader,title,native_table,keys,optional_native_proof)
                result.update(weapon_swap_candidate=False,weapon_swap_static_contract=True,weapon_swap_spans=swap_spans,weapon_carry_rules=carry_rules,
                              weapon_swap_reason='Unavailable: live removal transaction processed without removing the captured old GUID; no replacement grant permitted')
            except live.Refusal as error:result['weapon_swap_reason']=str(error)
        for label,optional in [('player_damage',damage_spans),('weather',weather_spans),('weather_type',weather_type_spans),('weather_freeze',weather_freeze_spans),('body_shape',body_shape_spans),('vehicle_mods',vehicle_mods_spans),('vehicle_presets',vehicle_presets_spans),('vehicle_nitrous',vehicle_nitrous_spans)]+classic_spans:
            result[label+'_verified']=False;result[label+'_spans']=[]
            try:result[label+'_spans']=optional_native_proof(reader,title,native_table,optional);result[label+'_verified']=True
            except live.Refusal as error:result[label+'_reason']=str(error)
        for label,optional in [('wallet',wallet_spans),('wallet_pay',wallet_pay_spans),('wallet_bank',wallet_bank_spans)]:
            result[label+'_verified']=False;result[label+'_spans']=[]
            try:result[label+'_spans']=optional_native_proof(reader,title,native_table,optional);result[label+'_verified']=True
            except live.Refusal as error:result[label+'_reason']=str(error)
        # Heat calls no game code and finds its records by content; this
        # receipt's live title identity is its build proof.
        result['heat_records_verified']=True
        result.update(runtime_clock_verified=False,runtime_clock_spans=[])
        try:result.update(runtime_clock_spans=optional_native_proof(reader,title,native_table,clock_spans),runtime_clock_verified=True)
        except live.Refusal as error:result['runtime_clock_reason']=str(error)
        try:result.update(weapon_selection_spans=optional_native_proof(reader,title,native_table,WEAPON_SELECTION_SPANS),weapon_selection_verified=True)
        except live.Refusal as error:result['weapon_selection_reason']=str(error)
        result.update(vehicle_context_verified=False,vehicle_context_spans=[],vehicle_context_mode='owner-independent-candidate',vehicle_context_visual_verified=False)
        try:result.update(vehicle_context_spans=optional_native_proof(reader,title,native_table,VEHICLE_CONTEXT_SPANS),vehicle_context_verified=args.vehicle_candidate)
        except live.Refusal as error:result['vehicle_context_reason']=str(error)
        try:
            ammo_native_proof,ammo_policy_proof=ammo_profiles(reader,title,native_table,ammo_spans)
            result.update(weapon_ammo_spans=ammo_native_proof,weapon_ammo_policy_spans=ammo_policy_proof,weapon_ammo_verified=True)
        except live.Refusal as error:result['weapon_ammo_reason']=str(error)
        try:result.update(task_fault_spans=optional_native_proof(reader,title,native_table,[(TASK_FAULT_SPAN[0],TASK_FAULT_SPAN[1],None,TASK_FAULT_SPAN[2],TASK_FAULT_SPAN[3])]),task_fault_id_verified=True)
        except live.Refusal as error:result['task_fault_reason']=str(error)
        try:
            inventory,parts=armor_profiles(reader,title,native_table,armor_spans)
            result.update(armor_parts_verified=True,armor_inventory_spans=inventory,armor_parts_spans=parts)
            result.update(armor_inventory_policy_spans=optional_native_proof(reader,title,native_table,[ARMOR_EQUIP_REASON_POLICY]),armor_inventory_candidate=args.item_candidate)
        except live.Refusal as error:result['armor_profile_reason']=str(error)
        if result['armor_parts_verified']:
            try:result.update(armor_profile_spans=armor_profile_proof(reader,title,native_table),armor_profile_candidate=args.item_candidate)
            except live.Refusal as error:result['armor_profile_fallback_reason']=str(error)
        result.update(heat_transfer_reads_verified=False, heat_transfer_reads_spans=[])
        try:
            transfer_reader = live.BudgetReader(process.read, 65536, 128)
            result['heat_transfer_reads_spans'] = sandbox_qualification.verify(transfer_reader, title, native_table, TRANSFER_READS)
            result['heat_transfer_reads_verified'] = True
        except (ValueError, live.Refusal) as error:
            result['heat_transfer_reads_reason'] = str(error)
        result.update(incident_report_verified=False, incident_report_spans=[])
        try:
            report_reader = live.BudgetReader(process.read, 65536, 128)
            result['incident_report_spans'] = sandbox_qualification.verify(
                report_reader, title, native_table, power_crime_qualification.INCIDENT_REPORT)
            result['incident_report_verified'] = True
        except (ValueError, live.Refusal) as error:
            result['incident_report_reason'] = str(error)
        result.update(conflict_reads_verified=False, conflict_reads_spans=[])
        try:
            result['conflict_reads_spans'] = sandbox_qualification.verify(
                live.BudgetReader(process.read, 65536, 128), title, native_table, power_crime_qualification.CONFLICT_READS,
                tls_sites=power_crime_qualification.CONFLICT_TLS_SITES)
            result['conflict_reads_verified'] = True
        except (ValueError, live.Refusal) as error:
            result['conflict_reads_reason'] = str(error)
        result.update(responder_group_verified=False, responder_group_spans=[])
        try:
            group_reader = live.BudgetReader(process.read, 65536, 128)
            result['responder_group_spans'] = sandbox_qualification.verify(
                group_reader, title, native_table, power_crime_qualification.RESPONDER_GROUP)
            result['responder_group_verified'] = True
        except (ValueError, live.Refusal) as error:
            result['responder_group_reason'] = str(error)
        # Private study proof has its own read budget. Never consume the main
        # feature budget or enable a normal/public profile to sample actors.
        env=state['native_environment']
        result.update(police_observation_verified=False,police_observation_spans=[])
        if env.get('PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE')=='1' and env.get('PROJECTMANDY_PUBLIC_RELEASE')!='1':
            try:
                study_reader=live.BudgetReader(process.read,65536,128)
                result['police_observation_spans']=sandbox_qualification.verify(study_reader,title,native_table,POLICE_READS)
                result['police_observation_verified']=True
            except (ValueError,live.Refusal) as error:result['police_observation_reason']=str(error)
        # Optional animal metadata cannot consume the shared read budget before
        # ordinary feature proofs. Exhaustion leaves this entire capability off.
        result.update(animal_loadout_verified=False,animal_loadout_spans=[],animal_loadout_models=[])
        loadout_inputs=(args.animal_loadout_models,args.animal_loadout_psin,args.animal_loadout_xml)
        if any(loadout_inputs):
            try:
                if not args.animal_loadout_xml or bool(args.animal_loadout_models)!=bool(args.animal_loadout_psin):raise ValueError('Installed loadout XML is required; legacy model inputs must be supplied together')
                # Independent optional budget; never copy the whole model pool.
                loadout_reader=live.BudgetReader(process.read,16<<20,65536)
                loadout_spans=optional_native_proof(loadout_reader,title,native_table,animal_loadout_qualification.SPANS+animal_loadout_qualification.MODEL_SPANS)
                model_keys=animal_loadout_qualification.prepared_model_keys(args.animal_model_index) if args.animal_model_index else None
                if args.animal_loadout_models is None and model_keys is None:raise ValueError('Automatic attack binding requires the prepared model index')
                loadout_models=animal_loadout_qualification.stable_model_links(lambda: animal_loadout_qualification.collect_model_loadouts(loadout_reader,title,*loadout_inputs,model_keys=model_keys))
                result['animal_loadout_reads']=dict(bytes=loadout_reader.bytes_read,calls=loadout_reader.read_calls,prepared_models=len(model_keys)if model_keys is not None else None)
                if not loadout_models:raise ValueError('No exact registered animal model/loadout mapping was confirmed')
                result.update(animal_loadout_verified=True,animal_loadout_spans=loadout_spans,animal_loadout_models=loadout_models)
            except (ValueError,OSError,live.Refusal) as error:result['animal_loadout_reason']=str(error)
        else:result['animal_loadout_reason']='No installed animal loadout XML was supplied by catalog preparation'

        verify_owned_identity(state)
        if args.weapon_capture:args.weapon_capture.write_text(json.dumps(dict(pid=state['pid'],creation_filetime=str(state['identity']['created']),title_sha256=live.TITLE_SHA256,weapon_groups_verified=result['weapon_groups_verified'],rows=weapon_rows),indent=2)+'\n',encoding='utf-8')
        args.out.parent.mkdir(parents=True,exist_ok=True);atomic_write(args.out,json.dumps(result,separators=(',',':'))+'\n')
        print(json.dumps(dict(qualification=str(args.out),weapon_count=len(keys),read_only=True,item_candidate=args.item_candidate,vehicle_candidate=args.vehicle_candidate)))
    finally:process.close()

if __name__=='__main__':main()
