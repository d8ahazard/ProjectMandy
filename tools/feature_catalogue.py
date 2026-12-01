"""Create private metadata-only weapon/vehicle/armor catalogues from explicit sources.

No catalogue, game asset or external trainer implementation is bundled. A registered
weapon capture is preferable to the smaller set of weapon literals used by scripts.
"""
from __future__ import annotations
import argparse, hashlib, json, re, time
from pathlib import Path

PRIVATE = Path('D:/XValkyrie-cache/ProjectMandy')
SOURCE_ROOT = Path(__file__).resolve().parents[1]
BUILD = 1794606036

def private(path):
    path = Path(path).resolve()
    if PRIVATE.resolve() not in path.parents or path == SOURCE_ROOT or SOURCE_ROOT in path.parents:
        raise ValueError('Outputs must stay in the private ProjectMandy cache')
    return path

def atomic_write(path,payload):
    temp=path.with_suffix(path.suffix+'.part');temp.write_text(payload,encoding='utf-8')
    for attempt in range(20):
        try:temp.replace(path);return
        except PermissionError:
            if attempt==19:raise
            time.sleep(.1)

def key(value, bits=64):
    if isinstance(value, bool):
        raise ValueError('Boolean is not an item key')
    number = int(value, 0) if isinstance(value, str) else int(value)
    if not 0 < number < 1 << bits:
        raise ValueError('Invalid item key width/value')
    return number

def read_json(path):
    if path.stat().st_size > 64 << 20:
        raise ValueError('Metadata source exceeds read bound')
    return json.loads(path.read_text(encoding='utf-8-sig'))

def weapon_name_hash(name):
    value=0
    for byte in name.encode('ascii'):
        value=(value+byte)&0xffffffff
        value=(value+(value<<10))&0xffffffff
        value^=value>>6
    value=(value+(value<<3))&0xffffffff
    value^=value>>11
    return (value+(value<<15))&0xffffffff

def apply_weapon_names(catalogue,report):
    rows=report.get('rows',[])
    if not isinstance(rows,list) or len(rows)>4096:
        raise ValueError('Weapon name report exceeds bounds')
    names={}
    for row in rows:
        name=row.get('name','');ident=key(row['key'],32)
        if not re.fullmatch(r'weaponspec_[a-z0-9_]{1,100}',name) or weapon_name_hash(name)!=ident:
            raise ValueError('Weapon name does not hash to its exact registered key')
        if ident in names and names[ident]!=name:
            raise ValueError('Ambiguous weapon name')
        names[ident]=name
    count=0
    for entry in catalogue['entries']:
        if entry['kind']=='weapon' and key(entry['key'],32) in names:
            name=names[key(entry['key'],32)]
            entry['label']=name.removeprefix('weaponspec_').replace('_',' ').title()
            entry['label_basis']='exact weapon-spec name/hash match'
            count+=1
    return count

def literal_rows(text, array):
    block = re.search(r'\b' + re.escape(array) + r'\[\]\s*=\s*\{(.*?)\n\};', text, re.S)
    if not block:
        return []
    # Extract data literals only; never compile or evaluate external source.
    return [(int(k, 16), label) for k, label in re.findall(r'\{0x([0-9a-fA-F]{1,8})u,\s*"([^"\r\n]*)",\s*\d+\}', block.group(1))]

