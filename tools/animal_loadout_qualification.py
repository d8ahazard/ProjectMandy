"""Original read-only animal-loadout proof; no loadout names/data are bundled."""
import hashlib
import struct
import xml.etree.ElementTree as ET
from pathlib import Path

SPANS=[
 ('_GIVE_WEAPON_COLLECTION_TO_PED',0x4a87ea0,4,121,'eb54412b59aa3329c5ae670135fdce07ae92dcd9cd987fbe99d850f834ebc042'),
 ('loadout-native-submit',0x213c2c0,None,93,'fe0f9d2574270d52dad9798dcf1a261a729eed5934c2340ffdd13063feaa183b'),
 ('loadout-apply',0x19b0140,None,262,'3a386ddc2b3b2fa7f5a456add7e668acb31e0b07cdeab6212afe389bca1973db'),
 ('loadout-dispatch',0x4dd290,None,468,'1886b4ff7481b86a8d802ebf51f7cf9090fdae4ab79f47297ba6d06fbd45ebc9'),
 ('loadout-install',0x4dd4e0,None,490,'0ee22811af507fbef944ef5ccf4af9428ba2d6825a9d2b8f21db7655f9fc7deb'),
 ('loadout-registry',0x11cf810,None,121,'05c42c00896c85b2b72edc298be1be5f4c432b0b379f8307ae7daa741949c884'),
 ('loadout-reason-caller',0x19b0030,None,264,'9620cdffce3df283db359fd8d7d40384dc417858093a6b1e4d6866756064ec5f'),
 ('loadout-creation-reason',0x4dcf60,None,288,'2ce9f6acbad2b4e905eef9f073e617ccc220dd0fe29f12b11c5784a73a15f3a5'),
]

def _hash(name):
    value=0
    for byte in name.lower().encode('ascii'):
        value=(value+byte)&0xffffffff;value=(value+(value<<10))&0xffffffff;value^=value>>6
    value=(value+(value<<3))&0xffffffff;value^=value>>11
    return (value+(value<<15))&0xffffffff

def installed_loadout(path,name):
    path=Path(path)
    if path.stat().st_size>32<<20:raise ValueError('Loadout XML exceeds read bound')
    raw=path.read_bytes();root=ET.fromstring(raw)
    if root.tag!='CPedInventoryLoadOutManager':raise ValueError('Not the installed ped inventory loadout schema')
    matches=[x for x in root.findall('./LoadOuts/Item') if (x.findtext('Name') or '').casefold()==name.casefold()]
    if len(matches)!=1:raise ValueError('Exact loadout name is missing or ambiguous')
    items=matches[0].findall('./Items/Item')
    if len(items)!=1 or items[0].get('type')!='CLoadOutWeapon':raise ValueError('Requires one explicit weapon spec; no inferred nested/random loadouts')
    weapon=items[0].findtext('WeaponSpec')
    if not weapon:raise ValueError('Loadout has no exact weapon spec')
    return dict(loadout_key=_hash(name),weapon_key=_hash(weapon),source_sha256=hashlib.sha256(raw).hexdigest(),item_count=1)

def registered_loadout(reader,title,key,expected_count):
    """Exact registry searched by the qualified11cf810 leaf, not mutation authority."""
    if not 0<key<=0xffffffff or not 1<=expected_count<=64:raise ValueError('Invalid requested loadout bounds')
    before=reader.read(title+0xaa552a8,10);table,count=struct.unpack('<QH',before)
    if not table or not 1<=count<=8192:raise ValueError('Loadout registry is unavailable or exceeds bound')
    raw=reader.read(table,count*24)
    keys=[struct.unpack_from('<I',raw,i*24)[0] for i in range(count)]
    if any(a>=b for a,b in zip(keys,keys[1:])):raise ValueError('Loadout registry keys are not strictly sorted')
    if key not in keys:raise ValueError('Locally named loadout is not registered')
    at=keys.index(key)*24;items=struct.unpack_from('<Q',raw,at+8)[0];item_count=struct.unpack_from('<H',raw,at+16)[0]
    if not items or item_count!=expected_count:raise ValueError('Registered loadout shape differs from installed metadata')
    refs=reader.read(items,item_count*8)
    if any(not x[0] for x in struct.iter_unpack('<Q',refs)):raise ValueError('Registered loadout contains a missing item')
    if reader.read(title+0xaa552a8,10)!=before or reader.read(table,count*24)!=raw or reader.read(items,item_count*8)!=refs:raise ValueError('Loadout registry changed during read')
    return dict(loadout_key=key,registered=True,item_count=item_count,registry_fingerprint=hashlib.sha256(raw).hexdigest(),authority=False)


