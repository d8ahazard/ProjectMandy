// Project Mandy - body controls and body size of the played lead. Original
// code written from the method of the Modmee Character Editor (GPL-3.0-or-later,
// used with its author's permission), which is built on the research and data
// of KLVS and Z-ROX (GPL-3.0-or-later): the body-control store chain and the
// setter are theirs. Credit: "KLVS and Z-ROX". Reached through Kerosene's Body
// Shape (MIT, (c) 2026 ACDevkit and the Kerosene contributors).
#include "body_shape_host.hpp"
#include "../appearance/appearance.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <array>
#include "body_slots.hpp"
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>

namespace pm::features::body_shape {
namespace {
using EntityFromId=std::uintptr_t(__fastcall*)(std::uint32_t);
using SetControl=void(__fastcall*)(std::uintptr_t,std::uint32_t,float);
constexpr std::uint32_t kEntityFromId=0x04d9fa40,kEntityResolve=0x04d9fa60,kSetControl=0x04f95310;
constexpr std::uint32_t kType3=0x0abc3b18,kType1=0x099a9fe8,kType2=0x0a95df30,kBodyType=0x2deefadd;
constexpr float kControlMin=-0.5f,kControlMax=4.0f,kSizeMin=0.8f,kSizeMax=1.25f,kEps=1e-4f;
std::uintptr_t title{};std::uint64_t image_size{};std::atomic<bool> installed{},faulted{};
struct PreserveError {DWORD value=GetLastError();~PreserveError(){SetLastError(value);}};
bool read(std::uintptr_t at,void* output,std::size_t n) noexcept {SIZE_T got{};return at>=0x10000&&n&&at<=(std::numeric_limits<std::uintptr_t>::max)()-n&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),output,n,&got)&&got==n;}
template<class T>bool field(std::uintptr_t at,std::size_t offset,T& value) noexcept {return at<=(std::numeric_limits<std::uintptr_t>::max)()-offset&&read(at+offset,&value,sizeof(value));}
bool hash(std::uint32_t rva,std::uint32_t n,const char* expected) noexcept {
    std::array<unsigned char,1024> data{};std::array<unsigned char,32> result{};
    if(rva>=image_size||n>image_size-rva||n>data.size()||!read(title+rva,data.data(),n)||!appearance::sha256(data.data(),n,result))return false;
    for(unsigned i=0;i<32;++i){auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};if(result[i]!=static_cast<unsigned char>(digit(expected[i*2])*16+digit(expected[i*2+1])))return false;}return true;
}
bool writable(std::uintptr_t at,std::size_t n) noexcept {
    MEMORY_BASIC_INFORMATION page{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&page,sizeof(page))||page.State!=MEM_COMMIT||(page.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto end=reinterpret_cast<std::uintptr_t>(page.BaseAddress)+page.RegionSize;
    return (page.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE))!=0&&at+n<=end;
}
// Each raw game call or store is alone in its own SEH frame.
bool guarded_entity(std::uint32_t id,std::uintptr_t& entity) noexcept {
    __try {entity=reinterpret_cast<EntityFromId>(title+kEntityFromId)(id);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool guarded_set(std::uintptr_t store,std::uint32_t id,float value) noexcept {
    __try {reinterpret_cast<SetControl>(title+kSetControl)(store,id,value);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool guarded_store(std::uintptr_t at,float value) noexcept {
    __try {*reinterpret_cast<volatile float*>(at)=value;return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool guarded_copy(void* to,const void* from,std::size_t n) noexcept {
    __try {auto* t=static_cast<volatile unsigned char*>(to);auto* f=static_cast<const volatile unsigned char*>(from);for(std::size_t i=0;i<n;++i)t[i]=f[i];return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
int fault() noexcept {faulted=true;return Fault;}
bool ready() noexcept {return installed&&!faulted;}
// A ped: its vtable is in the title and its ECS id is set.
bool plausible_ped(std::uintptr_t ped,std::uint32_t& ecs) noexcept {
    std::uintptr_t vtable{};return ped>=0x10000&&field(ped,0,vtable)&&vtable>=title&&vtable<title+image_size&&field(ped,0x9c,ecs)&&ecs!=0;
}
// A component of an object by type: six candidate slots at +0x18+type*6
// (0x1E: none); the slot's pointer is at +0xA0+slot*8.
std::uintptr_t component(std::uintptr_t object,std::uint8_t type) noexcept {
    for(unsigned k=0;k<6;++k){
        std::uint8_t slot{};if(!field(object,0x18+std::size_t(type)*6+k,slot))return 0;
        if(slot!=0x1e){std::uintptr_t value{};return slot<0x1e&&field(object,0xa0+std::size_t(slot)*8,value)?value:0;}
    }
    return 0;
}
enum class Store {Found,Missing,Fault};
Store store_of(std::uintptr_t ped,std::uintptr_t& store) noexcept {
    store=0;std::uint32_t ecs{};if(!plausible_ped(ped,ecs))return Store::Missing;
    std::uint8_t t3{},t1{},t2{};
    // Type indices are filled in at run time; the slot table holds 22 types.
    if(!field(title,kType3,t3)||!field(title,kType1,t1)||!field(title,kType2,t2)||t3>=22||t1>=22)return Store::Missing;
    std::uintptr_t entity{};if(!guarded_entity(ecs,entity))return Store::Fault;
    if(entity<0x10000)return Store::Missing;
    const auto x=component(entity,t3);std::uintptr_t object{},c{},s{};
    if(!x||!field(x,8,object)||!object)return Store::Missing;
    const auto a=component(object,t1);std::uint8_t index=0xff;
    if(!a||!field(a,0x18,c)||!c||!field(c,0xc0+std::size_t(t2),index)||index==0xff||!field(c,0x10+std::size_t(index)*8,s)||s<0x10000)return Store::Missing;
    store=s;return Store::Found;
}
// Batch the costly cross-page reads, but always resolve again after a write.
bool slots_of(std::uintptr_t store,const std::uint32_t* ids,std::uint32_t count,
              std::uintptr_t& values,std::uint32_t* offsets) noexcept {
    std::uintptr_t list{};std::uint32_t n{};
    if(!field(store,0x20,list)||!field(store,0x50,n)||!field(store,0x68,values)||!list||!values||
       list>(std::numeric_limits<std::uintptr_t>::max)()-50000*sizeof(SlotEntry)||
       values>(std::numeric_limits<std::uintptr_t>::max)()-0x40000)return false;
    return find_slots(n,kBodyType,ids,count,offsets,[list](auto first,SlotEntry* entries,auto length){
        return read(list+first*sizeof(SlotEntry),entries,length*sizeof(SlotEntry));
    });
}
bool slot_of(std::uintptr_t store,std::uint32_t id,std::uintptr_t& at) noexcept {
    std::uint32_t offset{};std::uintptr_t base{};
    if(!slots_of(store,&id,1,base,&offset)||offset==0xffffffffu)return false;
    at=base+offset;return true;
}
// The four matrices that carry "size - 1" in their spare w slots; only the
// ones that look like the ped's own (same place, a matching pair) count.
struct SizeMatrices {std::array<std::uintptr_t,4> at{};float now{};};
bool size_matrices(std::uintptr_t ped,SizeMatrices& out) noexcept {
    std::uint32_t ecs{};std::array<float,16> pm{};if(!plausible_ped(ped,ecs)||!read(ped+0x40,pm.data(),sizeof(pm)))return false;
    if(!std::isfinite(pm[7])||std::fabs(pm[7])>0.3f||std::fabs(pm[7]-pm[11])>1e-5f)return false;
    std::uintptr_t oa{},ob{};field(ped,0x28,oa);field(ped,0x38,ob);
    const std::array<std::uintptr_t,4> candidates{ped+0x40,oa>0x10000?oa+0x160:0,oa>0x10000?oa+0x1e0:0,ob>0x10000?ob+0x50:0};
    out={};out.now=1.f+pm[7];
    for(std::size_t k=0;k<candidates.size();++k){
        std::array<float,16> m{};if(!candidates[k]||!read(candidates[k],m.data(),sizeof(m)))continue;
        if(!std::isfinite(m[7])||!std::isfinite(m[11])||std::fabs(m[7])>0.3f||std::fabs(m[7]-m[11])>1e-5f)continue;
        if(std::fabs(m[12]-pm[12])>1.f||std::fabs(m[13]-pm[13])>1.f||std::fabs(m[14]-pm[14])>1.f)continue;
        out.at[k]=candidates[k];
    }
    return true;
}
}
bool configure(void* image,std::uint64_t bytes,bool experimental) noexcept {
    PreserveError preserve;if(installed)return title==reinterpret_cast<std::uintptr_t>(image)&&image_size==bytes;
    if(!experimental||!image||bytes<=kType3+1)return false;title=reinterpret_cast<std::uintptr_t>(image);image_size=bytes;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 pe{};
    if(!field(title,0,dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||dos.e_lfanew>3500||!field(title,static_cast<std::size_t>(dos.e_lfanew),pe)||pe.Signature!=IMAGE_NT_SIGNATURE||pe.FileHeader.TimeDateStamp!=1794606036||pe.OptionalHeader.SizeOfImage!=bytes||pe.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||
       !hash(kEntityFromId,27,"fcf7ee4ae7c8b5c893c2309c5c680fc77322e25ad1d26112d30bd058ad1b56c8")||
       !hash(kEntityResolve,119,"a941b897378a1dfd0b2e214075572c8e7d1ab540d58ee57a59eaae7a6a68326c")||
       !hash(kSetControl,673,"b662f107bab490cfe5eaba7e92bfc0adce08511bda46416d9f9d5e75236805de"))return false;
    installed=true;return true;
}
}
using namespace pm::features::body_shape;
extern "C" __declspec(dllexport) std::uint32_t pm_body_shape_capability() noexcept {return ready()?1u:0u;}
extern "C" __declspec(dllexport) int pm_body_shape_read(std::uint64_t ped,const std::uint32_t* ids,std::uint32_t count,float* values,std::uint8_t* present) noexcept {
    PreserveError preserve;if(!ready()||!ids||!values||!present||!count||count>256)return Refused;
    std::uintptr_t store{};const auto found=store_of(static_cast<std::uintptr_t>(ped),store);if(found==Store::Fault)return fault();if(found!=Store::Found)return Refused;
    std::array<std::uint32_t,256> want{};if(!guarded_copy(want.data(),ids,std::size_t(count)*4))return Refused;
    std::array<float,256> got{};std::array<std::uint8_t,256> has{};
    std::array<std::uint32_t,256> offsets{};std::uintptr_t base{};
    if(!slots_of(store,want.data(),count,base,offsets.data()))return Refused;
    for(std::uint32_t i=0;i<count;++i){
        float value{};
        if(offsets[i]!=0xffffffffu&&field(base,offsets[i],value)&&std::isfinite(value)){got[i]=value;has[i]=1;}
    }
    return guarded_copy(values,got.data(),std::size_t(count)*4)&&guarded_copy(present,has.data(),count)?Applied:Refused;
}
extern "C" __declspec(dllexport) int pm_body_shape_write(std::uint64_t ped,std::uint32_t id,float expected,float value,float* readback) noexcept {
    PreserveError preserve;if(!ready()||!readback||!std::isfinite(value)||!std::isfinite(expected)||value<kControlMin-kEps||value>kControlMax+kEps)return Refused;
    std::uintptr_t store{},at{};const auto found=store_of(static_cast<std::uintptr_t>(ped),store);if(found==Store::Fault)return fault();if(found!=Store::Found||!slot_of(store,id,at))return Refused;
    float now{};if(!field(at,0,now)||!std::isfinite(now))return Refused;
    if(std::fabs(now-expected)>kEps)return Stale;
    if(!guarded_set(store,id,value))return fault();
    std::uintptr_t again{};float after{};if(!slot_of(store,id,again)||!field(again,0,after))return NotApplied;
    if(!guarded_copy(readback,&after,sizeof(after)))return Refused;
    return std::isfinite(after)&&std::fabs(after-value)<=kEps?Applied:NotApplied;
}
extern "C" __declspec(dllexport) int pm_body_shape_size_read(std::uint64_t ped,float* size) noexcept {
    PreserveError preserve;if(!ready()||!size)return Refused;SizeMatrices m{};
    if(!size_matrices(static_cast<std::uintptr_t>(ped),m))return Refused;
    return guarded_copy(size,&m.now,sizeof(m.now))?Applied:Refused;
}
extern "C" __declspec(dllexport) int pm_body_shape_size_write(std::uint64_t ped,float expected,float value,float* readback) noexcept {
    PreserveError preserve;if(!ready()||!readback||!std::isfinite(value)||!std::isfinite(expected)||value<kSizeMin||value>kSizeMax)return Refused;
    SizeMatrices m{};if(!size_matrices(static_cast<std::uintptr_t>(ped),m))return Refused;
    if(std::fabs(m.now-expected)>kEps)return Stale;
    const float w=value-1.f;
    for(const auto at:m.at){
        if(!at)continue;std::array<float,16> before{};
        if(!read(at,before.data(),sizeof(before))||!writable(at+0x1c,0x14))continue;
        if(std::fabs(before[7]-w)<1e-5f&&std::fabs(before[11]-w)<1e-5f)continue;
        if(!guarded_store(at+0x1c,w)||!guarded_store(at+0x2c,w))return fault();
    }
    SizeMatrices after{};if(!size_matrices(static_cast<std::uintptr_t>(ped),after))return NotApplied;
    if(!guarded_copy(readback,&after.now,sizeof(after.now)))return Refused;
    return std::fabs(after.now-value)<=kEps?Applied:NotApplied;
}
