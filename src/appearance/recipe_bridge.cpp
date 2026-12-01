#include "recipe_bridge.hpp"
#include "appearance.hpp"
#include "transient.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>

namespace pm::appearance::recipe {
namespace {
using transient::ApplyResult;
using transient::Descriptor;
using transient::EmptyCapture;
constexpr unsigned nibble(char c){return c<='9'?c-'0':c-'a'+10;}
constexpr std::array<unsigned char,32> digest(const char* p){
 std::array<unsigned char,32> out{};
 for(unsigned i=0;i<32;++i)out[i]=static_cast<unsigned char>(nibble(p[i*2])*16+nibble(p[i*2+1]));
 return out;
}
// Hash, acquisition, disposal, cache identity, row expansion, and merge chain.
constexpr std::array<Span,profile_parts> spans{{
 {0x27978e0,163,digest("001617b53e7e2f0f832840b9e2bee67651fb54abdd393daeea39b7acba79ebed")},
 {0xb46a10,1812,digest("3e125587a5b2be32fb29b2d6c88dbcca26a24643a4bb9d22dde05f32d73f75c4")},
 {0xc3c670,356,digest("9bf33b71d2cb1ba1366b347651b2600cd8c89ca12132e91bb5703e9a61e303aa")},
 {0xb47170,88,digest("645ea68926b8b206de771881c3224d2745035616c080a9f183ef40173ab2183c")},
 {0x2774620,36,digest("420f8ab4355899490097ad98a789cf3a9c0f90ec4cfc9dbdb86c191430e7b4c0")},
 {0x2774650,826,digest("1023a8219b11df0af07f477e462576edea20a632c6edcbfc34b56b8b40f34889")},
 {0x50382e0,90,digest("1d69107d3ce33b660116a9730c6b4d65924e33b31a38b697646dd7867dc9431c")},
 {0x2795d70,83,digest("e570cb143df94c24a8864570fc691f74ba4b4b01b1e78ed4fe0041cb3423a186")},
 {0x19e4e60,151,digest("cd35a9fb4a451cea198653cd79d96e9a13b705009b6a2bc760c68bb522105902")},
 {0x6fbc0,33,digest("cd892a2017a693b1e0bbf397fa076bb8abddd81596bbc043ebfe72c26ca4f9a9")},
 {0xfe8650,231,digest("d0f1a0d9026239e1d877a125c86cc71b0e76c14cae53c2c0127cfa16446fbf5a")},
 {0x118dd90,121,digest("82d3493f9369cab020fcbc08cd0ea99a0c49957faa1317e8c09637349beaa12d")},
 {0x118e2b0,1275,digest("46b68cec02d1b7ae236b75280ab377f576335737c9a9719a54daaf92256d499e")},
 {0x2778940,253,digest("cd8e29e23b0a42a94ef042ab96145cefade9b0eb75053574f8dc698b3e3b1d06")}
}};
struct Binding {
 std::uintptr_t base=0;std::uint64_t size=0;bool consent=false;
 std::uint32_t timestamp=1794606036;
 std::array<Span,profile_parts> spans=recipe::spans;
 std::uint32_t cache_count_rva=0x7895a20,cache_data_rva=0x7895a28;
} binding;
std::mutex access;
struct Owned {
 Descriptor desc{};std::uint32_t key=0,state=0,category=0;std::uintptr_t resource=0;
 bool held=false,poisoned=false,merged=false;
} owned;
struct PreserveError { DWORD saved=GetLastError(); ~PreserveError(){SetLastError(saved);} };
bool readable(std::uintptr_t ptr, std::size_t bytes) noexcept {
    if (ptr<0x10000 || !bytes || ptr>(std::numeric_limits<std::uintptr_t>::max)()-bytes) return false;
    const auto end=ptr+bytes;
    for (unsigned regions=0; ptr<end && regions<64; ++regions) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(ptr),&info,sizeof(info)) || info.State!=MEM_COMMIT ||
            (info.Protect&(PAGE_GUARD|PAGE_NOACCESS)) || !(info.Protect&(PAGE_READONLY|PAGE_READWRITE|
            PAGE_WRITECOPY|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return false;
        const auto start=reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        if (!info.RegionSize || start>(std::numeric_limits<std::uintptr_t>::max)()-info.RegionSize) return false;
        const auto next=start+info.RegionSize;
        if(next<=ptr) return false;
        ptr=(std::min)(next,end);
    }
    return ptr==end;
}
bool copy(std::uintptr_t ptr, void* out, std::size_t bytes) noexcept {
    if(!readable(ptr,bytes)) return false;
    __try {std::memcpy(out,reinterpret_cast<void*>(ptr),bytes);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool profile() noexcept {
    if(!binding.base || binding.size>UINT32_MAX || binding.size<4096 ||
       binding.base>(std::numeric_limits<std::uintptr_t>::max)()-binding.size) return false;
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    if(!copy(binding.base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
       dos.e_lfanew<0 || dos.e_lfanew>3500 || !copy(binding.base+dos.e_lfanew,&nt,sizeof(nt))) return false;
    return nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64 &&
        nt.FileHeader.TimeDateStamp==binding.timestamp && nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        nt.OptionalHeader.SizeOfImage==binding.size;
}
template<std::size_t N> bool fingerprints(const std::array<Span,N>& spans) noexcept {
    if(!profile()) return false;
    for(const auto& span:spans) {
        if(!span.bytes || span.bytes>2048 || span.rva>binding.size || span.bytes>binding.size-span.rva) return false;
        const auto address=binding.base+span.rva;
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<void*>(address),&info,sizeof(info)) || info.State!=MEM_COMMIT ||
           (info.Protect&(PAGE_GUARD|PAGE_NOACCESS)) || !(info.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|
           PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return false;
        std::array<unsigned char,2048> bytes{};std::array<unsigned char,32> hash{};
        if(!copy(address,bytes.data(),span.bytes) || !sha256(bytes.data(),span.bytes,hash) || hash!=span.hash) return false;
    }
    return true;
}
bool ped_handle(std::uint64_t ptr,std::uint32_t& handle) noexcept {
    if(ptr>(std::numeric_limits<std::uintptr_t>::max)()-0xa0 || !readable(static_cast<std::uintptr_t>(ptr),0xa0)) return false;
    return copy(static_cast<std::uintptr_t>(ptr)+0x9c,&handle,4) && (handle&0x3e0000)==0x60000;
}
struct SourceSpan{const SourceRow* rows;std::uint32_t count,padding;};
static_assert(sizeof(SourceSpan)==16);
using Hash=std::uint32_t(*)(const SourceRow*,std::int32_t);
using Acquire=void*(*)(const Descriptor*,std::uint32_t,const void*,const SourceSpan*);
using Dispose=void(*)(const Descriptor*);
using CacheKey=void(*)(std::uint32_t*,const Descriptor*);
using Merge=bool(*)(void*,const Descriptor*,std::uint8_t,void*,const EmptyCapture*,const EmptyCapture*);
bool write_descriptor(void* out,const Descriptor& value) noexcept {
    __try{std::memcpy(out,&value,sizeof(value));return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool hash_row(const SourceRow* row,std::uint32_t& hash) noexcept {
    __try{hash=reinterpret_cast<Hash>(binding.base+binding.spans[0].rva)(row,1);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool cache_key(const Descriptor* desc,std::array<std::uint32_t,2>& key) noexcept {
    __try{reinterpret_cast<CacheKey>(binding.base+binding.spans[3].rva)(key.data(),desc);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
int acquire(const Descriptor* desc,const SourceRow* row,std::uintptr_t& resource) noexcept {
    alignas(16) const std::array<float,4> origin{};
    const SourceSpan source{row,1,0};
    __try{
        resource=reinterpret_cast<std::uintptr_t>(reinterpret_cast<Acquire>(binding.base+binding.spans[1].rva)(desc,0x1d,origin.data(),&source));
        return static_cast<int>(resource?ApplyResult::Accepted:ApplyResult::EngineRejected);
    }__except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
int dispose(const Descriptor* desc) noexcept {
    __try{reinterpret_cast<Dispose>(binding.base+binding.spans[2].rva)(desc);return 0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
int submit_merge(std::uint64_t ped,const Descriptor* desc) noexcept {
    const EmptyCapture first{},second{};
    __try{return static_cast<int>(reinterpret_cast<Merge>(binding.base+binding.spans[8].rva)(
        reinterpret_cast<void*>(ped),desc,1,nullptr,&first,&second)?ApplyResult::Accepted:ApplyResult::EngineRejected);}
    __except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
bool fresh(const Descriptor& desc) noexcept {
    std::array<std::uint32_t,2> key{};
    if(!cache_key(&desc,key))return false;
    const auto ca=binding.base+binding.cache_count_rva,pa=binding.base+binding.cache_data_rva;
    std::uint32_t count=0;std::uintptr_t data=0;
    if(binding.cache_count_rva>binding.size || binding.cache_data_rva>binding.size ||
       4>binding.size-binding.cache_count_rva || 8>binding.size-binding.cache_data_rva ||
       !copy(ca,&count,4)||!copy(pa,&data,8)||!count||count>8192||(count&(count-1)))return false;
    if(data>(std::numeric_limits<std::uintptr_t>::max)()-static_cast<std::size_t>(count)*272)return false;
    auto index=(key[0]>>7)&(count-1);
    for(std::uint32_t seen=0;seen<count;++seen,index=(index+1)&(count-1)){
        std::array<unsigned char,272> group{},again{};
        const auto at=data+static_cast<std::size_t>(index)*272;
        if(!copy(at,group.data(),group.size()))return false;
        bool empty=false;
        for(unsigned slot=0;slot<16;++slot){
            empty|=group[slot]==0x80;
            if(group[slot]!=(key[0]&127))continue;
            std::uint32_t k=0,s=0;
            std::memcpy(&k,group.data()+16+slot*16,4);std::memcpy(&s,group.data()+20+slot*16,4);
            if(k==key[0]&&s==key[1])return false;
        }
        if(empty){
            std::uint32_t count_after=0;std::uintptr_t data_after=0;
            return copy(at,again.data(),again.size())&&again==group&&copy(ca,&count_after,4)&&
                copy(pa,&data_after,8)&&count_after==count&&data_after==data;
        }
    }
    return false;
}
bool matches(std::uint64_t low,std::uint32_t high) noexcept {
    return owned.held&&!owned.poisoned&&owned.desc.key==static_cast<std::uint32_t>(low)&&
        owned.desc.state==static_cast<std::uint32_t>(low>>32)&&owned.desc.flags==high;
}
std::uint32_t present() noexcept {
    constexpr auto invalid=UINT32_MAX;
    if(!owned.held||owned.poisoned||!owned.resource)return invalid;
    const auto resource=owned.resource;
    if(resource>(std::numeric_limits<std::uintptr_t>::max)()-0x3ec)return invalid;
    Descriptor actual{};
    std::array<unsigned char,16> fields{},again{};
    if(!copy(resource+0x3e0,&actual,12)||std::memcmp(&actual,&owned.desc,12)||
       !copy(resource+0x270,fields.data(),fields.size()))return invalid;
    std::uint32_t capacity=0,count=0;std::uintptr_t parts=0;
    std::memcpy(&capacity,fields.data(),4);std::memcpy(&count,fields.data()+4,4);std::memcpy(&parts,fields.data()+8,8);
    if(capacity>4096||count>capacity||(capacity&&!parts)||
       parts>(std::numeric_limits<std::uintptr_t>::max)()-static_cast<std::size_t>(count)*128||
       (count&&!readable(parts,static_cast<std::size_t>(count)*128)))return invalid;
    std::uint32_t found=0;
    for(std::uint32_t i=0;i<count;++i){
        std::array<unsigned char,128> part{},check{};
        const auto address=parts+static_cast<std::size_t>(i)*128;
        if(!copy(address,part.data(),part.size()))return invalid;
        std::uint32_t key=0,state=0,category=0;
        std::memcpy(&key,part.data()+0x50,4);std::memcpy(&state,part.data()+0x3c,4);std::memcpy(&category,part.data()+0x54,4);
        if(key==owned.key&&state==owned.state){if(category!=owned.category||++found>1)return invalid;}
        if(!copy(address,check.data(),check.size())||check!=part)return invalid;
    }
    Descriptor check{};
    if(!copy(resource+0x270,again.data(),again.size())||again!=fields||
       !copy(resource+0x3e0,&check,12)||std::memcmp(&actual,&check,12))return invalid;
    return found;
}
int guard() noexcept {
    if(!binding.base)return static_cast<int>(ApplyResult::Unconfigured);
    if(!fingerprints(binding.spans))return static_cast<int>(ApplyResult::UnsupportedImage);
    if(!binding.consent)return static_cast<int>(ApplyResult::ExperimentalConsentRequired);
    return 0;
}
bool install(const Binding& value) noexcept {
    if(owned.held||owned.poisoned)return false;
    binding=value;
    if(!fingerprints(binding.spans)){binding={};return false;}
    HMODULE module=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&pm_body_recipe_capability),&module)){binding={};return false;}
    return true;
}
}
bool configure(void* base,std::uint64_t size,bool consent) noexcept {
    PreserveError error;std::lock_guard lock(access);
    return install({reinterpret_cast<std::uintptr_t>(base),size,consent});
}
#ifdef PM_APPEARANCE_TEST
bool configure_fixture(const FixtureProfile& value,bool consent) noexcept {
    PreserveError error;std::lock_guard lock(access);
    Binding candidate{reinterpret_cast<std::uintptr_t>(value.base),value.size,consent,value.timestamp};
    candidate.spans=value.spans;candidate.cache_count_rva=value.cache_count_rva;candidate.cache_data_rva=value.cache_data_rva;
    return install(candidate);
}
#endif
std::uint32_t capability() noexcept {
    PreserveError error;std::lock_guard lock(access);return fingerprints(binding.spans)?1u:0u;
}
int prepare(std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* out) noexcept {
    PreserveError error;std::lock_guard lock(access);
    if(const auto result=guard())return result;
    if(owned.held||owned.poisoned)return static_cast<int>(ApplyResult::EngineRejected);
    std::uint32_t category=0,context=0;
    if(key==0xc4a50ff5&&state==0x44e21c90){category=0x560bfb65;context=0x3a30a5f3;}
    if(key==0x7d49e472&&state==0x339ebdba){category=0x2a7a13a4;context=0xb2a72a35;}
    if(!category||!out)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::uint32_t handle=0;if(!ped_handle(ped,handle))return static_cast<int>(ApplyResult::InvalidPed);
    const Descriptor empty{};
    if(!write_descriptor(out,empty))return static_cast<int>(ApplyResult::InvalidDescriptor);
    const SourceRow row{key,state,state,category,context};std::uint32_t hash=0;
    if(!hash_row(&row,hash)||!hash)return static_cast<int>(ApplyResult::EngineRejected);
    const Descriptor desc{hash,0,0xff0f0002};
    if(!fresh(desc))return static_cast<int>(ApplyResult::EngineRejected);
    owned={desc,key,state,category,0,true,false,false};
    const auto result=acquire(&desc,&row,owned.resource);
    if(result==static_cast<int>(ApplyResult::EngineRejected)){owned={};return result;}
    if(result||!write_descriptor(out,desc)){owned.poisoned=true;return static_cast<int>(ApplyResult::EngineFault);}
    return 0;
}
std::uint32_t matches_public(std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state) noexcept {
    PreserveError error;std::lock_guard lock(access);
    return matches(low,high)&&owned.key==key&&owned.state==state?1u:0u;
}
std::uint32_t definition_present(std::uint64_t low,std::uint32_t high) noexcept {
    PreserveError error;std::lock_guard lock(access);
    return !guard()&&matches(low,high)?present():UINT32_MAX;
}
int merge(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept {
    PreserveError error;std::lock_guard lock(access);
    if(const auto result=guard())return result;
    if(!matches(low,high)||owned.merged)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::uint32_t handle=0;if(!ped_handle(ped,handle))return static_cast<int>(ApplyResult::InvalidPed);
    if(present()!=1)return static_cast<int>(ApplyResult::EngineRejected);
    const auto result=submit_merge(ped,&owned.desc);
    if(result==0)owned.merged=true;
    if(result==static_cast<int>(ApplyResult::EngineFault))owned.poisoned=true;
    return result;
}
int release(std::uint64_t low,std::uint32_t high) noexcept {
    PreserveError error;std::lock_guard lock(access);
    if(const auto result=guard())return result;
    if(!matches(low,high))return static_cast<int>(ApplyResult::InvalidDescriptor);
    // Set the terminal marker before entering the engine: a fault must not
    // cause an automatic second decrement of the same owner lease.
    owned.held=false;owned.poisoned=true;
    const auto result=dispose(&owned.desc);
    if(result==0)owned={};
    return result;
}
}
extern "C" __declspec(dllexport) std::uint32_t pm_body_recipe_capability() noexcept{return pm::appearance::recipe::capability();}
extern "C" __declspec(dllexport) int pm_prepare_body_recipe(std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* out) noexcept{return pm::appearance::recipe::prepare(ped,key,state,out);}
extern "C" __declspec(dllexport) std::uint32_t pm_body_recipe_matches(std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state) noexcept{return pm::appearance::recipe::matches_public(low,high,key,state);}
extern "C" __declspec(dllexport) std::uint32_t pm_body_recipe_definition_present(std::uint64_t low,std::uint32_t high) noexcept{return pm::appearance::recipe::definition_present(low,high);}
extern "C" __declspec(dllexport) int pm_merge_body_recipe(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept{return pm::appearance::recipe::merge(ped,low,high);}
extern "C" __declspec(dllexport) int pm_release_body_recipe(std::uint64_t low,std::uint32_t high) noexcept{return pm::appearance::recipe::release(low,high);}