# Source member F0 initializes modelInfo140; stock inventory reads this field.
MODEL_SPANS=[
 ('model-loadout-initializer',0x1831350,None,3230,'ebc0a6861ed9923a306a88b2b8f98dfd4aeb1869b5049f35e726563a1c56bea6'),
 ('model-loadout-consumer',0xaa59f0,None,182,'f9e905093038d5ebb81310d5520003d6eb61154eb94bc35e043641eb9e445a12'),
]

def _member_at(raw,schema,offset):
    sections={};at=0
    while at+8<=len(raw):
        length=struct.unpack_from('>I',raw,at+4)[0]
        if length<8 or at+length>len(raw):raise ValueError('Invalid PSIN section bound')
        sections[raw[at:at+4]]=raw[at+8:at+length]
        if raw[at:at+4]==b'LSCH':break
        at+=length
    data=sections.get(b'LSCH',b'');heads=[];at=0
    while at+32<=len(data) and data[at+16:at+24]==b'\xaa'*8:
        heads.append((struct.unpack_from('<Q',data,at)[0]&0xffffffff,struct.unpack_from('<H',data,at+30)[0]));at+=32
    for name,count in heads:
        if count>4096 or at+count*16>len(data):raise ValueError('Invalid schema member bound')
        if name==schema:
            matches=[struct.unpack_from('<I',data,at+i*16)[0] for i in range(count) if struct.unpack_from('<I',data,at+i*16+4)[0]==offset and data[at+i*16+8]==0x4a]
            if len(matches)!=1:raise ValueError('Model loadout source member is missing or ambiguous')
            return f'{matches[0]:08x}'
        at+=count*16
    raise ValueError('Qualified ped model schema absent')

def model_loadouts(typed,psin,xml):
    """Offline exact model/source/loadout/weapon links; no name heuristics."""
    import json
    paths=[Path(x)for x in(typed,psin,xml)]
    if any(p.stat().st_size>64<<20 for p in paths):raise ValueError('Model input exceeds bound')
    field=_member_at(paths[1].read_bytes(),0xeb66d086,0xf0)
    records=json.loads(paths[0].read_text(encoding='utf-8-sig')).get('objects',{}).get('eb66d086',[])
    if not isinstance(records,list) or len(records)>20000:raise ValueError('Model definition count exceeds bound')
    tree=ET.parse(paths[2]);names={_hash(x.findtext('Name')):x.findtext('Name') for x in tree.findall('./LoadOuts/Item') if x.findtext('Name')};out={};cache={}
    for record in records:
        model=record.get('e91fa78e');loadout=record.get(field)
        if not isinstance(model,str) or len(model)!=16 or not isinstance(loadout,int) or not loadout or loadout not in names:continue
        key=int(model,16)
        if loadout not in cache:
            try:cache[loadout]=installed_loadout(paths[2],names[loadout])
            except ValueError:cache[loadout]=None
        mapping=cache[loadout]
        if mapping is None:continue
        row=dict(model_key=f'0x{key:016X}',**mapping,source_member=field,source_offset=0xf0)
        if key in out and out[key]!=row:raise ValueError('Conflicting model loadout definitions')
        out[key]=row
    return out