def build(weapon_capture, vehicles, literal_text='', armor_sources=()):
    names = dict(literal_rows(literal_text, 'kWeapons'))
    result, seen = [], set()
    def add(kind, item, label, category, source, state=0):
        item = key(item, 64 if kind == 'vehicle' else 32)
        if not isinstance(label, str) or not label or len(label) > 120 or any(c in label for c in '\r\n\t'):
            raise ValueError('Invalid catalogue label')
        identity = kind, item, state
        if identity in seen:
            return
        seen.add(identity)
        row = dict(kind=kind, key=f'0x{item:016X}' if kind == 'vehicle' else f'0x{item:08X}', label=label, category=category, source=source)
        if state:
            row['state'] = f'0x{key(state,32):08X}'
        result.append(row)
    rows = weapon_capture.get('rows', [])
    if not isinstance(rows, list) or len(rows) > 4096:
        raise ValueError('Registered weapon capture exceeds item bound')
    for row in rows:
        item = key(row['key'],32)
        label = names.get(item, f'Weapon 0x{item:08X}')
        add('weapon', item, label, 'registered_weapon', 'private registered weapon table')
    for item, label in literal_rows(literal_text,'kWeaponCollections'):
        add('weapon_collection', item, label, 'collection replaces carried weapons', 'external shipped-script literal metadata')
    vehicle_count = 0
    for line in vehicles.splitlines():
        line = line.split('#',1)[0].strip()
        if not line:
            continue
        match = re.fullmatch(r'(?:(.*?)\s+)?(0x[0-9a-fA-F]{16})', line)
        if not match:
            raise ValueError('Vehicle metadata requires a full64 key per line')
        item = key(match.group(2))
        add('vehicle', item, match.group(1) or f'Vehicle 0x{item:016X}', 'vehicle', 'external full64 model metadata')
        vehicle_count += 1
        if vehicle_count > 4096:
            raise ValueError('Vehicle metadata exceeds item bound')
    for source in armor_sources:
        rows = source.get('items',source.get('rows',[]))
        if not isinstance(rows,list) or len(rows)>20000:
            raise ValueError('Armor metadata item bound exceeded')
        for row in rows:
            category = row.get('category',row.get('runtime_category'))
            try:
                if key(category,32) != 0xF8BB65BE:  # measured joaat('armortorso')
                    continue
                item = key(row.get('key',row.get('kit',row.get('runtime_key'))),32)
            except (TypeError,ValueError):
                continue
            states=row.get('state_keys',[row.get('state',row.get('runtime_state'))])
            if not isinstance(states,list) or len(states)>4096:
                raise ValueError('Armor variant bound exceeded')
            for raw_state in states:
                try:state=key(raw_state,32)
                except (TypeError,ValueError):continue
                add('armor', item, row.get('label') or f'Armor garment 0x{item:08X} / 0x{state:08X}', 'armortorso', 'private classified wardrobe metadata', state)
    if len(result)>20000:
        raise ValueError('Combined catalogue bound exceeded')
    return dict(version=1,build=BUILD,entries=result,scope='Registered/captured metadata only; runtime validity, compatibility, ownership and persistence are separate')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--weapon-capture',type=Path,required=True)
    p.add_argument('--vehicles',type=Path,required=True)
    p.add_argument('--literal-metadata',type=Path)
    p.add_argument('--weapon-names',type=Path)
    p.add_argument('--armor-metadata',type=Path,action='append',default=[])
    p.add_argument('--out',type=Path,required=True)
    args=p.parse_args();out=private(args.out)
    sources=[args.weapon_capture,args.vehicles,*args.armor_metadata]+([args.literal_metadata] if args.literal_metadata else [])
    result=build(read_json(args.weapon_capture),args.vehicles.read_text(encoding='utf-8-sig'),args.literal_metadata.read_text(encoding='utf-8-sig') if args.literal_metadata else '',[read_json(path) for path in args.armor_metadata])
    if args.weapon_names:
        apply_weapon_names(result,read_json(args.weapon_names));sources.append(args.weapon_names)
    result['provenance']=[dict(path=str(path.resolve()),sha256=hashlib.sha256(path.read_bytes()).hexdigest()) for path in sources]
    payload=json.dumps(result,separators=(',',':'))+'\n'
    if len(payload.encode())>1<<20:
        raise ValueError('Runtime catalogue exceeds1MiB; use bounded metadata sources')
    out.parent.mkdir(parents=True,exist_ok=True);atomic_write(out,payload)
    print(json.dumps(dict(catalogue=str(out),counts={kind:sum(row['kind']==kind for row in result['entries']) for kind in ['weapon','vehicle','armor','weapon_collection']})))

if __name__=='__main__':main()
