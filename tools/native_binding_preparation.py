"""Generate a reviewed native-contract subset from the user's installed PE.

No process access, execution, recovered database or embedded handler IDs. The
negative-count guard decoder adapts ScriptHook VI's GPL HandlerId/LongNativeIdGuard;
see NOTICE.txt. A generated ID proves identity, not gameplay qualification.
"""
from __future__ import annotations
import ast
import hashlib
import json
import mmap
import os
from pathlib import Path
import re
import struct
import uuid

SCHEMA_VERSION=1
ROOT=Path(__file__).resolve().parent
CONTRACT_FILES=('native_prompt_qualification.py','animal_combat_qualification.py','animal_attack_qualification.py','power_contact_qualification.py','power_crime_qualification.py','reticle_vehicle_entry_qualification.py','camera_aim_qualification.py','lightning_qualification.py','candidate_pair_qualification.py','nearby_doors_qualification.py','animal_loadout_qualification.py','benchmark_qualification.py','navigation_qualification.py',
    'ped_detach_qualification.py','ped_physics_preparation_qualification.py','physics_impulse_qualification.py',
    'player_transform_qualification.py','player_handoff_vm_qualification.py','pm_addon_qualification.py','prop_activation_qualification.py',
    'sandbox_qualification.py','spawn_qualification.py','story_stats_qualification.py','trainer_cheat_qualification.py',
    'vehicle_controls_qualification.py','vehicle_hop_qualification.py','weapon_qualification.py',
    'weapon_swap_qualification.py','qualify_features.py','qualify_trainer.py','appearance_live_probe.py')
NAME=re.compile(r'[A-Z_][A-Z0-9_]*')
GUARD=b'\x83\x79\x10\x00'
REQUIRED_APPEARANCE_CONTRACTS=('_GET_PERSCHAR_OUTFIT','_0xFCB8DFE9665755DB',
    '_0x33E80177B03DA5B6','_0x73D9CF64D8561193','_0x8822848B713C385E')


def digest(path):
    h=hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda:stream.read(1<<20),b''):h.update(block)
    return h.hexdigest()


def collect_contracts(directory=ROOT, filenames=None):
    names=CONTRACT_FILES if filenames is None else tuple(filenames)
    if not names or len(names)>64 or len(set(names))!=len(names):raise ValueError('Invalid contract file allowlist')
    contracts={};sources={};title=None;timestamp=None
    def add(name,rva,args,span=None):
        if not isinstance(name,str) or not NAME.fullmatch(name):return
        if type(rva)is not int or not 0<rva<1<<32 or type(args)is not int or not 0<=args<=64:return
        row=contracts.setdefault(name,dict(rva=rva,args=args,spans=[]))
        if (row['rva'],row['args'])!=(rva,args):raise ValueError('Conflicting native contract: '+name)
        if span is not None and span not in row['spans']:row['spans'].append(span)
        if len(contracts)>1024:raise ValueError('Native contract subset exceeds bound')
    for filename in names:
        if Path(filename).name!=filename or not filename.endswith('.py'):raise ValueError('Contract filename escapes allowlist')
        raw=(Path(directory)/filename).read_bytes()
        if len(raw)>2<<20:raise ValueError('Contract source exceeds bound')
        sources[filename]=hashlib.sha256(raw).hexdigest()
        try:tree=ast.parse(raw.decode('utf-8-sig'))
        except (SyntaxError,UnicodeError,RecursionError) as error:raise ValueError('Malformed contract source: '+filename) from error
        count=0
        for node in ast.walk(tree):
            count+=1
            if count>300000:raise ValueError('Contract syntax exceeds bound')
            if isinstance(node,ast.Assign) and filename=='appearance_live_probe.py' and isinstance(node.value,ast.Constant):
                for target in node.targets:
                    if isinstance(target,ast.Name):
                        if target.id=='TITLE_SHA256':title=node.value.value
                        elif target.id=='TIMESTAMP':timestamp=node.value.value
            if isinstance(node,ast.Dict):
                for key,value in zip(node.keys,node.values):
                    if isinstance(key,ast.Constant) and isinstance(value,ast.Tuple) and len(value.elts)==2 and all(isinstance(e,ast.Constant) for e in value.elts):
                        add(key.value,*ast.literal_eval(value))
            elif isinstance(node,ast.Tuple) and len(node.elts)==5 and all(isinstance(e,ast.Constant) for e in node.elts):
                name,rva,args,length,sha=ast.literal_eval(node)
                if isinstance(name,str) and NAME.fullmatch(name) and type(args)is int:
                    if type(length)is not int or not 0<length<=65536 or not isinstance(sha,str) or not re.fullmatch('[0-9a-f]{64}',sha):raise ValueError('Invalid native fingerprint span')
                    add(name,rva,args,(length,sha))
    if not isinstance(title,str) or not re.fullmatch('[0-9a-f]{64}',title) or type(timestamp)is not int or not 0<timestamp<1<<32:raise ValueError('Exact supported title identity is missing')
    if not contracts:raise ValueError('No reviewed native contracts')
    canonical=dict(version=SCHEMA_VERSION,sources=sources,contracts=contracts,title_sha256=title,timestamp=timestamp)
    identity=hashlib.sha256(json.dumps(canonical,sort_keys=True,separators=(',',':')).encode()).hexdigest()
    return dict(contracts=contracts,contracts_hash=identity,title_sha256=title,timestamp=timestamp)


