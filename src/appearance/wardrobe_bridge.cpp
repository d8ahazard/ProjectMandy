#include "wardrobe_bridge.hpp"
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

namespace pm::appearance::wardrobe {
namespace {
using transient::ApplyResult;
using transient::Descriptor;
using transient::EmptyCapture;
constexpr unsigned nibble(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }
constexpr std::array<unsigned char,32> digest(const char* text) {
    std::array<unsigned char,32> value{};
    for (unsigned i=0; i<32; ++i) value[i]=static_cast<unsigned char>(nibble(text[i*2])*16+nibble(text[i*2+1]));
    return value;
}
struct Span { std::uint32_t rva, bytes; std::array<unsigned char,32> hash; };
constexpr std::array<Span,5> merge_spans{{
    {0x19e4e60,151,digest("cd35a9fb4a451cea198653cd79d96e9a13b705009b6a2bc760c68bb522105902")},
    {0x6fbc0,33,digest("cd892a2017a693b1e0bbf397fa076bb8abddd81596bbc043ebfe72c26ca4f9a9")},
    {0xfe8650,231,digest("d0f1a0d9026239e1d877a125c86cc71b0e76c14cae53c2c0127cfa16446fbf5a")},
    {0x118dd90,121,digest("82d3493f9369cab020fcbc08cd0ea99a0c49957faa1317e8c09637349beaa12d")},
    {0x118e2b0,1275,digest("46b68cec02d1b7ae236b75280ab377f576335737c9a9719a54daaf92256d499e")}
}};
constexpr std::array<Span,4> remove_spans{{
    {0x19e50c0,70,digest("5f6fb0e8bfd9c03b082b166037a59d12cb0164040ba83f6ec1041d124f92b80d")},
    {0x39989b0,162,digest("dd455158f813039bd163bc735826d95ee8c9c8bde664616baa4d685551367a55")},
    {0x27a9bc0,331,digest("2240ef408c688f11cb125497d38498358db7ccdcee34afab389b6cf88d0e1fef")},
    {0x2798b60,1720,digest("94026d9036733345b834a4374b7780714746091bd5e8d3a675267839d9066d46")}
}};
constexpr Span lookup_span{0x2778940,253,digest("cd8e29e23b0a42a94ef042ab96145cefade9b0eb75053574f8dc698b3e3b1d06")};
struct Binding {
    std::uintptr_t base=0; std::uint64_t size=0; bool consent=false;
    std::uint32_t timestamp=1794606036;
    std::array<Span,5> merge=merge_spans;
    std::array<Span,4> remove=remove_spans;
    Span lookup=lookup_span;
    std::uint32_t cache_count_rva=0x7895a20,cache_data_rva=0x7895a28;
} binding;
std::mutex access;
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
using Merge=bool(*)(void*,const Descriptor*,std::uint8_t,void*,const EmptyCapture*,const EmptyCapture*);
using Remove=void(*)(std::uint32_t,std::uint32_t,std::uint32_t);
int submit_merge(Merge call,void* ped,const Descriptor* desc,const EmptyCapture* a,const EmptyCapture* b) noexcept {
    __try {return static_cast<int>(call(ped,desc,1,nullptr,a,b)?ApplyResult::Accepted:ApplyResult::EngineRejected);}
    __except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
int submit_remove(Remove call,std::uint32_t handle,std::uint32_t key) noexcept {
    __try {call(handle,key,0);return static_cast<int>(ApplyResult::Accepted);}
    __except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
}
bool install(const Binding& candidate) noexcept {
    binding=candidate;
    if(!fingerprints(binding.merge)){binding={};return false;}
    HMODULE owner=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&pm_merge_clothing_kit),&owner)){binding={};return false;}
    return true;
}
bool configure(void* base,std::uint64_t size,bool consent) noexcept {
    PreserveError error;std::lock_guard lock(access);
    return install({reinterpret_cast<std::uintptr_t>(base),size,consent});
}
bool body_profile() noexcept {
    return fingerprints(binding.merge) && fingerprints(binding.remove) && fingerprints(std::array{binding.lookup});
}
std::uint32_t capability(bool remove,bool body_detail=false) noexcept {
    PreserveError error;std::lock_guard lock(access);
    return (body_detail?body_profile():fingerprints(binding.merge) && (!remove || fingerprints(binding.remove)))?1u:0u;
}
bool body_flags(std::uint32_t flags) noexcept {return flags==0xff030401 || flags==0xff0f0401;}
std::uint32_t definition_count(std::uint64_t low,std::uint32_t high,bool require_pair=false) noexcept {
    PreserveError error;std::lock_guard lock(access);
    constexpr auto invalid=UINT32_MAX;
    const auto key=static_cast<std::uint32_t>(low),state=static_cast<std::uint32_t>(low>>32);
    if(!binding.base || !binding.consent || !body_detail_category(key,state) || !body_flags(high) || !body_profile()) return invalid;
    if(binding.cache_count_rva>binding.size || 4>binding.size-binding.cache_count_rva ||
       binding.cache_data_rva>binding.size || 8>binding.size-binding.cache_data_rva) return invalid;
    const auto count_address=binding.base+binding.cache_count_rva,data_address=binding.base+binding.cache_data_rva;
    std::uint32_t groups=0;std::uintptr_t data=0;
    if(!copy(count_address,&groups,4) || !copy(data_address,&data,8) || !groups || groups>8192 || (groups&(groups-1))) return invalid;
    if(data>(std::numeric_limits<std::uintptr_t>::max)()-static_cast<std::size_t>(groups)*272) return invalid;
    std::uint32_t index=(key>>7)&(groups-1);
    for(std::uint32_t visited=0;visited<groups;++visited,index=(index+1)&(groups-1)) {
        std::array<unsigned char,272> group{};
        const auto address=data+static_cast<std::size_t>(index)*group.size();
        if(!copy(address,group.data(),group.size())) return invalid;
        std::uintptr_t resource=0;unsigned matches=0;bool empty=false;
        for(unsigned slot=0;slot<16;++slot) {
            empty|=group[slot]==0x80;
            if(group[slot]!=(key&0x7f)) continue;
            std::uint32_t found_key=0,found_state=0;std::uintptr_t found_resource=0;
            const auto* entry=group.data()+16+slot*16;
            std::memcpy(&found_key,entry,4);std::memcpy(&found_state,entry+4,4);std::memcpy(&found_resource,entry+8,8);
            if(found_key==key && found_state==state){resource=found_resource;++matches;}
        }
        if(matches>1) return invalid;
        if(matches==1) {
            if(resource>(std::numeric_limits<std::uintptr_t>::max)()-0x280) return invalid;
            std::array<unsigned char,16> fields{},again{};
            if(!copy(resource+0x270,fields.data(),fields.size())) return invalid;
            // The container stores capacity at +270 and its live element count
            // at +274. The measured consumer iterates count records at +278.
            std::uint32_t capacity=0,count=0;std::uintptr_t definitions=0;
            std::memcpy(&capacity,fields.data(),4);std::memcpy(&count,fields.data()+4,4);std::memcpy(&definitions,fields.data()+8,8);
            if(capacity>4096 || count>capacity || (capacity && !definitions) ||
               (count && !readable(definitions,static_cast<std::size_t>(count)*128))) return invalid;
            std::uint32_t matched=0;
            if(require_pair)for(std::uint32_t i=0;i<count;++i){
                std::array<unsigned char,128> part{};if(!copy(definitions+static_cast<std::size_t>(i)*128,part.data(),part.size()))return invalid;
                std::uint32_t part_key=0,part_state=0,part_category=0;
                std::memcpy(&part_key,part.data()+0x50,4);std::memcpy(&part_state,part.data()+0x3c,4);std::memcpy(&part_category,part.data()+0x54,4);
                if(part_key==key && part_state==state){if(part_category!=body_detail_category(key,state)||++matched>1)return invalid;}
            }
            std::array<unsigned char,272> check{};std::uint32_t groups_after=0;std::uintptr_t data_after=0;
            if(!copy(resource+0x270,again.data(),again.size()) || fields!=again ||
               !copy(address,check.data(),check.size()) || check!=group ||
               !copy(count_address,&groups_after,4) || !copy(data_address,&data_after,8) ||
               groups_after!=groups || data_after!=data) return invalid;
            return require_pair?matched:count;
        }
        if(empty) return invalid;
    }
    return invalid;
}
int change(std::uint64_t ptr,std::uint32_t key,std::uint32_t state,std::uint32_t flags,bool remove,bool body_detail=false) noexcept {
    PreserveError error;std::lock_guard lock(access);
    if(!binding.base) return static_cast<int>(ApplyResult::Unconfigured);
    if(body_detail?!body_profile():(!fingerprints(binding.merge) || (remove && !fingerprints(binding.remove)))) return static_cast<int>(ApplyResult::UnsupportedImage);
    if(!binding.consent) return static_cast<int>(ApplyResult::ExperimentalConsentRequired);
    const bool allowed=body_detail?body_detail_category(key,state)!=0:category(key,state)!=0;
    // Only the measured legacy stage mask03 and explicit actor-derived mask0F
    // body experiment are accepted. Clothing keeps its original strict mask03.
    const bool allowed_flags=flags==0xff030401 || (body_detail && body_flags(flags));
    if(!allowed || !allowed_flags) return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::uint32_t handle=0;
    if(!ped_handle(ptr,handle)) return static_cast<int>(ApplyResult::InvalidPed);
    if(remove) return submit_remove(reinterpret_cast<Remove>(binding.base+binding.remove[0].rva),handle,key);
    const Descriptor desc{key,state,flags};const EmptyCapture first{},second{};
    return submit_merge(reinterpret_cast<Merge>(binding.base+binding.merge[0].rva),reinterpret_cast<void*>(ptr),&desc,&first,&second);
}
#ifdef PM_APPEARANCE_TEST
bool configure_fixture(const FixtureProfile& value,bool consent) noexcept {
    PreserveError error;std::lock_guard lock(access);
    Binding candidate{reinterpret_cast<std::uintptr_t>(value.base),value.size,consent,value.timestamp};
    for(std::size_t i=0;i<value.merge.size();++i) candidate.merge[i]={value.merge[i].rva,value.merge[i].bytes,value.merge[i].hash};
    for(std::size_t i=0;i<value.remove.size();++i) candidate.remove[i]={value.remove[i].rva,value.remove[i].bytes,value.remove[i].hash};
    candidate.lookup={value.lookup.rva,value.lookup.bytes,value.lookup.hash};
    candidate.cache_count_rva=value.cache_count_rva;candidate.cache_data_rva=value.cache_data_rva;
    return install(candidate);
}
#endif
}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_merge_capability() noexcept {return pm::appearance::wardrobe::capability(false);}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_remove_capability() noexcept {return pm::appearance::wardrobe::capability(true);}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_policy(std::uint32_t key,std::uint32_t state) noexcept {return pm::appearance::wardrobe::category(key,state);}
extern "C" __declspec(dllexport) int pm_merge_clothing_kit(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept {
    return pm::appearance::wardrobe::change(ped,static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32),high,false);
}
extern "C" __declspec(dllexport) int pm_remove_clothing_kit(std::uint64_t ped,std::uint32_t key,std::uint32_t state) noexcept {
    return pm::appearance::wardrobe::change(ped,key,state,0xff030401,true);
}
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_capability() noexcept {
    return pm::appearance::wardrobe::capability(true,true);
}
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_policy(std::uint32_t key,std::uint32_t state) noexcept {
    return pm::appearance::wardrobe::body_detail_category(key,state);
}
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_definition_count(std::uint64_t low,std::uint32_t high) noexcept {
    return pm::appearance::wardrobe::definition_count(low,high);
}
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_definition_present(std::uint64_t low,std::uint32_t high) noexcept {
    return pm::appearance::wardrobe::definition_count(low,high,true);
}
extern "C" __declspec(dllexport) int pm_merge_body_detail(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept {
    return pm::appearance::wardrobe::change(ped,static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32),high,false,true);
}
extern "C" __declspec(dllexport) int pm_remove_body_detail(std::uint64_t ped,std::uint32_t key,std::uint32_t state) noexcept {
    return pm::appearance::wardrobe::change(ped,key,state,0xff030401,true,true);
}