def collect_model_loadouts(reader,title,typed,psin,xml,*,model_keys=None):
    import feature_vehicle_registry as models
    import ped_model_metadata as peds
    models.validate_model_profile(reader,title);peds.validate_species_profile(reader,title)
    mappings=registered_model_mappings(reader,title,xml,model_keys=model_keys) if xml and typed is None and psin is None else model_loadouts(typed,psin,xml)
    pool=reader.read(title+0x76d5c98,48);slots=struct.unpack_from('<Q',pool)[0];stride,capacity=struct.unpack_from('<II',pool,8);bitmap=struct.unpack_from('<Q',pool,40)[0]
    if not 8<=stride<=4096 or not 1<=capacity<=1048576 or capacity*stride>64<<20:raise ValueError('Ped model pool bound differs')
    count_word=reader.read(title+0x76d5cd4,4);count=struct.unpack('<I',count_word)[0]
    if not 0<count<=65536:raise ValueError('Model registry bucket count differs')
    # Resolve only already-decoded local model identities, exactly through the
    # qualified mode0 buckets/exclusion lists. No all-world census or discovery.
    buckets={};stable=[];rows=[];registry_cache={}
    for key,mapping in mappings.items():
        bucket=key%count
        if bucket not in buckets:
            at=title+0x76d5cd0+bucket*88;header=reader.read(at,88);length=struct.unpack_from('<I',header,12)[0];excluded=struct.unpack_from('<I',header,44)[0]
            if length>65536 or excluded>65536:raise ValueError('Model bucket exceeds bound')
            keys_at,tokens_at,excluded_at=[struct.unpack_from('<Q',header,x)[0]for x in(16,32,48)]
            values=reader.read(keys_at,length*8)if length else b'';tokens=reader.read(tokens_at,length*4)if length else b'';exclusions=reader.read(excluded_at,excluded*4)if excluded else b''
            bucket_keys=[v[0]for v in struct.iter_unpack('<Q',values)]
            if len(set(bucket_keys))!=len(bucket_keys)or any(k and k%count!=bucket for k in bucket_keys):raise ValueError('Model bucket identity differs')
            buckets[bucket]=({k:struct.unpack_from('<I',tokens,i*4)[0]for i,k in enumerate(bucket_keys)},{v[0]&0x3fffff for v in struct.iter_unpack('<I',exclusions)})
            stable.append((at,header))
            stable.extend((a,d)for a,d in((keys_at,values),(tokens_at,tokens),(excluded_at,exclusions))if d)
        tokens,excluded=buckets[bucket];token=tokens.get(key)
        if token is None:continue
        index=token&0x3fffff
        if index in excluded or index==0x3fffff:continue
        if index>=capacity:raise ValueError('Mapped model pool index differs')
        occupancy=reader.read(bitmap+(index>>3),1)
        if not occupancy[0]&(1<<(index&7)):continue
        pointer_word=reader.read(slots+index*stride,8);pointer=struct.unpack('<Q',pointer_word)[0]
        if not pointer:continue
        data=reader.read(pointer+0x60,0x208)
        if struct.unpack_from('<Q',data)[0]!=key or data[0x39]&7!=6:continue
        species=struct.unpack_from('<I',data,0x204)[0]
        if species in(0,0xf6a70676):continue
        actual=struct.unpack_from('<I',data,0xe0)[0]
        if actual!=mapping['loadout_key']:raise ValueError('Registered model fallback loadout differs from installed definition')
        cache_key=(actual,mapping['item_count'])
        if cache_key not in registry_cache:registry_cache[cache_key]=registered_loadout(reader,title,*cache_key)
        rows.append(dict(mapping,animal_species_key=f'0x{species:08X}',registry=registry_cache[cache_key],mapping_verified=True))
        stable.extend([(slots+index*stride,pointer_word),(bitmap+(index>>3),occupancy),(pointer+0x60,data[:12]),(pointer+0x99,data[0x39:0x3a]),(pointer+0x140,data[0xe0:0xe4]),(pointer+0x264,data[0x204:0x208])])
    if reader.read(title+0x76d5c98,48)!=pool or reader.read(title+0x76d5cd4,4)!=count_word:raise ValueError('Model registry changed during mapping')
    for at,data in stable:
        if reader.read(at,len(data))!=data:raise ValueError('Model/loadout changed during mapping')
    # Recheck each distinct collection once, not once per model.
    for key,proof in registry_cache.items():
        if registered_loadout(reader,title,*key)!=proof:raise ValueError('Loadout registry changed during model mapping')
    models.validate_model_profile(reader,title);peds.validate_species_profile(reader,title)
    return rows