def long_guard(fn):
    i=0;n=len(fn)
    while i<0x40 and i<n:
        if fn[i]&0xf8==0x50:i+=1
        elif i+2<=n and fn[i]==0x41 and fn[i+1]&0xf8==0x50:i+=2
        else:break
    if i+4>n or fn[i]!=0x48 or fn[i+2]!=0xec:return None
    if fn[i+1]==0x83:i+=4
    elif fn[i+1]==0x81 and i+7<=n:i+=7
    else:return None
    spills=i
    while i<=0x40 and i+4<=n:
        if i!=spills and fn[i:i+4]==GUARD:return i
        if i+6>n or fn[i]!=0xc5 or fn[i+1]&0x7f!=0x78 or fn[i+2]!=0x29 or fn[i+4]!=0x24:break
        address=fn[i+3]&0xc7
        if address==0x44:i+=6
        elif address==0x84 and i+9<=n:i+=9
        else:break
    return None


def handler_id(fn):
    guard=next((i for i in range(min(24,max(0,len(fn)-3))) if fn[i:i+4]==GUARD),None)
    if guard is None:guard=long_guard(fn)
    if guard is None:raise ValueError('Handler has no qualified negative-count guard')
    for j in range(guard+4,min(guard+12,len(fn)-1)):
        if fn[j]==0x78:target=j+2+struct.unpack_from('<b',fn,j+1)[0]
        elif fn[j:j+2]==b'\x0f\x88' and j+6<=len(fn):
            rel=struct.unpack_from('<i',fn,j+2)[0]
            if rel<0:continue
            target=j+6+rel
        else:continue
        if not 0<=target<len(fn):raise ValueError('Handler cold branch escapes readable code')
        for k in range(target,min(target+8,len(fn)-9)):
            if fn[k] in (0x48,0x49) and 0xb8<=fn[k+1]<=0xbf:return struct.unpack_from('<Q',fn,k+2)[0]
        raise ValueError('Handler cold branch has no embedded ID')
    raise ValueError('Handler has no qualified negative branch')


class PE:
    def __init__(self,data):
        self.data=data;n=len(data)
        def u16(at):
            if not 0<=at<=n-2:raise ValueError('Truncated PE')
            return struct.unpack_from('<H',data,at)[0]
        def u32(at):
            if not 0<=at<=n-4:raise ValueError('Truncated PE')
            return struct.unpack_from('<I',data,at)[0]
        if data[:2]!=b'MZ':raise ValueError('Not a PE executable')
        pe=u32(0x3c)
        if data[pe:pe+4]!=b'PE\0\0' or u16(pe+4)!=0x8664:raise ValueError('Not an x64 PE')
        count=u16(pe+6);self.timestamp=u32(pe+8);optional=u16(pe+20);table=pe+24+optional
        if not 1<=count<=96 or optional<112 or u16(pe+24)!=0x20b or table+40*count>n:raise ValueError('Invalid PE section table')
        self.sections=[]
        for i in range(count):
            at=table+40*i;virtual=u32(at+12);size=u32(at+16);offset=u32(at+20);flags=u32(at+36)
            if offset+size>n or virtual+size>1<<32:raise ValueError('PE raw section escapes file')
            if size and any(max(virtual,a)<min(virtual+size,a+s) for a,s,_,_ in self.sections):raise ValueError('Overlapping PE sections')
            self.sections.append((virtual,size,offset,flags))
    def read(self,rva,length):
        matches=[(a,s,o,f) for a,s,o,f in self.sections if a<=rva and rva+length<=a+s]
        if len(matches)!=1 or not matches[0][3]&0x20000000:raise ValueError('Native bytes are outside one executable section')
        a,s,o,_=matches[0];return self.data[o+rva-a:o+rva-a+length]
    def handler(self,rva):
        for a,s,_,f in self.sections:
            if a<=rva<a+s and f&0x20000000:return self.read(rva,min(65536,a+s-rva))
        raise ValueError('Handler RVA is not executable')


