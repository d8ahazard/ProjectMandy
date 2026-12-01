#include "vehicle_reference_host.hpp"
#include "vehicle_reference_model.hpp"
#include "vehicle_task_lookup.hpp"
#include "../appearance/appearance.hpp"
#include "../appearance/tls_lock_profile.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <MinHook.h>
#include <intrin.h>
#include <cstring>
#include <atomic>
#include <mutex>
#include <limits>

namespace pm::features::vehicle {
namespace {
using Callback=std::uintptr_t(*)(std::uintptr_t,std::uint32_t,std::uintptr_t);
using Copier=std::uintptr_t(*)(std::uintptr_t,const void*,std::uint32_t);
using MakeRef=void(*)(std::uintptr_t,void*,int);
using Resolve=std::uintptr_t(*)(const void*);
std::mutex mutex;Correlations correlations;std::uintptr_t title{};std::uint64_t image_size{};std::atomic<bool> installed{};
Callback original_callback{};Copier original_copier{};
struct Counters {
    std::atomic<std::uint64_t> callbacks{},callbacks_with_tracked{},entry_matches{},entry_map_refused{},entry_task_mismatch{},entry_type_refused{},stamp_refused{},observations{},copier_calls{},copier_scope_matches{},copier_callsite_matches{},copier_type_matches{},track_calls{},tls_refused{};
    std::atomic<std::uint64_t> last_creation{},last_physical{},last_map_code{},last_map_handle{},last_mapped_task{},last_tracked_task{},last_gc_group{},last_copier_return{},last_copier_bytes{};
    std::atomic<std::uint64_t> domain_refused{},ambiguous_domains{},last_domain_code{},last_domain_mask{},last_selected_gc{};
} counters;
struct Scope {std::uintptr_t physical{};std::uint32_t creation{},depth{};};
thread_local Scope scope;
struct RestoreScope {Scope previous;~RestoreScope(){scope=previous;}};
struct PreserveError {DWORD value=GetLastError();~PreserveError(){SetLastError(value);}};
bool read(std::uintptr_t at,void* output,std::size_t n) noexcept {SIZE_T got{};return at>=0x10000&&n&&at<=(std::numeric_limits<std::uintptr_t>::max)()-n&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),output,n,&got)&&got==n;}
template<class T>bool field(std::uintptr_t at,std::size_t offset,T& value) noexcept {return at<=(std::numeric_limits<std::uintptr_t>::max)()-offset&&read(at+offset,&value,sizeof(value));}
bool hash(std::uint32_t rva,std::uint32_t n,const char* expected) noexcept {
    std::array<unsigned char,512> data{};std::array<unsigned char,32> result{};
    if(rva>=image_size||n>image_size-rva||n>data.size()||!read(title+rva,data.data(),n)||!appearance::sha256(data.data(),n,result))return false;
    for(unsigned i=0;i<32;++i){auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};if(result[i]!=static_cast<unsigned char>(digit(expected[i*2])*16+digit(expected[i*2+1])))return false;}return true;
}
bool task_type(std::uintptr_t task,bool terminal) noexcept {
    std::uintptr_t type{},base{};std::uint32_t name{},token{},layout{},closed{},base_name{},base_token{};std::uint8_t status{};
    return field(task,0,type)&&field(type,0x18,name)&&name==0xdc358b8f&&field(type,0x1c,token)&&token==0xafa&&
        field(type,0x70,layout)&&layout==0x00030020&&field(type,0x34,closed)&&closed==0x8000002f&&
        field(type,0x20,base)&&field(base,0x18,base_name)&&base_name==0x478e07d0&&field(base,0x1c,base_token)&&base_token==0x8000002e&&
        field(task,0x12,status)&&(!terminal||status==5);
}
std::uintptr_t current_gc_group() noexcept {
    // The real Win32 TLS array differs from the title's under Victory. Derive
    // its slot only from the existing measured, completely qualified adapter.
    std::array<unsigned char,395> bytes{};std::array<unsigned char,32> digest{};std::uint32_t index{};
    if(!read(title+0xfd6e0,bytes.data(),bytes.size()))return 0;
    const auto reader=[](std::uint64_t at,void* out,std::size_t n){return read(static_cast<std::uintptr_t>(at),out,n);};
    const auto query=[](std::uint64_t at,appearance::TlsThunkPageInfo& out){
        MEMORY_BASIC_INFORMATION page{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&page,sizeof(page)))return false;
        out={reinterpret_cast<std::uintptr_t>(page.AllocationBase),reinterpret_cast<std::uintptr_t>(page.BaseAddress),page.RegionSize,page.Protect,
            page.State==MEM_COMMIT,page.Type==MEM_PRIVATE,(page.Protect&(PAGE_READONLY|PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))!=0,
            (page.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))!=0,
            (page.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))!=0,(page.Protect&(PAGE_GUARD|PAGE_NOACCESS))!=0};return true;};
    if(appearance::normalize_victory_lock_tls(bytes,title+0xfd6e0,title,image_size,reader,query,&index)!=appearance::TlsLockNormalization::Normalized||
       !appearance::sha256(bytes.data(),bytes.size(),digest))return 0;
    constexpr char expected[]="9cb05f4cb1908f016ba79f07f2112897edc029de77562ecc95459e129855614a";
    for(unsigned i=0;i<32;++i){auto hex=[](char c){return c<='9'?c-'0':c-'a'+10;};if(digest[i]!=hex(expected[i*2])*16+hex(expected[i*2+1]))return 0;}
    const auto array=static_cast<std::uintptr_t>(__readgsqword(0x58));std::uintptr_t tls{},gc{},again{};
    if(!field(array,std::size_t(index)*8,tls)||!field(tls,0x1470,gc)||!gc||!field(tls,0x1470,again)||again!=gc)return 0;
    return gc;
}
bool stamp(std::uintptr_t physical,PhysicalStamp& out) noexcept {
    std::uintptr_t pool{},items{},info{},model_info{},vtable{};std::uint32_t stride{},capacity{},need{},id{},flags{};std::uint8_t family{},model_type{};std::uint64_t model{};
    if(!field(title,0xabbe8c8,pool)||!field(pool,0,items)||!field(pool,8,stride)||!field(pool,12,capacity)||
       !field(pool,40,info)||!field(pool,48,need)||!items||!info||!stride||stride>65536||!capacity||capacity>8192||!need||physical<items||(physical-items)%stride)return false;
    const auto index=(physical-items)/stride;if(index>=capacity)return false;
    if(!field(info,index*4,flags)||(need&~flags)||!field(physical,0,vtable)||vtable<title||vtable>=title+image_size||
       !field(physical,0x20,model_info)||!field(physical,0x30,family)||family!=2||!field(physical,0x9c,id)||
       !field(model_info,0x60,model)||!model||!field(model_info,0x99,model_type)||(model_type&7)!=5)return false;
    out={physical,pool,items,info,model_info,model,stride,capacity,static_cast<std::uint32_t>(index),flags,id};return true;
}
void observe(std::uintptr_t task,std::uint32_t bytes,std::uintptr_t caller) noexcept {
    ++counters.copier_calls;
    if(!installed||scope.depth!=1||!scope.physical)return;++counters.copier_scope_matches;
    counters.last_copier_return=caller>=title?caller-title:caller;counters.last_copier_bytes=bytes;
    if(bytes!=16||caller!=title+0x1f7b464)return;++counters.copier_callsite_matches;
    if(!task_type(task,true))return;++counters.copier_type_matches;
    PhysicalStamp first{},second{};if(!stamp(scope.physical,first)||!stamp(scope.physical,second)||first!=second){++counters.stamp_refused;return;}
    std::lock_guard guard(mutex);if(correlations.observe(task,scope.creation,first,GetTickCount64()))++counters.observations;
}
void observe_entry(std::uint32_t creation,std::uintptr_t physical) noexcept {
    ++counters.callbacks;counters.last_creation=creation;counters.last_physical=physical;
    if(!installed||!physical||creation==0xffffffffu)return;
    std::lock_guard guard(mutex);bool has_tracked=false;
    correlations.each_tracked([&](Correlation& row){
        has_tracked=true;counters.last_tracked_task=row.task;counters.last_gc_group=row.gc_group;
        std::uintptr_t manager{};if(!row.gc_group||!field(title,0xa922f10,manager)||!manager){++counters.entry_map_refused;counters.last_map_code=static_cast<unsigned>(LookupCode::ManagerMissing);return;}
        const auto domains=creation_task_domains([](std::uint64_t at,void* out,std::size_t n){return read(static_cast<std::uintptr_t>(at),out,n);},title,manager,creation,row.gc_domains,row.task);
        const auto& mapped=domains.lookup;
        counters.last_domain_code=static_cast<unsigned>(domains.code);counters.last_domain_mask=domains.matching_mask;counters.last_selected_gc=domains.gc;
        counters.last_map_code=static_cast<unsigned>(mapped.code);counters.last_map_handle=mapped.handle;counters.last_mapped_task=mapped.task;
        if(domains.code==DomainCode::DomainsChanged){++counters.domain_refused;return;}
        if(domains.code==DomainCode::Ambiguous){++counters.ambiguous_domains;return;}
        if(domains.code!=DomainCode::Matched){++counters.entry_map_refused;return;}
        std::uintptr_t manager_after{};if(!field(title,0xa922f10,manager_after)||manager_after!=manager){++counters.entry_map_refused;counters.last_map_code=static_cast<unsigned>(LookupCode::Changed);return;}
        if(mapped.task!=row.task){++counters.entry_task_mismatch;return;}
        std::uint8_t flags{};
        if(!task_type(mapped.task,false)||!field(mapped.task,0x13,flags)||(flags&0x10)){++counters.entry_type_refused;return;}
        PhysicalStamp first{},second{};if(!stamp(physical,first)||!stamp(physical,second)||first!=second){++counters.stamp_refused;return;}
        ++counters.entry_matches;if(correlations.observe(row.task,creation,first,GetTickCount64()))++counters.observations;
    });
    if(has_tracked)++counters.callbacks_with_tracked;
}
std::uintptr_t callback(std::uintptr_t context,std::uint32_t creation,std::uintptr_t physical) {
    const auto previous=scope;RestoreScope restore{previous};scope={physical,creation,previous.depth+1};
    {PreserveError preserve;observe_entry(creation,physical);}
    // Preserve the original callback ABI, result and all game-side behavior.
    return original_callback(context,creation,physical);
}
std::uintptr_t copier(std::uintptr_t object,const void* source,std::uint32_t bytes) {
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    {PreserveError preserve;observe(object,bytes,caller);}
    return original_copier(object,source,bytes);
}
bool make_reference(std::uintptr_t physical,std::array<std::uint64_t,2>& result) noexcept {
    __try {reinterpret_cast<MakeRef>(title+0x2a6520)(physical,result.data(),2);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool resolve_reference(const std::array<std::uint64_t,2>& ref,std::uintptr_t& result) noexcept {
    __try {result=reinterpret_cast<Resolve>(title+0x4372d0)(ref.data());return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool copy_output(void* output,const std::array<std::uint64_t,2>& ref) noexcept {
    __try {if(!output)return false;std::memcpy(output,ref.data(),16);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool copy_stats(ReferenceStats* output,const ReferenceStats& value) noexcept {
    __try {std::memcpy(output,&value,sizeof(value));return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}
bool configure(void* image,std::uint64_t bytes,bool experimental) noexcept {
    PreserveError preserve;std::lock_guard guard(mutex);if(installed)return title==reinterpret_cast<std::uintptr_t>(image)&&image_size==bytes;
    if(!experimental||!image||bytes<=0xabbe8d0)return false;title=reinterpret_cast<std::uintptr_t>(image);image_size=bytes;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 pe{};
    if(!field(title,0,dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||dos.e_lfanew>3500||!field(title,static_cast<std::size_t>(dos.e_lfanew),pe)||pe.Signature!=IMAGE_NT_SIGNATURE||pe.FileHeader.TimeDateStamp!=1794606036||pe.OptionalHeader.SizeOfImage!=bytes||pe.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||
       !hash(0x4ab8fc0,511,"cf0c36074f4301ffbe6cd601b9ae3332b113eed1d64cd5145fe855f91240eb16")||
       !hash(0xbccb60,112,"3a75548373b1adb1f041c7084e3e89fede05fa14a5d53667538a299e0db66c03")||
       !hash(0x1f7b456,14,"40d246b1e440645ddbd95dc1e19babf3b5ca95f6bf45e4d588eee5b09e162505")||
       !hash(0x1f7af30,352,"ad17ccc1b21cfae058ef110f24a3ff482eb83bccf3d31694fe829978be050e8e")||
       !hash(0x1f7b3b6,52,"a62079f8d1b0d8c383dee91e680e97cccc9ccfe1f760b33089092e980cc4e249")||
       !hash(0x644cfa,18,"c43e6d11411bf3c530dfbd80f91a55b19b55f0b3ec0c84bd8e14a0fac0c689d6")||
       !hash(0x64496f,18,"a148c535f2fed16cb33dedc197155aab2e36ccacd5887bcf209453e2c6f6213a")||
       !hash(0x644bfc,6,"80b7622c131f6a5a2e94b7e3287a09ffad7f4c6a6d66e9017a575ef38a1e9de3")||
       !hash(0x2a6520,160,"bdf2fc5c969eb849b66e1108f564b948d48da2e6993894b6a5d213221b39c8eb")||
       !hash(0x4372d0,96,"3dd3f99df98846bdae2d536629959a1d6ea32681a45eebe07aae796802d953b6")||
       !hash(0x24de2e0,95,"00cbb3d300d84074bd9231cbd8e82bc1389405b04fd06161326e45ac8ff977b6"))return false;
    const auto init=MH_Initialize();if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
    auto* cb=reinterpret_cast<void*>(title+0x4ab8fc0);auto* cp=reinterpret_cast<void*>(title+0xbccb60);
    if(MH_CreateHook(cb,reinterpret_cast<void*>(&callback),reinterpret_cast<void**>(&original_callback))!=MH_OK)return false;
    if(MH_CreateHook(cp,reinterpret_cast<void*>(&copier),reinterpret_cast<void**>(&original_copier))!=MH_OK){MH_RemoveHook(cb);return false;}
    HMODULE module{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&callback),&module)||MH_EnableHook(cp)!=MH_OK){MH_RemoveHook(cp);MH_RemoveHook(cb);return false;}
    if(MH_EnableHook(cb)!=MH_OK){MH_DisableHook(cp);MH_RemoveHook(cp);MH_RemoveHook(cb);return false;}
    installed=true;return true;
}
int track(std::uint64_t task,std::uint64_t model) noexcept {
    PreserveError preserve;++counters.track_calls;
    if(!installed||!task_type(task,false))return 2;
    const auto gc=current_gc_group();if(!gc)++counters.tls_refused;
    GcDomains domains{};if(!gc||!gc_domains([](std::uint64_t at,void* out,std::size_t n){return read(static_cast<std::uintptr_t>(at),out,n);},title,domains,gc)){++counters.domain_refused;domains={};}
    counters.last_gc_group=gc;counters.last_tracked_task=task;
    std::lock_guard guard(mutex);return correlations.track(task,model,GetCurrentThreadId(),GetTickCount64(),gc,domains);
}
int reference(std::uint64_t task,void* output) noexcept {
    PreserveError preserve;if(!installed||!output||!task_type(task,true))return 2;
    PhysicalStamp expected{};std::array<std::uint64_t,2> saved{};bool cached=false;
    {std::lock_guard guard(mutex);auto* row=correlations.eligible(task,GetCurrentThreadId(),GetTickCount64());if(!row)return 3;if(!row->observed)return 1;expected=row->physical;if(row->resolved){saved=row->reference;cached=true;}else if(row->attempted)return 4;}
    PhysicalStamp first{},second{};if(!stamp(expected.pointer,first)||first!=expected||!stamp(expected.pointer,second)||second!=expected)return 6;
    if(cached){std::uintptr_t actual{};return resolve_reference(saved,actual)&&actual==expected.pointer&&copy_output(output,saved)?0:7;}
    {std::lock_guard guard(mutex);if(!correlations.claim(task,GetCurrentThreadId(),GetTickCount64(),expected))return 4;}
    // At most one original engine MakeRef call per exact observed Task.
    std::uintptr_t roundtrip{};
    if(!make_reference(expected.pointer,saved)||(!saved[0]&&!saved[1])||!resolve_reference(saved,roundtrip)||roundtrip!=expected.pointer||!stamp(expected.pointer,second)||second!=expected)return 7;
    {std::lock_guard guard(mutex);auto* row=correlations.eligible(task,GetCurrentThreadId(),GetTickCount64());if(!row||row->physical!=expected)return 4;row->reference=saved;row->resolved=true;}
    return copy_output(output,saved)?0:5;
}
void forget(std::uint64_t task) noexcept {PreserveError preserve;std::lock_guard guard(mutex);correlations.forget(task,GetCurrentThreadId());}
bool capability() noexcept {return installed;}
std::uint32_t stats(ReferenceStats* output,std::uint32_t bytes) noexcept {
    PreserveError preserve;if(!output||bytes<sizeof(ReferenceStats))return 0;
    const ReferenceStats value{sizeof(ReferenceStats),1,
        counters.callbacks.load(),counters.callbacks_with_tracked.load(),counters.entry_matches.load(),counters.entry_map_refused.load(),counters.entry_task_mismatch.load(),counters.entry_type_refused.load(),counters.stamp_refused.load(),counters.observations.load(),counters.copier_calls.load(),counters.copier_scope_matches.load(),counters.copier_callsite_matches.load(),counters.copier_type_matches.load(),counters.track_calls.load(),counters.tls_refused.load(),
        counters.last_creation.load(),counters.last_physical.load(),counters.last_map_code.load(),counters.last_map_handle.load(),counters.last_mapped_task.load(),counters.last_tracked_task.load(),counters.last_gc_group.load(),counters.last_copier_return.load(),counters.last_copier_bytes.load(),
        counters.domain_refused.load(),counters.ambiguous_domains.load(),counters.last_domain_code.load(),counters.last_domain_mask.load(),counters.last_selected_gc.load()};
    return copy_stats(output,value)?sizeof(value):0;
}
}
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_reference_capability() noexcept {return pm::features::vehicle::capability()?1u:0u;}
extern "C" __declspec(dllexport) int pm_vehicle_track(std::uint64_t task,std::uint64_t model) noexcept {return pm::features::vehicle::track(task,model);}
extern "C" __declspec(dllexport) int pm_vehicle_reference(std::uint64_t task,void* output) noexcept {return pm::features::vehicle::reference(task,output);}
extern "C" __declspec(dllexport) void pm_vehicle_forget(std::uint64_t task) noexcept {pm::features::vehicle::forget(task);}
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_reference_stats(pm::features::vehicle::ReferenceStats* output,std::uint32_t bytes) noexcept {return pm::features::vehicle::stats(output,bytes);}