def registered_model_mappings(reader,title,xml,*,model_keys=None):
    """Join the qualified model fallback field to installed loadout definitions.

    This read-only, launch-time path does not need a second decoded ped archive.
    Its caller must verify SPANS/MODEL_SPANS before using these candidate links;
    collect_model_loadouts additionally revalidates every model and collection.
    """
    import feature_vehicle_registry as models
    source=Path(xml)
    if not 0<source.stat().st_size<=32<<20:raise ValueError('Loadout XML exceeds read bound')
    raw=source.read_bytes()
    if b'<!DOCTYPE' in raw.upper() or b'<!ENTITY' in raw.upper():raise ValueError('Loadout XML contains entity declarations')
    root=ET.fromstring(raw)
    if root.tag!='CPedInventoryLoadOutManager':raise ValueError('Not the installed loadout schema')
    definitions={};seen=set()
    for row in root.findall('./LoadOuts/Item'):
        name=row.findtext('Name')
        if not name:continue
        key=_hash(name)
        if key in seen:raise ValueError('Ambiguous installed loadout identity')
        seen.add(key)
        items=row.findall('./Items/Item')
        if len(items)!=1 or items[0].get('type')!='CLoadOutWeapon':continue
        weapon=items[0].findtext('WeaponSpec')
        if weapon:definitions[key]=dict(loadout_key=key,weapon_key=_hash(weapon),item_count=1,source_sha256=hashlib.sha256(raw).hexdigest())
    if len(seen)>8192:raise ValueError('Installed loadout count exceeds bound')
    census={'rows':prepared_model_tokens(reader,title,model_keys)} if model_keys is not None else models.model_census(reader,title)
    pool=reader.read(title+0x76d5c98,48)
    slots,stride,capacity,bitmap=struct.unpack_from('<Q',pool)[0],struct.unpack_from('<I',pool,8)[0],struct.unpack_from('<I',pool,12)[0],struct.unpack_from('<Q',pool,40)[0]
    if not 8<=stride<=4096 or not 0<capacity<=1048576 or capacity*stride>64<<20:raise ValueError('Ped pool bounds differ')
    mappings={};stable=[]
    for entry in census['rows']:
        if entry['model_type']!=6:continue
        key=int(entry['key'],0);index=int(entry['token'],0)&0x3fffff
        if index>=capacity:raise ValueError('Ped slot exceeds pool')
        occupancy=reader.read(bitmap+(index>>3),1)
        if not occupancy[0]&(1<<(index&7)):raise ValueError('Ped slot changed during loadout mapping')
        word=reader.read(slots+index*stride,8);pointer=struct.unpack('<Q',word)[0]
        if not pointer:raise ValueError('Ped pointer is unavailable')
        data=reader.read(pointer+0x60,0x208)
        if struct.unpack_from('<Q',data)[0]!=key or data[0x39]&7!=6:raise ValueError('Ped identity changed during loadout mapping')
        species=struct.unpack_from('<I',data,0x204)[0];loadout=struct.unpack_from('<I',data,0xe0)[0]
        stable.extend([(slots+index*stride,word),(bitmap+(index>>3),occupancy),(pointer+0x60,data[:8]),(pointer+0x99,data[0x39:0x3a]),(pointer+0x140,data[0xe0:0xe4]),(pointer+0x264,data[0x204:0x208])])
        if species not in (0,0xf6a70676) and loadout in definitions:
            mappings[key]=dict(definitions[loadout],model_key=f'0x{key:016X}',source_offset=0x140,source_kind='qualified_registered_model_fallback')
    if reader.read(title+0x76d5c98,48)!=pool:raise ValueError('Ped pool changed during loadout mapping')
    for address,data in stable:
        if reader.read(address,len(data))!=data:raise ValueError('Ped fallback changed during loadout mapping')
    return mappings


def prepared_model_keys(path):
    """Address-free prepared identities only; never a source of authority."""
    import json
    path=Path(path)
    if path.is_symlink() or not path.is_file() or not 0<path.stat().st_size<=4<<20:raise ValueError('Prepared model index is absent, linked or exceeds bound')
    value=json.loads(path.read_text(encoding='utf-8-sig'));rows=value.get('models')
    if value.get('schema')!='ProjectMandy.UserModels' or value.get('version')!=1 or not isinstance(rows,list) or len(rows)>4096:raise ValueError('Prepared model index schema/count differs')
    keys=set()
    for row in rows:
        if not isinstance(row,dict) or row.get('kind')!='ped':continue
        key=row.get('key')
        if not isinstance(key,str) or not key.startswith('0x') or len(key)!=18:raise ValueError('Prepared model key width differs')
        key=int(key,16)
        if not key:raise ValueError('Prepared model key is zero')
        keys.add(key)
    return sorted(keys)