def prepare(exe,storage_root):
    """Return a cached generated subset receipt; unsupported title is refused."""
    exe=Path(exe).resolve();root=Path(storage_root).resolve()
    source=Path(__file__).resolve().parents[1]
    if root==source or source in root.parents or root==exe.parent or exe.parent in root.parents:raise ValueError('Binding storage must be outside source and installation')
    if not 256<=exe.stat().st_size<=1<<30:raise ValueError('Installed executable exceeds PE bounds')
    contract=collect_contracts();title=digest(exe)
    if title!=contract['title_sha256']:raise ValueError('Installed title SHA differs from supported contract')
    with exe.open('rb') as stream,mmap.mmap(stream.fileno(),0,access=mmap.ACCESS_READ) as data:
        pe=PE(data)
        if pe.timestamp!=contract['timestamp']:raise ValueError('Installed title timestamp differs from supported contract')
        natives={}
        for name,row in sorted(contract['contracts'].items()):
            for length,expected in row['spans']:
                if hashlib.sha256(pe.read(row['rva'],length)).hexdigest()!=expected:raise ValueError('Native fingerprint differs: '+name)
            identity=handler_id(pe.handler(row['rva']))
            natives[name]=dict(rva=hex(row['rva']),id=hex(identity),args=row['args'])
    if digest(exe)!=title:raise ValueError('Installed title changed during native preparation')
    value=dict(build=dict(pe_timestamp=contract['timestamp']),natives=natives)
    raw=(json.dumps(value,sort_keys=True,indent=2)+'\n').encode('utf-8');sha=hashlib.sha256(raw).hexdigest()
    key=hashlib.sha256((str(SCHEMA_VERSION)+title+contract['contracts_hash']).encode()).hexdigest()
    folder=root/'native-bindings'/key;path=folder/'bindings.private.json';reused=False
    if path.is_file() and path.read_bytes()==raw:reused=True
    else:
        folder.mkdir(parents=True,exist_ok=True);part=folder/('bindings.'+uuid.uuid4().hex+'.tmp')
        try:part.write_bytes(raw);os.replace(part,path)
        finally:part.unlink(missing_ok=True)
    return dict(path=str(path),sha256=sha,bytes=len(raw),contracts_hash=contract['contracts_hash'],
        title_sha256=title,contract_count=len(natives),schema_version=SCHEMA_VERSION,reused=reused,
        coverage='reviewed-source-contract-subset',gameplay_qualification=False,
        unsupported_required_contracts=[name for name in REQUIRED_APPEARANCE_CONTRACTS if name not in natives],
        appearance_ready=all(name in natives for name in REQUIRED_APPEARANCE_CONTRACTS))


# This is an explicit third-party metadata policy, not game-only name recovery.
LICENSED_POLICY='licensed-scripthook-db-v1'
LICENSED_REVISION='bfb9a3e3b48bc6299fcce8296d1768f9ef941de9'
LICENSED_BASE='https://raw.githubusercontent.com/modpapi/scripthook-vi/'+LICENSED_REVISION+'/nativedb/db/'
# Forks retaining the same commit. No branch heads or alternate checksums.
LICENSED_MIRRORS=tuple(
    'https://raw.githubusercontent.com/'+owner+'/scripthook-vi/'+LICENSED_REVISION+'/nativedb/db/'
    for owner in ('L7NEG','lucienlmy'))
