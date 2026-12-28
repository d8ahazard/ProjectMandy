// Original host-side vehicle part access. The function addresses and layouts
// follow Kerosene's vehmods.cpp (MIT, (c) 2026 ACDevkit and the Kerosene
// contributors) and the research it credits (letilav0/VISE, menyoo-dx12,
// issue #128, PR #23); see NOTICE.txt. Nothing here is copied code.
#include "vehicle_mods_host.hpp"
#include "../appearance/appearance.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <limits>
#include <mutex>
#include <vector>

namespace pm::features::vehicle_mods {
namespace {
using Resolve=std::uintptr_t(*)(const void*);
using Component=std::uintptr_t(*)(std::uint32_t);
using SlotItem=void(*)(std::uint32_t*,std::uint32_t,std::uint32_t);
struct GameList {std::uint32_t capacity,count;std::uint64_t data,spare[2];};
using SlotList=void(*)(std::uint32_t,GameList*);
using SlotParts=void(*)(std::uint32_t,std::uint32_t,GameList*);
using ListFree=void(*)(std::uint64_t);
using AddPart=void(*)(std::uintptr_t,std::uintptr_t,std::uint32_t,std::uint8_t);

constexpr std::uint32_t kImageBytes=0xb06d000,kStamp=1794606036;
constexpr std::uint32_t kCatalogRva=0xab83eb8,kDatabaseRva=0xab83ec0;
struct Span {std::uint32_t rva,bytes;const char* sha;std::uint32_t group;};
// Exact function extents in build 1794606036 (.pdata, or the final ret for
// leaf functions). None contains a base relocation or a TLS access.
constexpr Span kSpans[]={
    {0xd35050,49,"00167bf5d6d831899e5199e0e8586f7145945df6a286443c0a202073f635edb2",Read},     // vehicle from entity
    {0x4e681d0,101,"3ca3796a908435b8fc3e077fec94ab9c26055f73206c79d87aa9344617dd2dc1",Read},   // mod component
    {0x4e68150,75,"39ecf69a9bb92e9943cb16e3e2d15a7f6e7f98cb87bd553ecec4b5e1af422867",Read},    // mod component (ECS accessor)
    {0x1244dc0,126,"17d9917659796ddb0b4418f98c5e94e56ab99fe7556b851804e33a7749e53cce",Read},   // part in slot
    {0x3816db0,990,"324527f34f840f1c3afbbf4e344ec0c1ca9c5a87282946fa761c1b14deeac0fb",Lists},  // slot list
    {0x3817190,2163,"8a45ca915c16dc945e24b62207704fc282864393587553fae6951ee3f2275a4f",Lists}, // parts for a slot
    {0x4d9c130,5,"a65105ea97b56a3c23d27b6a7267f9f772929f9edb6e867978655c78d57563c7",Lists},    // list free thunk
    {0x4d9c150,5,"87cb966c11acb1b53f1e38c9bd27aa05e3af4c089da0719bc5bf749c797feb48",Lists},    // list free thunk (second hop)
    {0x3d1e560,1097,"cfb871291a407ee9a1262bd119d0337340cdd6c230673195faef1b5752992f6d",Add},   // add part
    {0x50572a0,75,"5b75e12758171a18891a3965a052eb94bf979dae7d97efc31c82acdcf55b30e2",Nitrous}, // nitrous component
};
struct Functions {std::uintptr_t resolve{},component{},component_ecs{},slot_item{},slot_list{},slot_parts{},list_free{},add_part{},nitrous{};const std::uint64_t* catalog{};const std::uint64_t* database{};};

std::mutex lock;std::uintptr_t title{};std::uint64_t image_bytes{};bool consent{},checked{},fixture{};
Functions fn;std::atomic<std::uint32_t> mask{};
struct PreserveError {DWORD saved=GetLastError();~PreserveError(){SetLastError(saved);}};

bool read(std::uintptr_t at,void* out,std::size_t n) noexcept {SIZE_T got{};return at>=0x10000&&n&&at<=(std::numeric_limits<std::uintptr_t>::max)()-n&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),out,n,&got)&&got==n;}
bool pointer_like(std::uint64_t p) noexcept {return p>=0x10000&&(p>>47)==0;}
bool digest(std::uint32_t rva,std::uint32_t n,const char* expected) {
    if(rva>=image_bytes||n>image_bytes-rva)return false;
    std::vector<unsigned char> bytes(n);std::array<unsigned char,32> hash{};
    if(!read(title+rva,bytes.data(),n)||!appearance::sha256(bytes.data(),n,hash))return false;
    for(unsigned i=0;i<32;++i){auto nibble=[](char c){return c<='9'?c-'0':c-'a'+10;};if(hash[i]!=static_cast<unsigned char>(nibble(expected[2*i])*16+nibble(expected[2*i+1])))return false;}
    return true;
}
std::uint32_t verify() {
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 pe{};
    if(!title||image_bytes!=kImageBytes||!read(title,&dos,sizeof(dos))||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||dos.e_lfanew>3500||
       !read(title+static_cast<std::uintptr_t>(dos.e_lfanew),&pe,sizeof(pe))||pe.Signature!=IMAGE_NT_SIGNATURE||pe.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||
       pe.FileHeader.TimeDateStamp!=kStamp||pe.OptionalHeader.SizeOfImage!=kImageBytes)return 0;
    std::uint32_t failed{};for(const auto& span:kSpans)if(!digest(span.rva,span.bytes,span.sha))failed|=span.group;
    std::uint64_t probe{};std::uint32_t result=(Read|Lists|Add|Nitrous)&~failed;
    if(read(title+kCatalogRva,&probe,8)&&read(title+kDatabaseRva,&probe,8))result|=Catalog;
    if(!(result&Read))result=0;
    if(!(result&Catalog))result&=~Add;
    fn={title+0xd35050,title+0x4e681d0,title+0x4e68150,title+0x1244dc0,title+0x3816db0,title+0x3817190,title+0x4d9c130,title+0x3d1e560,title+0x50572a0,
        reinterpret_cast<const std::uint64_t*>(title+kCatalogRva),reinterpret_cast<const std::uint64_t*>(title+kDatabaseRva)};
    return result;
}
std::uint32_t profile() {
    std::lock_guard guard(lock);if(!consent)return 0;
    if(!checked){checked=true;mask=fixture?mask.load():verify();}
    return mask.load();
}
void disable(std::uint32_t bits) noexcept {mask&=~bits;}

