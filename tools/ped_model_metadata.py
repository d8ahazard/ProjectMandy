"""Bounded read-only ped alias snapshot under independently verified model guards."""
from __future__ import annotations
import hashlib
import appearance_live_probe as live
import feature_vehicle_registry as models

NAME_LAYOUT=(0x1831350,3230,'ebc0a6861ed9923a306a88b2b8f98dfd4aeb1869b5049f35e726563a1c56bea6')
SPECIES_LAYOUTS=(
    (0x18315B5,11,'d428c03c87f66a8ce7244c2acaf57f2c7cd46d06e403ad9d02471d2306f395bb'),
    (0x3768520,32,'0820f1de9ab3203a75f28c6a76c49d08c15d3c219fc2abb702aeb21bdeb3cbad'),
    (0x2144D20,67,'6f12e12284c4207baef8eb51bcb623c5b27431436f6d82eb07e6f2f72cea5a38'),
    (0x4EAD9E0,16,'efb6e207f4b6a9b2916b1bc3577d2733b782eedf3d37c5868c4d85efadebe712'),
    (0x4EAD9F0,17,'061e24f6521aafb9f863ef47a494cea847ec7b48c01bc21dd780d76ca9996460'),
)


def validate_species_profile(reader,title):
    for rva,size,digest in SPECIES_LAYOUTS:
        body=reader.read(title+rva,size)
        if len(body)!=size or hashlib.sha256(body).hexdigest()!=digest:
            raise live.Refusal('Ped species initializer/predicate differs from qualified title')
        if reader.read(title+rva,size)!=body:
            raise live.Refusal('Ped species initializer/predicate changed during validation')

def collect(reader,title):
    def guard():
        models.validate_model_profile(reader,title)
        rva,size,digest=NAME_LAYOUT
        if hashlib.sha256(reader.read(title+rva,size)).hexdigest()!=digest:raise live.Refusal('Ped model source/alias initializer differs from qualified title')
        validate_species_profile(reader,title)
    guard();census=models.model_census(reader,title);pool=reader.read(title+0x76d5c98,48)
    slots,stride,capacity,bitmap=live.u64(pool),live.u32(pool,8),live.u32(pool,12),live.u64(pool,40)
    if not 8<=stride<=4096 or not 0<capacity<=1048576 or capacity*stride>64<<20:raise live.Refusal('Ped model pool bounds unsupported')
    rows=[];stable=[]
    for row in census['rows']:
        if row['model_type']!=6:continue
        key=int(row['key'],0);index=int(row['token'],0)&0x3fffff
        if index>=capacity or not reader.read(bitmap+(index>>3),1)[0]&(1<<(index&7)):raise live.Refusal('Registered ped slot is no longer resident')
        pointer=live.u64(reader.read(slots+index*stride,8));data=reader.read(pointer+0x60,0x208)
        if live.u64(data)!=key or data[0x39]&7!=6 or live.u32(data,8)!=live.u32(data,0x1bc):raise live.Refusal('Ped identity/type/Name alias changed')
        stable.append((pointer+0x60,data[:12]));stable.append((pointer+0x99,data[0x39:0x3a]));stable.append((pointer+0x21c,data[0x1bc:0x1c0]))
        species=live.u32(data,0x204);stable.append((pointer+0x264,data[0x204:0x208]))
        rows.append(dict(key=row['key'],model_type=6,name32=f'0x{live.u32(data,0x1bc):08X}',
            species_key=f'0x{species:08X}',species_predicate_verified=True,
            animal_species=species not in (0,0xF6A70676),player_substitution_verified=False))
    for address,data in stable:
        if reader.read(address,len(data))!=data:raise live.Refusal('Registered ped alias generation changed')
    if reader.read(title+0x76d5c98,48)!=pool:raise live.Refusal('Ped model pool changed')
    guard()
    return dict(schema='ProjectMandy.RegisteredPedModels',version=1,read_only=True,no_native_calls=True,
        title_sha256=live.TITLE_SHA256,registered_complete=True,installation_complete=False,
        model_kind_predicate_verified=True,name_alias_layout_verified=True,species_predicate_verified=True,items=rows)