LICENSED_TABLE_URL=LICENSED_BASE+'1794606036/native_table_full.json'
LICENSED_TABLE_SHA256='da31eae08f661dd62cc35bf3534fe1cb6322c77772ae225d49ee4fbe0c27ca92'
LICENSED_LICENSE_URL=LICENSED_BASE+'LICENSE'
LICENSED_LICENSE_SHA256='9ba9550ad48438d0836ddab3da480b3b69ffa0aac7b7878b5a0039e7ab429411'


def _atomic_bytes(path,raw):
    path.parent.mkdir(parents=True,exist_ok=True)
    part=path.with_name(path.name+'.'+uuid.uuid4().hex+'.tmp')
    try:part.write_bytes(raw);os.replace(part,path)
    finally:part.unlink(missing_ok=True)


def _pinned_download(url,path,expected,limit):
    if path.is_file() and path.stat().st_size<=limit:
        raw=path.read_bytes()
        if hashlib.sha256(raw).hexdigest()==expected:return raw,True
    import urllib.request
    import urllib.error
    urls=[url]
    if url in (LICENSED_TABLE_URL,LICENSED_LICENSE_URL):
        urls.extend(base+url[len(LICENSED_BASE):] for base in LICENSED_MIRRORS)
    for candidate in urls:
        request=urllib.request.Request(candidate,headers={'User-Agent':'ProjectMandy-native-bootstrap/1'})
        try:
            with urllib.request.urlopen(request,timeout=20) as response:
                if response.geturl()!=candidate:raise ValueError('Licensed metadata redirected outside pinned URL')
                raw=response.read(limit+1)
            break
        except (OSError,urllib.error.URLError) as error:
            if candidate==urls[-1]:
                raise ValueError('Licensed metadata download failed; check connectivity and retry preparation') from error
    if not raw or len(raw)>limit:raise ValueError('Licensed metadata download exceeds its bound')
    if hashlib.sha256(raw).hexdigest()!=expected:raise ValueError('Licensed metadata checksum differs from pinned source')
    _atomic_bytes(path,raw)
    return raw,False


def _number(value,bits,*,positive=False):
    try:value=int(value,0) if isinstance(value,str) else value
    except ValueError as error:raise ValueError('Malformed licensed native integer') from error
    if type(value)is not int or not (1 if positive else 0)<=value<1<<bits:raise ValueError('Licensed native integer exceeds width')
    return value


def _unique_object(pairs):
    result={}
    for key,value in pairs:
        if key in result:raise ValueError('Licensed metadata repeats a JSON key')
        result[key]=value
    return result


