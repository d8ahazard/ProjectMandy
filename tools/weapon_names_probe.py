"""Read-only exact-key weapon text collection for an explicitly owned session.

No game text, anchors or tables are bundled. Only already cached TextStore
banks are read; no native is invoked and no bank/item/weapon is requested.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path

import appearance_live_probe as live
from qualify_trainer import verify_owned_identity
from feature_catalogue import private, read_json, key, atomic_write

# Exact supported title/accessor fingerprints, independently inspected from
# its native TextStore lookup. These are interoperability checks, not code.
SPANS = [
 (0x33397d0,29,'5a56653c9ad38b31fc214374917946bec7dcf4b393b94f236128ae591d393089'),
 (0x4da2470,43,'34e07c96e7ed8879a3d9c809d81b49760e0122ca12005aa2f1cd4ed07f46d3c8'),
 (0x3061ef0,300,'5c752d7615867076bd34c7dd97931d78147a7118f4a6c455a623377e4056b467'),
 (0x2213410,12,'2a295854b78e72bf5dc98dc41faacce29ede8276bac668351f9594abb1ace88b'),
 (0x37580d0,115,'1da285933e6641a7cab0bc3b4542ba0b5d07ec1f4901392569d55f3cb47da787'),
 (0x375817e,323,'23b1ca6ffe199dde7fd6e13e221ba84bdf707d534440f5f8715bad966109f10b'),
 (0x3758400,117,'5b9017f963341d88d897f9ef29d32732fd57589eb425fdad54c50297697bfc86'),
 (0x4ffe10,213,'a3d218b0380245b5f6c80517544d9f274aacf28b9b6672da1d70cb288be04dfe'),
 (0x4ffef0,65,'a831bc68348ffc63c29bb432ee637e55df7edf148e73985445954faebf6e2d32'),
 (0x3b530,63,'66dd244eb8ccd6d0fea2b49de28f17c4ffbed7737a4174117a4649a71f4564b1'),
 (0x4fff40,60,'b724de471e19f8d64c4cb7c594e9dc1ef779fb26598db6ba0fa42b6b7d1cf67d'),
 (0x375d280,74,'9eb77e3d59a62e64f0d3f49c507625d8791660eb7ca3f0b963e2098299f1f6f0'),
 (0x1cd5270,76,'1869d340255c050e9644b3d830f7b3376787e8b58020c4f085d22a04544a28ec'),
 (0x3756770,33,'1e737ee3ed5a122cc242254417ae569babdfef4966566d8329545ce2664340be'),
]

TEXT_PREFIX_SHA = '6a3d743d43ac58197d5e03d883f38627b4c147ef2d2929827a30b84f54592888'
TEXT_TAIL_SHA = 'a97eea2053e8e04d0bd7669ed2c3ae2ea05fd3ef29faa10ebcdd43f684ea0c4c'


def check_text_lookup_detour(reader, title, module, *, prefix_sha=TEXT_PREFIX_SHA, tail_sha=TEXT_TAIL_SHA):
    """Recognize exactly the loader's eight-byte displaced-entry detour.

    Its E9/trap padding, indirect relay, copied original instructions, jump
    back, unchanged original tail and verified-runtime destination must all
    agree. Nothing is executed and an arbitrary changed accessor is refused.
    """
    entry_at=title+0x37580d0;entry=reader.read(entry_at,115)
    if entry[0]!=0xe9 or entry[5:8]!=b'\xcc'*3 or hashlib.sha256(entry[8:]).hexdigest()!=tail_sha:
        raise live.Refusal('Mapped TextStore entry is not the exact supported loader detour')
    relay=entry_at+5+int.from_bytes(entry[1:5],'little',signed=True)
    raw=reader.read(relay,36);jump=b'\xff\x25\0\0\0\0'
    target=int.from_bytes(raw[6:14],'little');start,size=module
    if (raw[:6]!=jump or raw[22:28]!=jump or
            hashlib.sha256(raw[14:22]).hexdigest()!=prefix_sha or
            int.from_bytes(raw[28:36],'little')!=entry_at+8 or
            not start<=target<start+size):
        raise live.Refusal('Mapped TextStore relay/copy/runtime boundary differs')
    if reader.read(entry_at,115)!=entry or reader.read(relay,36)!=raw:
        raise live.Refusal('Mapped TextStore detour changed during qualification')
    return dict(kind='ProjectMandy loader E9 relay',displaced_bytes=8,
                original_tail_verified=True,original_copy_verified=True,
                destination_in_verified_runtime=True)


def check_profiles(reader, title, runtime_module=None):
    evidence=[]
    for rva, size, digest in SPANS:
        if hashlib.sha256(reader.read(title+rva,size)).hexdigest()!=digest:
            if rva!=0x37580d0 or runtime_module is None:
                raise live.Refusal('Mapped TextStore/accessor profile differs')
            evidence.append(check_text_lookup_detour(reader,title,runtime_module))
    return evidence

def collect_text(reader, title, keys, anchors, bank_indices=None):
 if not 0<len(keys)<=1024 or any(type(k) is not int or not 0<k<=0xffffffff for k in keys):raise live.Refusal('Exact key set exceeds1024 bound')
 if not isinstance(anchors,dict) or not 2<=len(anchors)<=8 or any(k not in keys or not isinstance(v,str) or not v or len(v.encode('utf-8'))>120 for k,v in anchors.items()):raise live.Refusal('Two to eight user-supplied text controls are required')
 observed={}
 def read(at,n):
  if not 0x10000<=at<0x800000000000 or n<0 or n>8<<20:raise live.Refusal('Bounded mapped address required')
  identity=(at,n)
  if identity in observed:return observed[identity]
  raw=reader.read(at,n);observed[identity]=raw;return raw
 global_header=read(title+0xab44480,0x60);bank_array=live.u64(global_header);cache_cap=live.u32(global_header,0x18);cache_count=live.u32(global_header,0x1c);cache_ptr=live.u64(global_header,0x20);default=live.u64(global_header,0x58)
 if cache_count>128 or cache_cap<cache_count or cache_cap>65536:raise live.Refusal('Bank cache bounds differ')
 cached=read(cache_ptr,cache_count*8) if cache_count else b'';tokens=[live.u64(cached,i*8) for i in range(cache_count-1,-1,-1)];tokens=list(dict.fromkeys(tokens))
 # The measured default-token equality branch searches the LRU bank list.
 # Its special default bank index (e.g. FFFFFFFE) is never array-indexed.
 pool=read(title+0xab44380,0x68);base_index=live.u32(pool,8);world=live.u32(pool,12);slots=live.u64(pool,0x38);stride=live.u32(pool,0x40);capacity=live.u32(pool,0x44);bitmap=live.u64(pool,0x60)
 if not 0<capacity<=65536 or not 8<=stride<=4096 or not slots or not bitmap:raise live.Refusal('Resource pool unavailable/unbounded')
 nodes=[];banks=[];lookups=0
 for token in tokens:
  bank_index=token>>32;generation=token&0xffffffff
  if bank_indices is not None and bank_index not in bank_indices:continue
  if not generation or bank_index==0xffffffff:continue
  if bank_index>=4096:raise live.Refusal(f'Conservative bank-index bound exceeded: index={bank_index}, token={token:016x}, global={global_header.hex()}')
  bank_ptr=live.u64(read(bank_array+bank_index*8,8))
  if not bank_ptr:continue
  bank=read(bank_ptr,16);layers=live.u32(bank,4);layer_ptr=live.u64(bank,8)
  if layers>64 or (layers and not layer_ptr):raise live.Refusal('Layer list unbounded')
  layer_data=read(layer_ptr,layers*8) if layers else b''
  banks.append({'bank_index':bank_index,'observed_handle':hex(token),'layers':layers})
  for layer in range(layers-1,-1,-1):
   raw_handle=live.u32(layer_data,layer*8+4)
   if ((~raw_handle)&0x0fffffff)==0:continue
   index=(raw_handle-base_index)&0x3fffff
   resource_handle=((world&0x3f)<<22)|index
   if index>=capacity:continue
   bits=read(bitmap+index//8,1)[0]
   if not bits&(1<<(index&7)):continue
   slot=slots+index*stride;resource=live.u64(read(slot,8))
   if not resource:continue
   table=live.u64(read(resource,8))
   if not table:continue
   header=read(table,16);groups=live.u32(header);data=live.u64(header,8)
   if not groups or groups>32768 or groups&(groups-1) or not data:raise live.Refusal('Hash table bounds differ')
   for key in keys:
    group=(key>>7)&(groups-1);matched=None
    for _ in range(min(groups,64)):
     if lookups>=65536:raise live.Refusal('Total bank lookup budget exhausted')
     lookups+=1;block=read(data+group*272,272);hits=[]
     for j in range(16):
      at=16+j*16
      if block[j]==key&127 and live.u32(block,at)==key:hits.append((live.u64(block,at+8),data+group*272+at))
     if len(hits)>1:raise live.Refusal('Ambiguous keyed node')
     if hits:matched=hits[0];break
     if 128 in block[:16]:break
     group=(group+1)&(groups-1)
    if not matched or not matched[0]:continue
    node=matched[0];raw=read(node,48);vtable=live.u64(raw);methods=read(vtable,24)
    if live.u64(methods,8)!=title+0x3756770:raise live.Refusal('Actual node is not the qualified pointer-returning type')
    text_pointer=live.u64(raw,8)
    if not text_pointer:raise live.Refusal('Qualified node returned null text')
    text_bytes=bytearray()
    for off in range(0,512,16):
     chunk=read(text_pointer+off,16)
     if 0 in chunk:
      text_bytes.extend(chunk[:chunk.index(0)]);break
     text_bytes.extend(chunk)
    else:raise live.Refusal('Text lacks bounded NUL terminator')
    decoded=text_bytes.decode('utf-8',errors='strict')
    if not decoded or any(ord(c)<32 and c not in '\n\r\t' for c in decoded):raise live.Refusal('Node bytes are not qualified readable UTF8')
    nodes.append({'text':decoded,'text_pointer':hex(text_pointer),'key':f'0x{key:08X}','bank_index':bank_index,'layer':layer,'resource_handle':hex(resource_handle),'node':hex(node),'node_header':raw.hex(),'vtable':hex(vtable),'method_rvas':[hex(live.u64(methods,i*8)-title) if title<=live.u64(methods,i*8)<title+0x10000000 else None for i in range(3)],'text_qualified':False})
 if len(nodes)>1024:raise live.Refusal('Node result bound exceeded')
 for anchor,expected in anchors.items():
  texts={n['text'] for n in nodes if int(n['key'],0)==anchor}
  if texts!={expected}:raise live.Refusal(f'Encoding/text anchor differs for {anchor:08x}: {texts}')
 for n in nodes:n['text_qualified']=True
 for (at,_),raw in observed.items():
  if reader.read(at,len(raw))!=raw:raise live.Refusal('Bank/node metadata changed across capture')
 return {'bank_tokens':banks,'default_handle':hex(default),'resource_pool_capacity':capacity,'nodes':nodes,'lookups':lookups,'observed_addresses':len(observed),'text_qualified':True,'scope':'Actual bank keys -> qualified node vtable getter+8 -> exact node+8 UTF8 pointer, stable bounded NUL text reads; user-supplied text controls match. No engine calls. Label-type semantics are still separate.'}

def primary_label_keys(reader, title, wanted):
    """Mirror mode0 of inspected item-name helper3061ef0, without invoking it.

    Special-mode exemptions are derived from the inspected, fingerprinted
    three-key predicate in the user's own title; no game identifiers ship.
    """
    import struct
    observed={}
    def read(at,size):
        if not 0x10000<=at<0x800000000000 or not 0<=size<=4<<20:
            raise live.Refusal('Bounded localization address required')
        value=reader.read(at,size);observed[(at,size)]=value;return value
    mode=read(title+0x7453dbe,1)[0]
    mapping={ident:ident for ident in wanted}
    exempt=set()
    if mode&4:
        predicate=read(title+0x33397d0,29)
        exempt={live.u32(predicate,offset) for offset in (4,12,20)}
    if wanted-exempt:
        root=live.u64(read(title+0xabb75a0,8))
        if root:
            head=read(root+0x110,16);pointer=live.u64(head);count=struct.unpack_from('<H',head,8)[0]
            if count and not pointer:raise live.Refusal('Localization table is unavailable')
            records=read(pointer,count*48) if count else b''
            ids=[live.u32(records,i*48) for i in range(count)]
            if any(a>=b for a,b in zip(ids,ids[1:])):raise live.Refusal('Localization item keys are not strictly ordered')
            for i,ident in enumerate(ids):
                if ident not in wanted or ident in exempt:continue
                at=i*48;groups=struct.unpack_from('<H',records,at+0x18)[0];address=live.u64(records,at+0x10)
                if groups>256 or (groups and not address):raise live.Refusal('Localization label types exceed bounds')
                rows=read(address,groups*24) if groups else b'';found=[]
                for group in range(groups):
                    offset=group*24
                    if live.u32(rows,offset)!=0x73186832:continue
                    values=struct.unpack_from('<H',rows,offset+0x10)[0];address=live.u64(rows,offset+8)
                    if values>256 or (values and not address):raise live.Refusal('Primary label values exceed bounds')
                    if values:found.append(live.u32(read(address,4)))
                if len(set(found))>1:raise live.Refusal('Primary name type has conflicting values')
                if found:mapping[ident]=found[-1]
    for (at,_),value in observed.items():
        if reader.read(at,len(value))!=value:raise live.Refusal('Primary label metadata changed during capture')
    return mapping,('native primary label type73186832 with raw-key fallback; special-mode exemptions derived from qualified predicate' if mode&4 else 'native mode0 primary label type73186832 with raw-key fallback')


def display_report(capture, wanted, locale, mapping=None):
    """Conflicting banks are evidence of ambiguity, never a guessed name."""
    import re
    if not isinstance(locale,str) or not re.fullmatch(r'[A-Za-z0-9_-]{2,32}',locale):
        raise live.Refusal('An explicit locale is required')
    if capture.get('text_qualified') is not True:
        raise live.Refusal('Text capture is not qualified')
    by_key={}
    for row in capture.get('nodes',[]):
        if row.get('text_qualified') is not True:raise live.Refusal('Unqualified text node')
        ident=key(row['key'],32)
        by_key.setdefault(ident,set()).add(row['text'])
    rows=[];unresolved=[];ambiguous=[]
    for ident in sorted(wanted):
        label_key=mapping.get(ident,ident) if mapping is not None else ident
        names=by_key.get(label_key,set())
        if len(names)>1:ambiguous.append(f'0x{ident:08X}');continue
        if not names:unresolved.append(f'0x{ident:08X}');continue
        text=next(iter(names))
        if not text.strip() or text!=text.strip() or not text.isprintable() or len(text.encode('utf-8'))>120:
            unresolved.append(f'0x{ident:08X}');continue
        rows.append(dict(key=f'0x{ident:08X}',display_name=text,runtime_text_verified=True,label_key=f'0x{label_key:08X}',label_mapping='native_primary_label' if label_key!=ident else 'exact_registered_key'))
    return dict(schema=1,status='runtime_weapon_display_names',read_only=True,no_native_calls=True,
                title_sha256=live.TITLE_SHA256,locale=locale,rows=rows,
                unresolved_keys=unresolved,ambiguous_keys=ambiguous,
                scope='Exact registered weapon keys in already cached banks only; misses do not prove absent text. No item grants, equips or bank loads.')

def collect_weapon_display_names(reader,title,wanted,locale,*,runtime_module=None,anchors=None):
    """One pure-read collector for supervised preparation and owned sessions.

    Bootstrap accepts only original accessors. A runtime caller supplies its
    verified application module for the exact supported Graphics text detour.
    """
    if not isinstance(wanted,set)or not 0<len(wanted)<=512 or any(type(k)is not int or not 0<k<=0xffffffff for k in wanted):
        raise live.Refusal('At most 512 exact registered weapon keys are required')
    if not isinstance(locale,str)or not locale or len(locale)>32:raise live.Refusal('Explicit bounded game locale required')
    before=check_profiles(reader,title,runtime_module)
    mapping,scope=primary_label_keys(reader,title,wanted)
    if anchors is None:
        import sys
        sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
        from projectmandy_catalog.cached_text import collect
        controls=[row for row in collect(reader,title,limit=8).get('controls',[])if len(row['text'].encode('utf-8'))<=120]
        if len(controls)<2:raise live.Refusal('Two stable typed cached text controls are not yet available')
        anchors={key(row['key'],32):row['text']for row in controls[:2]}
        basis='typed cached node getter'
    else:basis='explicit private controls'
    keys=sorted(wanted|set(anchors)|{value for value in mapping.values()if value})
    capture=collect_text(reader,title,keys,anchors)
    if check_profiles(reader,title,runtime_module)!=before:raise live.Refusal('Accessor qualification changed across text capture')
    after,after_scope=primary_label_keys(reader,title,wanted)
    if after!=mapping or after_scope!=scope:raise live.Refusal('Item primary label mapping changed across text capture')
    report=display_report(capture,wanted,locale,mapping)
    report.update(primary_label_scope=scope,code_profiles=before,control_basis=basis,bank_tokens=capture['bank_tokens'])
    return report


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state',type=Path,required=True)
    parser.add_argument('--catalogue',type=Path,required=True)
    controls=parser.add_mutually_exclusive_group(required=True)
    controls.add_argument('--anchors',type=Path,help='Private JSON object of two to eight observed exact-key text controls')
    controls.add_argument('--typed-controls',action='store_true',help='Collect stable typed cached TextStore controls; no bank requests or native calls')
    parser.add_argument('--locale',required=True,help='Actual game language; not inferred from Windows')
    parser.add_argument('--out',type=Path,required=True)
    args=parser.parse_args();out=private(args.out)
    if out.exists():raise live.Refusal('A new private output is required')
    state=read_json(args.state);home=Path(state['native_environment']['SHVI_HOME']);qualified=read_json(home/'feature_qualification.json')
    if (qualified.get('qualified') is not True or qualified.get('pid')!=state['pid'] or
        str(qualified.get('creation_filetime'))!=str(state['identity']['created']) or
        qualified.get('title_sha256')!=live.TITLE_SHA256):raise live.Refusal('Fresh session-bound feature qualification required')
    engine=state.get('engine',{})
    app=Path(state.get('binary') or engine.get('path',''))
    application_sha=state.get('binary_sha256') or engine.get('sha256')
    if not app.is_file() or hashlib.sha256(app.read_bytes()).hexdigest()!=application_sha:raise live.Refusal('Application no longer matches this session')
    catalogue=read_json(args.catalogue)
    if catalogue.get('version')!=1 or catalogue.get('build')!=1794606036:raise live.Refusal('Unsupported catalogue identity')
    wanted={key(row['key'],32) for row in catalogue['entries'] if row.get('kind')=='weapon'}
    if not 0<len(wanted)<=512:raise live.Refusal('At most512 registered weapon keys may be requested')
    raw_anchors=read_json(args.anchors) if args.anchors else None
    if raw_anchors is not None and not isinstance(raw_anchors,dict):raise live.Refusal('Anchors must be a private exact-key text object')
    verify_owned_identity(state);process=live.Process(state)
    try:
        reader=live.BudgetReader(process.read,64<<20,65536)
        title=int(str(qualified['title_base']),0)
        modules=[(base,size)for base,size,path in process.modules() if Path(path).resolve()==app.resolve()]
        if len(modules)!=1:raise live.Refusal('Exactly one verified application module is required')
        anchors={key(k,32):v for k,v in raw_anchors.items()} if raw_anchors is not None else None
        report=collect_weapon_display_names(reader,title,wanted,args.locale,runtime_module=modules[0],anchors=anchors)
        process.verify();verify_owned_identity(state)
        report.update(pid=state['pid'],creation_filetime=str(state['identity']['created']),application_sha256=application_sha,
                      read_bytes=reader.bytes_read,read_calls=reader.read_calls,
                      catalogue_sha256=hashlib.sha256(args.catalogue.read_bytes()).hexdigest(),
                      anchors_sha256=hashlib.sha256(args.anchors.read_bytes()).hexdigest() if args.anchors else None)
        out.parent.mkdir(parents=True,exist_ok=True);atomic_write(out,json.dumps(report,ensure_ascii=False,indent=2)+'\n')
        print(json.dumps(dict(output=str(out),named=len(report['rows']),unresolved=len(report['unresolved_keys']),ambiguous=len(report['ambiguous_keys']))))
    finally:process.close()

if __name__=='__main__':main()
