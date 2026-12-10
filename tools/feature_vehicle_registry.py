"""Export every currently registered resident vehicle key read-only.

Classification mirrors the measured IS_MODEL_A_VEHICLE predicate, including its
normal BF810 exclusion rules and the occupied model-slot resolver. It does not
guess model names from32-bit fields or request/load models. Outputs stay private.
"""
from __future__ import annotations
import argparse,hashlib,json,struct
from pathlib import Path
import appearance_live_probe as live
from pm_runtime import private_output
from qualify_trainer import verify_owned_identity
from feature_catalogue import atomic_write

SPANS=((0x5e523c0,44,'7f8446724106ef1b5f1932a1e8aaed7b0b7286560e8bd6a3c3c9561d306c8172'),
       # The addon detours BF810's entry. Its unmodified table/exclusion body
       # starts atBF830; this census never invokes that detour or a native.
       (0xbf830,195,'c911fb54bf322fc2406dfea7917334dca2bfb6ca9da5ce5e5c004326017466b6'),
       (0x4e929d0,73,'86db61b23877bb26c5c63e36776024332630e4c52560bab8c63250e556959c73'))

PED_SPANS=((0x44604e0,83,'ddc812ac50b7169c96c74d36c05d39cea2ce857909b8d916a5891d6e335fc5d2'),
           (0x20f31c0,44,'92b4c26205f37280c7cd503b6f65206766107df4c0e1bbd5dd78ee90eb5256c2'))

def validate_profile(reader,title):
    for rva,size,sha in SPANS:
        if hashlib.sha256(reader.read(title+rva,size)).hexdigest()!=sha:
            raise live.Refusal('Vehicle registry/predicate fingerprint mismatch')

def validate_model_profile(reader,title):
    validate_profile(reader,title)
    for rva,size,sha in PED_SPANS:
        if hashlib.sha256(reader.read(title+rva,size)).hexdigest()!=sha:
            raise live.Refusal('Original full64 ped-model predicate fingerprint mismatch')

def model_census(reader,title):
    """All resident keys; ped classification follows the original predicate.

    Kind6 means a ped, including animal/human models. It is not a promise of
    safe player substitution, animation compatibility or streaming readiness.
    """
    validate_model_profile(reader,title)
    result=census(reader,title,model_kinds=None)
    for row in result['rows']:row['is_ped']=row['model_type']==6
    result['ped_predicate_verified']=True
    result['classification_scope']='Original IS_MODEL_A_PED full64 lookup mode0 and modelInfo+0x99 low3bits equals6; no human/animal distinction'
    validate_model_profile(reader,title)
    return result