def prepare_licensed(exe,storage_root):
    """Fetch CC-BY-4.0 metadata and validate its active entries locally.

    Semantic names come from the attributed external database. Local handler
    identity checks do not establish every name's semantics or live readiness.
    The ordinary authored-subset prepare() policy remains separate and unchanged.
    """
    exe=Path(exe).resolve();root=Path(storage_root).resolve();source=Path(__file__).resolve().parents[1]
    if root==source or source in root.parents or root==exe.parent or exe.parent in root.parents:raise ValueError('Binding storage must be outside source and installation')
    if not 256<=exe.stat().st_size<=1<<30:raise ValueError('Installed executable exceeds PE bounds')
    contract=collect_contracts();title=digest(exe)
    if title!=contract['title_sha256']:raise ValueError('Installed title SHA differs from supported contract')
    cache=root/'licensed-native-metadata'/LICENSED_REVISION
    raw,download_reused=_pinned_download(LICENSED_TABLE_URL,cache/'native_table_full.json',LICENSED_TABLE_SHA256,8<<20)
    license_raw,license_reused=_pinned_download(LICENSED_LICENSE_URL,cache/'LICENSE.CC-BY-4.0.txt',LICENSED_LICENSE_SHA256,128<<10)
    try:table=json.loads(raw.decode('utf-8-sig'),object_pairs_hook=_unique_object)
    except (UnicodeError,json.JSONDecodeError,RecursionError) as error:raise ValueError('Licensed native metadata is malformed') from error
    if not isinstance(table,dict) or not isinstance(table.get('build'),dict) or not isinstance(table.get('natives'),dict):raise ValueError('Licensed native table schema differs')
    natives=table['natives']
    if not 1<=len(natives)<=16384:raise ValueError('Licensed native count exceeds its bound')
    if _number(table['build'].get('pe_timestamp'),32)!=contract['timestamp']:raise ValueError('Licensed native timestamp differs from supported contract')
    validated={};denied=[]
    with exe.open('rb') as stream,mmap.mmap(stream.fileno(),0,access=mmap.ACCESS_READ) as data:
        pe=PE(data)
        if pe.timestamp!=contract['timestamp']:raise ValueError('Installed title timestamp differs from supported contract')
        for name,row in natives.items():
            if not isinstance(name,str) or not re.fullmatch('[A-Z_][A-Z0-9_x]{0,191}',name) or not isinstance(row,dict):raise ValueError('Licensed native name/entry is malformed')
            rva=_number(row.get('rva'),32,positive=True);identity=_number(row.get('id'),64,positive=True);args=row.get('args')
            if type(args)is not int or not 0<=args<=64:raise ValueError('Licensed native argument count is invalid')
            if 'deny'in row and type(row['deny'])is not bool:raise ValueError('Licensed native denial must be boolean')
            if row.get('deny')is True:denied.append(name);continue
            if handler_id(pe.handler(rva))!=identity:raise ValueError('Installed handler ID differs from licensed metadata: '+name)
            validated[name]=dict(rva=rva,id=identity,args=args)
        for name,row in contract['contracts'].items():
            actual=validated.get(name)
            if actual is None or (actual['rva'],actual['args'])!=(row['rva'],row['args']):raise ValueError('Licensed metadata conflicts with authored contract: '+name)
            for length,expected in row['spans']:
                if hashlib.sha256(pe.read(row['rva'],length)).hexdigest()!=expected:raise ValueError('Native fingerprint differs: '+name)
    if digest(exe)!=title:raise ValueError('Installed title changed during licensed preparation')
    key=hashlib.sha256((LICENSED_POLICY+title+contract['contracts_hash']+LICENSED_TABLE_SHA256).encode()).hexdigest()
    folder=root/'native-bindings'/key;path=folder/'bindings.private.json'
    # Preserve all external confidence/deny/provenance metadata verbatim. This
    # includes denied entries, which the core skips rather than binding.
    reused=path.is_file() and path.read_bytes()==raw
    attribution=('ScriptHook VI NativeDB, contributors to modpapi/scripthook-vi.\n'
        'Source: '+LICENSED_TABLE_URL+'\nRevision: '+LICENSED_REVISION+'\n'
        'Pinned mirrors: '+', '.join(LICENSED_MIRRORS)+'\n'
        'License: Creative Commons Attribution 4.0 International (CC-BY-4.0).\n'
        'License URL: https://creativecommons.org/licenses/by/4.0/\n'
        'The downloaded metadata is unchanged. ProjectMandy checks installed handler identities and authored contracts.\n'
        'External confidence labels remain intact; identity validation is not gameplay/semantic qualification.\n').encode('utf-8')
    license_path=folder/'LICENSE.CC-BY-4.0.txt';attribution_path=folder/'ATTRIBUTION.txt'
    _atomic_bytes(license_path,license_raw);_atomic_bytes(attribution_path,attribution)
    if not reused:_atomic_bytes(path,raw)
    missing=[name for name in REQUIRED_APPEARANCE_CONTRACTS if name not in validated]
    return dict(path=str(path),sha256=LICENSED_TABLE_SHA256,bytes=len(raw),contracts_hash=contract['contracts_hash'],
        title_sha256=title,contract_count=len(natives),local_validated_count=len(validated),denied_count=len(denied),
        authored_crosscheck_count=len(contract['contracts']),schema_version=SCHEMA_VERSION,reused=reused,
        metadata_cache_reused=download_reused and license_reused,policy=LICENSED_POLICY,
        coverage='licensed-scripthook-native-database',source_url=LICENSED_TABLE_URL,
        metadata_sha256=LICENSED_TABLE_SHA256,license='CC-BY-4.0',license_path=str(license_path),attribution_path=str(attribution_path),
        unsupported_required_contracts=missing,appearance_ready=not missing,gameplay_qualification=False,
        semantic_names_source='External licensed ScriptHook VI NativeDB; original confidence levels retained')