// Every function below enters game code; none holds an object with a destructor.
struct Vehicle {std::uint32_t ecs{};std::uintptr_t component{},component_ecs{};};
bool guarded_vehicle(const Functions& f,const void* entity,Vehicle& out) noexcept {
    alignas(16) std::uint64_t handle[2]{};std::memcpy(handle,entity,16);out={};
    __try {
        const auto vehicle=reinterpret_cast<Resolve>(f.resolve)(handle);
        if(!pointer_like(vehicle))return true;
        out.ecs=*reinterpret_cast<const std::uint32_t*>(vehicle+0x9c);
        if(out.ecs){out.component=reinterpret_cast<Component>(f.component)(out.ecs);out.component_ecs=reinterpret_cast<Component>(f.component_ecs)(out.ecs);}
        if(!pointer_like(out.component))out.component=0;
        if(!pointer_like(out.component_ecs))out.component_ecs=0;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){out={};return false;}
}
bool guarded_slot_item(const Functions& f,std::uint32_t ecs,std::uint32_t slot,std::uint32_t& item) noexcept {
    std::uint32_t value{};
    __try {reinterpret_cast<SlotItem>(f.slot_item)(&value,ecs,slot);item=value;return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){item=0;return false;}
}
bool guarded_u32(std::uintptr_t at,std::uint32_t& value) noexcept {
    __try {value=*reinterpret_cast<const std::uint32_t*>(at);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){value=0;return false;}
}
// -1 on a fault or a malformed list; otherwise the full count.
int guarded_fitted(std::uintptr_t component,std::uint32_t* out,std::uint32_t capacity,std::uintptr_t* defs) noexcept {
    __try {
        const auto n=*reinterpret_cast<const std::uint32_t*>(component+0x304);const auto array=*reinterpret_cast<const std::uint64_t*>(component+0x308);
        if(n>4096||(n&&!pointer_like(array)))return -1;
        for(std::uint32_t i=0;i<n&&i<capacity;++i){
            const auto def=reinterpret_cast<const std::uint64_t*>(array)[i];if(!pointer_like(def))return -1;
            out[i]=*reinterpret_cast<const std::uint32_t*>(def+0x20);if(defs)defs[i]=static_cast<std::uintptr_t>(def);
        }
        return static_cast<int>(n);
    }__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
int guarded_list(const Functions& f,std::uint32_t ecs,std::uint32_t slot,bool slots,std::uint32_t* out,std::uint32_t capacity) noexcept {
    GameList list{};
    __try {
        if(slots)reinterpret_cast<SlotList>(f.slot_list)(ecs,&list);
        else reinterpret_cast<SlotParts>(f.slot_parts)(ecs,slot,&list);
        int n=0;
        if(list.count<=65536&&list.count&&pointer_like(list.data)){
            for(std::uint32_t i=0;i<list.count&&i<capacity;++i)out[i]=reinterpret_cast<const std::uint32_t*>(list.data)[i];
            n=static_cast<int>(list.count);
        }
        if(list.data)reinterpret_cast<ListFree>(f.list_free)(list.data);
        return n;
    }__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
// Walks the mod item catalog. With want!=0 it only looks for that item's
// definition. Returns the number of mod items, or -1.
int guarded_catalog(const Functions& f,PmVehicleCatalogItem* out,std::uint32_t capacity,std::uint32_t want,std::uintptr_t* found) noexcept {
    __try {
        const auto catalog=*f.catalog,database=*f.database;
        if(!pointer_like(catalog)||!pointer_like(database))return -1;
        const auto count=*reinterpret_cast<const std::uint32_t*>(catalog+0x14);const auto offsets=*reinterpret_cast<const std::uint64_t*>(catalog+0x18);
        if(!count||count>262144||!pointer_like(offsets))return -1;
        int n=0;
        for(std::uint32_t i=0;i<count;++i){
            const auto offset=reinterpret_cast<const std::uint32_t*>(offsets)[i];if(!offset)continue;
            const auto* entry=reinterpret_cast<const std::uint8_t*>(database+offset);
            if(entry[0x19]!=1)continue;
            const auto hash=*reinterpret_cast<const std::uint32_t*>(entry+0x20);if(!hash)continue;
            if(want){if(hash==want){*found=static_cast<std::uintptr_t>(database+offset);return 1;}continue;}
            if(static_cast<std::uint32_t>(n)<capacity){
                const auto meta=*reinterpret_cast<const std::uint64_t*>(entry+0x10);
                std::uint32_t flags{};
                const auto all=*reinterpret_cast<const std::uint32_t*>(entry+0x2c);const std::uint32_t first=entry[0x70];
                const auto traits=*reinterpret_cast<const std::uint64_t*>(entry+0x50);
                if(pointer_like(traits)&&all>first&&all-first<=64){
                    const auto* ids=reinterpret_cast<const std::uint32_t*>(traits+std::uint32_t{entry[0x71]}*4u);
                    for(std::uint32_t j=0;j<all-first;++j)if(ids[j]==3){flags|=1;break;}
                }
                out[n]={hash,pointer_like(meta)?*reinterpret_cast<const std::uint32_t*>(meta+0x0c):0u,flags};
            }
            ++n;
        }
        return want?0:n;
    }__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
bool guarded_add(const Functions& f,std::uintptr_t component,std::uintptr_t def) noexcept {
    __try {reinterpret_cast<AddPart>(f.add_part)(component,def,0,1);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool guarded_nitrous(const Functions& f,std::uint32_t ecs,float& level,float& capacity) noexcept {
    __try {
        const auto component=reinterpret_cast<Component>(f.nitrous)(ecs);
        if(!pointer_like(component)){level=capacity=0;return true;}
        level=*reinterpret_cast<const float*>(component+0xa4);capacity=*reinterpret_cast<const float*>(component+0xa8);return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){level=capacity=0;return false;}
}
bool guarded_copy(void* to,const void* from,std::size_t n) noexcept {
    __try {std::memcpy(to,from,n);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Resolves a caller's 16-byte entity. A fault switches every reader off.
int vehicle_of(const void* entity,Vehicle& out,std::uint32_t needs) {
    const auto bits=profile();if((bits&needs)!=needs)return Unavailable;
    alignas(16) std::array<std::uint64_t,2> copy{};if(!entity||!guarded_copy(copy.data(),entity,16)||(!copy[0]&&!copy[1]))return Refused;
    if(!guarded_vehicle(fn,copy.data(),out)){disable(Read|Lists|Add|Nitrous);return Fault;}
    return out.ecs?Ok:Refused;
}
int fitted_list(std::uintptr_t component,std::vector<std::uint32_t>& out) {
    out.assign(1024,0);const int n=guarded_fitted(component,out.data(),1024,nullptr);
    if(n<0){out.clear();return Fault;}out.resize(std::min<std::size_t>(static_cast<std::size_t>(n),1024));return Ok;
}
int copy_list(const std::vector<std::uint32_t>& values,std::uint32_t total,std::uint32_t* out,std::uint32_t capacity,std::uint32_t* count) {
    if(!count||(capacity&&!out))return Refused;
    const auto n=std::min<std::size_t>(values.size(),capacity);
    if((n&&!guarded_copy(out,values.data(),n*4))||!guarded_copy(count,&total,4))return Refused;
    return Ok;
}
}
bool configure(void* image,std::uint64_t bytes,bool experimental) noexcept {
    PreserveError preserve;std::lock_guard guard(lock);
    title=reinterpret_cast<std::uintptr_t>(image);image_bytes=bytes;consent=experimental;checked=false;fixture=false;mask=0;
    // The bytes are checked on first use, after the image is fully mapped.
    return consent&&title&&bytes==kImageBytes;
}
#ifdef PM_FEATURE_TEST
bool configure_fixture(const Fixture& value) noexcept {
    std::lock_guard guard(lock);consent=true;checked=false;fixture=true;
    fn={reinterpret_cast<std::uintptr_t>(value.resolve),reinterpret_cast<std::uintptr_t>(value.component),reinterpret_cast<std::uintptr_t>(value.component_ecs),
        reinterpret_cast<std::uintptr_t>(value.slot_item),reinterpret_cast<std::uintptr_t>(value.slot_list),reinterpret_cast<std::uintptr_t>(value.slot_parts),
        reinterpret_cast<std::uintptr_t>(value.list_free),reinterpret_cast<std::uintptr_t>(value.add_part),reinterpret_cast<std::uintptr_t>(value.nitrous_component),value.catalog,value.database};
    mask=Read|Lists|Catalog|Add|Nitrous;return true;
}
#endif
}
using namespace pm::features::vehicle_mods;
namespace {
template<class F>int shielded(F&& body) noexcept {PreserveError preserve;try{return body();}catch(...){return Refused;}}
}
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_mods_capability() noexcept {PreserveError preserve;try{return profile();}catch(...){return 0;}}
extern "C" __declspec(dllexport) int pm_vehicle_mods_slot_item(const void* entity,std::uint32_t slot,std::uint32_t* item) noexcept {
    return shielded([&]{
        if(!item||!slot)return static_cast<int>(Refused);Vehicle car{};const int code=vehicle_of(entity,car,Read);if(code!=Ok)return code;if(!car.component)return static_cast<int>(Refused);
        std::uint32_t value{};if(!guarded_slot_item(fn,car.ecs,slot,value)){disable(Read|Lists|Add);return static_cast<int>(Fault);}
        return guarded_copy(item,&value,4)?static_cast<int>(Ok):static_cast<int>(Refused);
    });
}
extern "C" __declspec(dllexport) int pm_vehicle_mods_kit(const void* entity,std::uint32_t* kit) noexcept {
    return shielded([&]{
        if(!kit)return static_cast<int>(Refused);Vehicle car{};const int code=vehicle_of(entity,car,Read);if(code!=Ok)return code;
        const auto component=car.component_ecs?car.component_ecs:car.component;if(!component)return static_cast<int>(Refused);
        std::uint32_t value{};if(!guarded_u32(component+0x2e0,value)){disable(Read|Lists|Add);return static_cast<int>(Fault);}
        return guarded_copy(kit,&value,4)?static_cast<int>(Ok):static_cast<int>(Refused);
    });
}
extern "C" __declspec(dllexport) int pm_vehicle_mods_fitted(const void* entity,std::uint32_t* out,std::uint32_t capacity,std::uint32_t* count) noexcept {
    return shielded([&]{
        Vehicle car{};const int code=vehicle_of(entity,car,Read);if(code!=Ok)return code;if(!car.component_ecs)return static_cast<int>(Refused);
        std::vector<std::uint32_t> values;if(fitted_list(car.component_ecs,values)!=Ok){disable(Read|Lists|Add);return static_cast<int>(Fault);}
        return copy_list(values,static_cast<std::uint32_t>(values.size()),out,capacity,count);
    });
}
extern "C" __declspec(dllexport) int pm_vehicle_mods_slots(const void* entity,std::uint32_t* out,std::uint32_t capacity,std::uint32_t* count) noexcept {
    return shielded([&]{
        Vehicle car{};const int code=vehicle_of(entity,car,Read|Lists);if(code!=Ok)return code;
        std::vector<std::uint32_t> values(1024);const int n=guarded_list(fn,car.ecs,0,true,values.data(),1024);
        if(n<0){disable(Lists);return static_cast<int>(Fault);}
        values.resize(std::min<std::size_t>(static_cast<std::size_t>(n),1024));return copy_list(values,static_cast<std::uint32_t>(n),out,capacity,count);
    });
}
extern "C" __declspec(dllexport) int pm_vehicle_mods_slot_parts(const void* entity,std::uint32_t slot,std::uint32_t* out,std::uint32_t capacity,std::uint32_t* count) noexcept {
    return shielded([&]{
        if(!slot)return static_cast<int>(Refused);Vehicle car{};const int code=vehicle_of(entity,car,Read|Lists);if(code!=Ok)return code;
        std::vector<std::uint32_t> values(1024);const int n=guarded_list(fn,car.ecs,slot,false,values.data(),1024);
        if(n<0){disable(Lists);return static_cast<int>(Fault);}
        values.resize(std::min<std::size_t>(static_cast<std::size_t>(n),1024));return copy_list(values,static_cast<std::uint32_t>(n),out,capacity,count);
    });
}
extern "C" __declspec(dllexport) int pm_vehicle_mods_catalog(PmVehicleCatalogItem* out,std::uint32_t capacity,std::uint32_t* count) noexcept {
    return shielded([&]{
        if(!(profile()&Catalog))return static_cast<int>(Unavailable);if(!count||(capacity&&!out)||capacity>262144)return static_cast<int>(Refused);
        std::vector<PmVehicleCatalogItem> values(capacity);std::uintptr_t unused{};
        const int n=guarded_catalog(fn,values.data(),capacity,0,&unused);if(n<0){disable(Catalog|Add);return static_cast<int>(Fault);}
        const auto total=static_cast<std::uint32_t>(n);const auto copied=std::min(total,capacity);
        if((copied&&!guarded_copy(out,values.data(),copied*sizeof(PmVehicleCatalogItem)))||!guarded_copy(count,&total,4))return static_cast<int>(Refused);
        return static_cast<int>(Ok);
    });
}
// Fits one catalogue item with the game's own add routine. The fitted list is
// read before (an item already on is never added again) and after the call.
extern "C" __declspec(dllexport) int pm_vehicle_mods_add(const void* entity,std::uint32_t item) noexcept {
    return shielded([&]{
        if(!item)return static_cast<int>(Refused);Vehicle car{};const int code=vehicle_of(entity,car,Read|Catalog|Add);if(code!=Ok)return code;if(!car.component_ecs)return static_cast<int>(Refused);
        std::vector<std::uint32_t> before;if(fitted_list(car.component_ecs,before)!=Ok){disable(Read|Lists|Add);return static_cast<int>(Fault);}
        if(std::find(before.begin(),before.end(),item)!=before.end())return static_cast<int>(AlreadyFitted);
        std::uintptr_t def{};const int found=guarded_catalog(fn,nullptr,0,item,&def);if(found<0){disable(Catalog|Add);return static_cast<int>(Fault);}if(!found||!pointer_like(def))return static_cast<int>(Refused);
        if(!guarded_add(fn,car.component_ecs,def)){disable(Add);return static_cast<int>(Fault);}
        Vehicle again{};if(vehicle_of(entity,again,Read)!=Ok||again.component_ecs!=car.component_ecs)return static_cast<int>(NotTaken);
        std::vector<std::uint32_t> after;if(fitted_list(again.component_ecs,after)!=Ok){disable(Read|Lists|Add);return static_cast<int>(Fault);}
        return std::find(after.begin(),after.end(),item)!=after.end()?static_cast<int>(Ok):static_cast<int>(NotTaken);
    });
}
extern "C" __declspec(dllexport) int pm_vehicle_mods_nitrous(const void* entity,float* level,float* capacity) noexcept {
    return shielded([&]{
        if(!level||!capacity)return static_cast<int>(Refused);Vehicle car{};const int code=vehicle_of(entity,car,Read|Nitrous);if(code!=Ok)return code;
        float now{},most{};if(!guarded_nitrous(fn,car.ecs,now,most)){disable(Nitrous);return static_cast<int>(Fault);}
        return guarded_copy(level,&now,4)&&guarded_copy(capacity,&most,4)?static_cast<int>(Ok):static_cast<int>(Refused);
    });
}