def census(reader,title,*,model_kinds=(5,)):
    if model_kinds is not None and (not isinstance(model_kinds,tuple)or not model_kinds or any(type(k)is not int or not 0<=k<=7 for k in model_kinds)):
        raise live.Refusal('Observed model-kind filter must be a bounded tuple')
    count_address=title+0x76d5cd4;count_word=reader.read(count_address,4);count=live.u32(count_word)
    if not 0<count<=65536:raise live.Refusal('Model registry is unavailable/unbounded')
    pool_address=title+0x76d5c98;pool=reader.read(pool_address,48);slots,stride,capacity,bitmap=live.u64(pool),live.u32(pool,8),live.u32(pool,12),live.u64(pool,40)
    if not slots or not 8<=stride<=4096 or not 0<capacity<=1048576 or capacity*stride>64<<20:raise live.Refusal('Model pool bounds unsupported')
    occupancy=reader.read(bitmap,(capacity+7)//8);pointers=reader.read(slots,capacity*stride)
    bucket_base=title+0x76d5cd0;headers=reader.read(bucket_base,count*88);stable=[];infos={};keys_seen=set();vehicles=[]
    statistics=dict(registered_keys=0,mode0_filtered=0,unresident=0,null_keys=0,resident_types={str(i):0 for i in range(8)})
    for bucket in range(count):
        header=headers[bucket*88:(bucket+1)*88];length=live.u32(header,12);excluded_count=live.u32(header,44)
        if reader.read(bucket_base+bucket*88,88)!=header:
            raise live.Refusal('Model registry/pool changed during full census')
        if length>65536 or excluded_count>65536 or statistics['registered_keys']+length>1048576:raise live.Refusal('Model registry key/exclusion bound exceeded')
        try:
            values=reader.read(live.u64(header,16),length*8) if length else b'';tokens=reader.read(live.u64(header,32),length*4) if length else b''
            excludes=reader.read(live.u64(header,48),excluded_count*4) if excluded_count else b''
        except live.Refusal:
            if (reader.read(bucket_base+bucket*88,88)!=header or reader.read(count_address,4)!=count_word
                    or reader.read(pool_address,48)!=pool):
                raise live.Refusal('Model registry/pool changed during full census') from None
            raise
        excluded={live.u32(excludes,i*4)&0x3fffff for i in range(excluded_count)}
        for address,data in [(live.u64(header,16),values),(live.u64(header,32),tokens),(live.u64(header,48),excludes)]:
            if data:stable.append((address,data))
        statistics['registered_keys']+=length
        for i in range(length):
            key=live.u64(values,i*8)
            if not key:statistics['null_keys']+=1;continue
            if key in keys_seen or key%count!=bucket:
                changed=reader.read(bucket_base+bucket*88,88)!=header
                if changed or reader.read(count_address,4)!=count_word or reader.read(pool_address,48)!=pool:
                    raise live.Refusal('Model registry/pool changed during full census')
                if reader.read(live.u64(header,16),len(values))!=values:
                    raise live.Refusal('Model key/token/exclusion arrays changed during census')
                raise live.Refusal(f'Duplicate/misplaced full64 model key bucket={bucket} key=0x{key:016X} expected_bucket={key%count} duplicate={key in keys_seen} header_changed={changed}')
            keys_seen.add(key);token=live.u32(tokens,i*4);index=token&0x3fffff
            if index in excluded:statistics['mode0_filtered']+=1;continue
            if index==0x3fffff:statistics['unresident']+=1;continue
            if index>=capacity:raise live.Refusal('Model token index exceeds observed pool capacity')
            if not occupancy[index>>3]&(1<<(index&7)):statistics['unresident']+=1;continue
            pointer=live.u64(pointers,index*stride)
            if not pointer:statistics['unresident']+=1;continue
            if pointer not in infos:
                data=reader.read(pointer+0x60,0x3a);infos[pointer]=(live.u64(data),data[0x39]&7)
            stored_key,kind=infos[pointer];statistics['resident_types'][str(kind)]+=1
            if model_kinds is None or kind in model_kinds:vehicles.append(dict(key=f'0x{key:016X}',stored_key=f'0x{stored_key:016X}',model_type=kind,token=f'0x{token:08X}',resident=True,mode0_filtered=False))
    # Refuse a changing view instead of returning a partial list labelled full.
    if (reader.read(count_address,4)!=count_word or reader.read(pool_address,48)!=pool
        or reader.read(bitmap,len(occupancy))!=occupancy or reader.read(slots,len(pointers))!=pointers
        or reader.read(bucket_base,len(headers))!=headers):raise live.Refusal('Model registry/pool changed during full census')
    for address,data in stable:
        if reader.read(address,len(data))!=data:raise live.Refusal('Model key/token/exclusion arrays changed during census')
    for pointer,(key,kind) in infos.items():
        if live.u64(reader.read(pointer+0x60,8))!=key or reader.read(pointer+0x99,1)[0]&7!=kind:raise live.Refusal('Model identity/type changed during census')
    return dict(status='registered_vehicle_census'if model_kinds==(5,)else'registered_model_census',registered_complete=True,resident_only=True,game_catalog_complete=False,bucket_count=count,observed_pool_capacity=capacity,statistics=statistics,rows=vehicles)

def merge_catalogue(catalogue,report):
    if catalogue.get('version')!=1 or catalogue.get('build')!=1794606036 or not report.get('registered_complete'):raise ValueError('Supported complete metadata required')
    if report.get('status')!='registered_vehicle_census' or any(row.get('model_type')!=5 for row in report.get('rows',[])):
        raise ValueError('Only independently classified vehicle observations may enter the vehicle catalog')
    rows=catalogue.get('entries');
    if not isinstance(rows,list) or len(rows)>20000:raise ValueError('Catalogue bound exceeded')
    output=dict(catalogue);vehicles={int(row['key'],16):dict(row) for row in rows if row.get('kind')=='vehicle'};old_count=len(vehicles)
    for row in report['rows']:
        key=int(row['key'],16);existing=vehicles.get(key);stored=int(row['stored_key'],16)
        label=(existing or vehicles.get(stored) or {}).get('label') or f'Vehicle 0x{key:016X}'
        vehicles[key]=dict(existing or {},kind='vehicle',key=f'0x{key:016X}',label=label,category='vehicle',source='private full registered vehicle census',registered_pid=report.get('pid'),registered_creation=report.get('creation_filetime'),stored_key=row['stored_key'])
    output['entries']=[row for row in rows if row.get('kind')!='vehicle']+list(vehicles.values());output['vehicle_census']=dict(pid=report.get('pid'),creation_filetime=report.get('creation_filetime'),registered_vehicles=len(report['rows']),external_or_previous_keys=old_count,union_keys=len(vehicles),game_catalog_complete=False)
    if len(output['entries'])>20000 or len(json.dumps(output).encode())>1<<20:raise ValueError('Merged runtime catalogue exceeds metadata bound')
    return output

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--state',type=Path,required=True);p.add_argument('--qualification',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--catalogue-input',type=Path);p.add_argument('--catalogue-out',type=Path);args=p.parse_args()
    try:
        for output in [args.out,args.catalogue_out]:
            if output:private_output(output)
    except ValueError as error:raise live.Refusal(str(error)) from None
    if bool(args.catalogue_input)!=bool(args.catalogue_out):raise ValueError('Both catalogue input/output are required')
    state=json.loads(args.state.read_text(encoding='utf-8-sig'));q=json.loads(args.qualification.read_text(encoding='utf-8-sig'))
    if not q.get('qualified') or q.get('pid')!=state['pid'] or int(q.get('creation_filetime',0))!=int(state['identity']['created']) or q.get('title_sha256')!=live.TITLE_SHA256:raise live.Refusal('Fresh feature qualification for this process required')
    verify_owned_identity(state);process=live.Process(state)
    try:
        reader=live.BudgetReader(process.read,192<<20,524288);title=int(q['title_base']);validate_profile(reader,title);report=census(reader,title);verify_owned_identity(state);report.update(pid=state['pid'],creation_filetime=str(state['identity']['created']),title_sha256=live.TITLE_SHA256,read_only=True,no_native_calls=True,bytes_read=reader.bytes_read,read_calls=reader.read_calls)
        args.out.parent.mkdir(parents=True,exist_ok=True);atomic_write(args.out,json.dumps(report,indent=2)+'\n')
        if args.catalogue_input:
            if args.catalogue_input.stat().st_size>1<<20:raise ValueError('Input catalogue exceeds bound')
            result=merge_catalogue(json.loads(args.catalogue_input.read_text(encoding='utf-8-sig')),report);atomic_write(args.catalogue_out,json.dumps(result,separators=(',',':'))+'\n')
        print(json.dumps(dict(report=str(args.out),vehicles=len(report['rows']),statistics=report['statistics'],game_catalog_complete=False)))
    finally:process.close()

if __name__=='__main__':main()