def prepared_model_tokens(reader,title,keys):
    """Exact mode-0 lookups for prepared keys; no all-model census/pool copy."""
    if not isinstance(keys,(list,tuple)) or len(keys)>4096 or any(type(k)is not int or not 0<k<1<<64 for k in keys):raise ValueError('Prepared model key bound differs')
    count_word=reader.read(title+0x76d5cd4,4);count=struct.unpack('<I',count_word)[0]
    if not 0<count<=65536:raise ValueError('Prepared model bucket count differs')
    buckets={};stable=[];rows=[]
    for key in sorted(set(keys)):
        bucket=key%count
        if bucket not in buckets:
            address=title+0x76d5cd0+bucket*88;header=reader.read(address,88)
            length=struct.unpack_from('<I',header,12)[0];excluded=struct.unpack_from('<I',header,44)[0]
            if length>65536 or excluded>65536:raise ValueError('Prepared model bucket exceeds bound')
            key_at,token_at,excluded_at=[struct.unpack_from('<Q',header,x)[0]for x in (16,32,48)]
            values=reader.read(key_at,length*8)if length else b'';tokens=reader.read(token_at,length*4)if length else b'';exclusions=reader.read(excluded_at,excluded*4)if excluded else b''
            actual=[x[0]for x in struct.iter_unpack('<Q',values)]
            if len(set(actual))!=len(actual) or any(k and k%count!=bucket for k in actual):raise ValueError('Prepared model bucket identities differ')
            buckets[bucket]=({k:struct.unpack_from('<I',tokens,i*4)[0]for i,k in enumerate(actual)},{x[0]&0x3fffff for x in struct.iter_unpack('<I',exclusions)})
            stable.extend([(address,header)]+[(a,b)for a,b in ((key_at,values),(token_at,tokens),(excluded_at,exclusions))if b])
        tokens,exclusions=buckets[bucket];token=tokens.get(key)
        if token is not None and token&0x3fffff not in exclusions and token&0x3fffff!=0x3fffff:rows.append(dict(key=hex(key),token=hex(token),model_type=6))
    if reader.read(title+0x76d5cd4,4)!=count_word:raise ValueError('Model bucket generation changed')
    for address,data in stable:
        if reader.read(address,len(data))!=data:raise ValueError('Prepared model bucket changed')
    return rows


def stage_installed_source(prepared,home):
    """Stage a private source reference, never extracted data in the package."""
    import json
    import os
    import uuid
    home=Path(home);installation=prepared.get('installation')or{}
    marker=dict(version=1,state='unavailable',reason='Prepared generation has no installed loadout XML')
    index=installation.get('index_file')
    if index:
        directory=Path(index).resolve().parent;inventory=directory/'archive-inventory.private.json'
        if inventory.is_file() and inventory.stat().st_size<=128<<20:
            rows=json.loads(inventory.read_text(encoding='utf-8-sig'))
            if not isinstance(rows,list) or len(rows)>2_000_000:raise ValueError('Archive inventory exceeds its bound')
            found=[];total=0;examined=0
            for row in rows:
                if row.get('archive')!='common.rpf' or row.get('kind')!='xml' or not row.get('payload'):continue
                name=row['payload']
                if not isinstance(name,str) or Path(name).name!=name:raise ValueError('Loadout source escapes prepared metadata')
                source=directory/'metadata'/name
                if source.is_symlink() or not source.is_file() or source.stat().st_size>32<<20:raise ValueError('Installed XML source is absent, linked or exceeds bound')
                total+=source.stat().st_size;examined+=1
                if total>64<<20 or examined>4096:raise ValueError('Loadout source search exceeds its preparation bound')
                raw=source.read_bytes()
                if b'<CPedInventoryLoadOutManager' not in raw[:1024]:continue
                if b'<!DOCTYPE' in raw.upper() or b'<!ENTITY' in raw.upper():raise ValueError('Loadout XML contains entity declarations')
                if ET.fromstring(raw).tag=='CPedInventoryLoadOutManager':found.append((source,hashlib.sha256(raw).hexdigest()))
            if len(found)>1:raise ValueError('Installed loadout source is ambiguous')
            if found:
                source,digest=found[0]
                marker=dict(version=1,state='ready',xml=str(source),sha256=digest,title_sha256=installation['game_identity']['title_sha256'])
    target=home/'animal-loadout-source.private.json';part=home/('animal-loadout-source.'+uuid.uuid4().hex+'.tmp')
    try:part.write_text(json.dumps(marker)+'\n',encoding='utf-8');os.replace(part,target)
    finally:part.unlink(missing_ok=True)
    return marker


def stable_model_links(collect, *, sleep=None):
    """Retry changing read-only registry snapshots, never contract mismatches.

    The caller retains one bounded reader and one exact process identity across
    all attempts. No partial result is published and no gameplay mutation occurs.
    """
    import time
    wait=time.sleep if sleep is None else sleep
    transient={'Prepared model bucket changed','Model bucket generation changed',
               'Model registry changed during mapping','Model/loadout changed during mapping',
               'Loadout registry changed during model mapping'}
    for attempt,delay in enumerate((0,.5,1,2)):
        if delay:wait(delay)
        try:return collect()
        except ValueError as error:
            if str(error) not in transient or attempt==3:raise
