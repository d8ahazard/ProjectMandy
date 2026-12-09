#include "appearance.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <MinHook.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <limits>
#include <mutex>

namespace pm::appearance {
namespace {
using Lookup = std::uintptr_t (*)(std::uint64_t, std::uint32_t*, std::uint8_t);
using Request = std::uint32_t (*)(std::uint64_t,std::uint32_t);
struct Profile {
    std::uint32_t timestamp, rva, bytes;
    std::array<unsigned char,32> fingerprint;
    std::uint32_t request_rva,request_bytes;
    std::array<unsigned char,32> request_fingerprint;
};
// Interoperability identity only; never executable bytes.
constexpr Profile supported{1794606036,0xbf810,227,
    {0x43,0xa3,0x62,0xf1,0xae,0xa6,0xd8,0xff,0x8f,0xdb,0xa1,0x62,0xc5,0xc4,0x46,0x63,
     0x1c,0x4d,0xbb,0xec,0xb5,0x64,0x14,0x60,0xc7,0x3a,0x68,0x0f,0xd8,0x49,0x7f,0xf4},
    0x1947800,424,
    {0x7f,0xe3,0x38,0xcd,0xf7,0x66,0x8b,0xd4,0x50,0xc3,0x37,0xd5,0x8d,0x35,0x07,0x19,
     0x30,0x5d,0xef,0x1c,0x73,0xf9,0xfd,0x53,0xa8,0x39,0xb7,0x64,0x8b,0x64,0x59,0x56}};
std::mutex installation;
std::atomic<Lookup> original{nullptr};
std::atomic<Request> original_request{nullptr};
std::atomic<Mode> active{Mode::Off};
std::atomic<std::uint64_t> replacement{mandy_key};
std::atomic<bool> installed{false};
std::atomic<std::uint64_t> lucia_count{0},mandy_count{0},remap_count{0},fallback_count{0},recursive_count{0},flight{0},overflow{0};
std::atomic<std::uint64_t> requests{0},requests_remapped{0};
std::uintptr_t guest_base = 0;
std::uint64_t guest_size = 0;
std::array<std::uint32_t,64> callers{};
std::size_t caller_count = 0;
std::array<std::uint32_t,64> request_callers{};
std::size_t request_caller_count = 0;
void* target = nullptr;
void* request_target = nullptr;
thread_local unsigned depth = 0;
thread_local unsigned request_scope = 0;
struct Slot { Event value{}; std::atomic<bool> ready{false}; };
std::array<Slot,event_capacity> events{};
std::atomic<unsigned> reservations{0};

bool is_alias(Mode mode) noexcept {
    return mode==Mode::ExperimentalModelAlias || mode==Mode::ExperimentalCallerAlias;
}
bool is_mode(Mode mode) noexcept {
    return mode==Mode::Off || mode==Mode::Observe || is_alias(mode);
}
Status validate_mode(Mode mode,bool consent,std::size_t count,std::size_t request_count) noexcept {
    if(!is_mode(mode))return Status::InvalidArgument;
    if(is_alias(mode)&&!consent)return Status::ExperimentalConsentRequired;
    if(mode==Mode::ExperimentalCallerAlias&&!count)return Status::CallerScopeRequired;
    if(mode==Mode::ExperimentalCallerAlias&&!request_count)return Status::RequestScopeRequired;
    return Status::Installed;
}
void record(const Event& event) noexcept {
    auto index=reservations.load(std::memory_order_relaxed);
    for(;;){
        if(index>=event_capacity){overflow.fetch_add(1,std::memory_order_relaxed);return;}
        if(reservations.compare_exchange_weak(index,index+1,std::memory_order_relaxed))break;
    }
    events[index].value=event;
    events[index].ready.store(true,std::memory_order_release);
}
std::uint32_t caller_rva(void* return_address) noexcept {
    const auto p=reinterpret_cast<std::uintptr_t>(return_address);
    return p>=guest_base && p-guest_base<guest_size && p-guest_base<=UINT32_MAX
        ? static_cast<std::uint32_t>(p-guest_base) : 0;
}
std::uintptr_t forward(std::uint64_t key,std::uint32_t* out,std::uint8_t query,void* return_address) noexcept {
    // Every original invocation sees the incoming Win32 error slot, and callers
    // receive the final original invocation's error slot unchanged.
    const auto incoming=GetLastError();
    auto call=original.load(std::memory_order_acquire);
    if(!call){SetLastError(incoming);return 0;}
    const auto mode=active.load(std::memory_order_relaxed);
    if(depth || mode==Mode::Off){
        if(depth)recursive_count.fetch_add(1,std::memory_order_relaxed);
        SetLastError(incoming);return call(key,out,query);
    }
    ++depth;flight.fetch_add(1,std::memory_order_relaxed);
    const auto caller=caller_rva(return_address);
    const auto chosen=replacement.load(std::memory_order_acquire);
    const bool selected=key==lucia_key || key==mandy_key || key==chosen;
    // The outer request selects one effective key for lookup, stream building
    // and later consumers, even if a user changes the mode during that call.
    bool remap=!request_scope && key==lucia_key && mode==Mode::ExperimentalModelAlias;
    if(!request_scope && key==lucia_key && mode==Mode::ExperimentalCallerAlias)
        remap=std::find(callers.begin(),callers.begin()+caller_count,caller)!=callers.begin()+caller_count;
    const auto effective=remap?chosen:key;
    if(key==lucia_key)lucia_count.fetch_add(1,std::memory_order_relaxed);
    if(key==mandy_key)mandy_count.fetch_add(1,std::memory_order_relaxed);
    if(remap)remap_count.fetch_add(1,std::memory_order_relaxed);
    SetLastError(incoming);
    auto result=call(effective,out,query);
    auto final_error=GetLastError();
    bool fallback=false;
    if(remap && result==0){
        // The original receives the exact caller's out pointer on both paths.
        // This is a coherent key substitution, never a pointer-only return swap.
        fallback=true;fallback_count.fetch_add(1,std::memory_order_relaxed);
        SetLastError(incoming);result=call(key,out,query);final_error=GetLastError();
    }
    if(selected)record(Event{key,effective,caller,remap,fallback,result!=0,out!=nullptr,query});
    flight.fetch_sub(1,std::memory_order_relaxed);--depth;
    SetLastError(final_error);return result;
}
std::uintptr_t detour(std::uint64_t key,std::uint32_t* out,std::uint8_t query) noexcept {
    return forward(key,out,query,_ReturnAddress());
}
std::uint32_t request_detour(std::uint64_t key,std::uint32_t flags) noexcept {
    const auto incoming=GetLastError();
    const auto call=original_request.load(std::memory_order_acquire);
    if(!call){SetLastError(incoming);return 0;}
    if(request_scope){SetLastError(incoming);return call(key,flags);}
    const auto mode=active.load(std::memory_order_relaxed);
    const auto chosen=replacement.load(std::memory_order_acquire);
    const auto caller=caller_rva(_ReturnAddress());
    bool remap=key==lucia_key && mode==Mode::ExperimentalModelAlias;
    if(key==lucia_key && mode==Mode::ExperimentalCallerAlias)
        remap=std::find(request_callers.begin(),request_callers.begin()+request_caller_count,caller)!=request_callers.begin()+request_caller_count;
    const auto effective=remap?chosen:key;
    if(mode!=Mode::Off){requests.fetch_add(1,std::memory_order_relaxed);if(remap)requests_remapped.fetch_add(1,std::memory_order_relaxed);}
    flight.fetch_add(1,std::memory_order_relaxed);++request_scope;
    SetLastError(incoming);const auto result=call(effective,flags);const auto final_error=GetLastError();
    --request_scope;flight.fetch_sub(1,std::memory_order_relaxed);
    if(mode!=Mode::Off&&(key==lucia_key||key==mandy_key||key==chosen)){
        Event e{key,effective,caller,remap,false,result!=0,false,0};e.streaming_request=true;e.request_flags=flags;record(e);
    }
    SetLastError(final_error);return result;
}
bool copy_read(const void* from,void* to,std::size_t bytes) noexcept {
    SIZE_T read=0;return ReadProcessMemory(GetCurrentProcess(),from,to,bytes,&read) && read==bytes;
}
bool check_image(const Config& cfg,const Profile& p) noexcept {
    if(!cfg.image_base || cfg.image_size<sizeof(IMAGE_DOS_HEADER) || !p.bytes || p.bytes>1024 ||
       p.rva>=cfg.image_size || p.bytes>cfg.image_size-p.rva)return false;
    const auto base=reinterpret_cast<std::uintptr_t>(cfg.image_base);
    if(cfg.image_size>std::numeric_limits<std::uintptr_t>::max()-base)return false;
    IMAGE_DOS_HEADER dos{};
    if(!copy_read(cfg.image_base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<0)return false;
    const auto nt_offset=static_cast<std::uint64_t>(dos.e_lfanew);
    if(nt_offset>cfg.image_size || sizeof(IMAGE_NT_HEADERS64)>cfg.image_size-nt_offset)return false;
    IMAGE_NT_HEADERS64 nt{};
    if(!copy_read(reinterpret_cast<void*>(base+nt_offset),&nt,sizeof(nt)) || nt.Signature!=IMAGE_NT_SIGNATURE ||
       nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 || nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt.FileHeader.TimeDateStamp!=p.timestamp || nt.OptionalHeader.SizeOfImage!=cfg.image_size)return false;
    MEMORY_BASIC_INFORMATION mbi{};
    const auto addr=base+p.rva;
    if(VirtualQuery(reinterpret_cast<void*>(addr),&mbi,sizeof(mbi))!=sizeof(mbi) || mbi.State!=MEM_COMMIT ||
       mbi.Type!=MEM_IMAGE || mbi.AllocationBase!=cfg.image_base || mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS))return false;
    const auto protection=mbi.Protect&0xff;
    if(protection!=PAGE_EXECUTE && protection!=PAGE_EXECUTE_READ && protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return false;
    const auto region=reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
    return addr>=region && addr-region<=mbi.RegionSize && p.bytes<=mbi.RegionSize-(addr-region);
}
Result install(const Config& cfg,const Profile& profile) noexcept {
    const auto saved=GetLastError();
    struct Restore { DWORD value; ~Restore(){SetLastError(value);} } restore{saved};
    if(cfg.mode==Mode::Off)return {};
    const auto validation=validate_mode(cfg.mode,cfg.experimental_consent,cfg.appearance_return_rva_count,cfg.request_return_rva_count);
    if(validation!=Status::Installed)return {validation,0};
    if(cfg.appearance_return_rva_count>callers.size() || (cfg.appearance_return_rva_count&&!cfg.appearance_return_rvas))return {Status::InvalidArgument,0};
    if(cfg.request_return_rva_count>request_callers.size() || (cfg.request_return_rva_count&&!cfg.request_return_rvas))return {Status::InvalidArgument,0};
    std::lock_guard lock(installation);
    if(installed.load(std::memory_order_acquire))return {Status::AlreadyInstalled,0};
    if(!check_image(cfg,profile))return {Status::UnsupportedImage,0};
    const Profile request_profile{profile.timestamp,profile.request_rva,profile.request_bytes,profile.request_fingerprint,0,0,{}};
    if(!check_image(cfg,request_profile))return {Status::UnsupportedImage,0};
    for(std::size_t i=0;i<cfg.appearance_return_rva_count;++i)
        if(!cfg.appearance_return_rvas[i] || cfg.appearance_return_rvas[i]>=cfg.image_size)return {Status::InvalidArgument,0};
    for(std::size_t i=0;i<cfg.request_return_rva_count;++i)
        if(!cfg.request_return_rvas[i] || cfg.request_return_rvas[i]>=cfg.image_size)return {Status::InvalidArgument,0};
    const auto addr=reinterpret_cast<std::uintptr_t>(cfg.image_base)+profile.rva;
    std::array<unsigned char,1024> bytes{};
    if(!copy_read(reinterpret_cast<void*>(addr),bytes.data(),profile.bytes))return {Status::UnsupportedImage,0};
    std::array<unsigned char,32> digest{};
    if(!sha256(bytes.data(),profile.bytes,digest))return {Status::HashFailure,0};
    if(digest!=profile.fingerprint)return {Status::FingerprintMismatch,0};
    const auto request_addr=reinterpret_cast<std::uintptr_t>(cfg.image_base)+profile.request_rva;
    if(!copy_read(reinterpret_cast<void*>(request_addr),bytes.data(),profile.request_bytes))return {Status::UnsupportedImage,0};
    if(!sha256(bytes.data(),profile.request_bytes,digest))return {Status::HashFailure,0};
    if(digest!=profile.request_fingerprint)return {Status::FingerprintMismatch,0};
    auto hook=MH_Initialize();
    if(hook!=MH_OK && hook!=MH_ERROR_ALREADY_INITIALIZED)return {Status::HookInitializeFailed,hook};
    void* trampoline=nullptr;
    hook=MH_CreateHook(reinterpret_cast<void*>(addr),reinterpret_cast<void*>(&detour),&trampoline);
    if(hook!=MH_OK)return {Status::HookCreateFailed,hook};
    void* request_trampoline=nullptr;
    hook=MH_CreateHook(reinterpret_cast<void*>(request_addr),reinterpret_cast<void*>(&request_detour),&request_trampoline);
    if(hook!=MH_OK){MH_RemoveHook(reinterpret_cast<void*>(addr));return {Status::HookCreateFailed,hook};}
    HMODULE owner=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&detour),&owner)){
        MH_RemoveHook(reinterpret_cast<void*>(addr));MH_RemoveHook(reinterpret_cast<void*>(request_addr));return {Status::PinFailed,0};
    }
    guest_base=reinterpret_cast<std::uintptr_t>(cfg.image_base);guest_size=cfg.image_size;
    caller_count=cfg.appearance_return_rva_count;
    if(caller_count)std::copy_n(cfg.appearance_return_rvas,caller_count,callers.begin());
    request_caller_count=cfg.request_return_rva_count;
    if(request_caller_count)std::copy_n(cfg.request_return_rvas,request_caller_count,request_callers.begin());
    original.store(reinterpret_cast<Lookup>(trampoline),std::memory_order_release);
    original_request.store(reinterpret_cast<Request>(request_trampoline),std::memory_order_release);
    active.store(cfg.mode,std::memory_order_relaxed);
    hook=MH_EnableHook(reinterpret_cast<void*>(addr));
    if(hook==MH_OK)hook=MH_EnableHook(reinterpret_cast<void*>(request_addr));
    if(hook!=MH_OK){
        active.store(Mode::Off);MH_DisableHook(reinterpret_cast<void*>(addr));MH_DisableHook(reinterpret_cast<void*>(request_addr));
        MH_RemoveHook(reinterpret_cast<void*>(addr));MH_RemoveHook(reinterpret_cast<void*>(request_addr));
        original.store(nullptr);original_request.store(nullptr);return {Status::HookEnableFailed,hook};
    }
    target=reinterpret_cast<void*>(addr);request_target=reinterpret_cast<void*>(request_addr);installed.store(true,std::memory_order_release);
    return {Status::Installed,hook};
}
}
bool sha256(const void* data,std::size_t bytes,std::array<unsigned char,32>& out) noexcept {
    if(!data || bytes>ULONG_MAX)return false;
    // Windows 10+ provides an OS-owned SHA256 algorithm handle. Each call still
    // creates its own fresh hash; no code bytes or fingerprint results are cached.
    BCRYPT_HASH_HANDLE hash=nullptr;
    const auto created=BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0);
    bool ok=created>=0;
    if(ok)ok=BCryptHashData(hash,const_cast<PUCHAR>(static_cast<const unsigned char*>(data)),static_cast<ULONG>(bytes),0)>=0;
    if(ok)ok=BCryptFinishHash(hash,out.data(),static_cast<ULONG>(out.size()),0)>=0;
    if(hash)BCryptDestroyHash(hash);
    return ok;
}
Result attach(const Config& cfg) noexcept {return install(cfg,supported);}
bool select_replacement(std::uint64_t model,bool consent) noexcept {
    if(!consent||!model||model==lucia_key)return false;
    replacement.store(model,std::memory_order_release);return true;
}
std::uint64_t selected_replacement() noexcept {return replacement.load(std::memory_order_acquire);}
Status set_mode(Mode mode,bool consent) noexcept {
    const auto status=validate_mode(mode,consent,caller_count,request_caller_count);
    if(status!=Status::Installed)return status;
    if(!installed.load(std::memory_order_acquire))return mode==Mode::Off?Status::Disabled:Status::UnsupportedImage;
    active.store(mode,std::memory_order_relaxed);return Status::Installed;
}
Snapshot snapshot() noexcept {
    return {active.load(std::memory_order_relaxed),installed.load(std::memory_order_acquire),false,false,
        lucia_count.load(),mandy_count.load(),remap_count.load(),fallback_count.load(),recursive_count.load(),overflow.load(),flight.load(),requests.load(),requests_remapped.load()};
}
bool event(unsigned index,Event& out) noexcept {
    if(index>=events.size() || !events[index].ready.load(std::memory_order_acquire))return false;
    out=events[index].value;return true;
}
const char* mode_name(Mode mode) noexcept {
    switch(mode){case Mode::Off:return "off";case Mode::Observe:return "observe";
        case Mode::ExperimentalModelAlias:return "experimental-model-alias";
        case Mode::ExperimentalCallerAlias:return "experimental-caller-alias";}return "invalid";
}
const char* status_name(Status s) noexcept {
    switch(s){case Status::Disabled:return "disabled";case Status::Installed:return "installed";
    case Status::AlreadyInstalled:return "already-installed";case Status::InvalidArgument:return "invalid-argument";
    case Status::UnsupportedImage:return "unsupported-image";case Status::FingerprintMismatch:return "fingerprint-mismatch";
    case Status::ExperimentalConsentRequired:return "experimental-consent-required";case Status::CallerScopeRequired:return "caller-scope-required";
    case Status::HashFailure:return "hash-failure";case Status::HookInitializeFailed:return "hook-initialize-failed";
    case Status::HookCreateFailed:return "hook-create-failed";case Status::PinFailed:return "pin-failed";
    case Status::HookEnableFailed:return "hook-enable-failed";case Status::RequestScopeRequired:return "request-scope-required";}return "unknown";
}
#ifdef PM_APPEARANCE_TEST
Result attach_fixture(const Config& cfg,const FixtureProfile& p) noexcept {
    if(cfg.image_base!=p.image_base || cfg.image_size!=p.image_size)return {Status::InvalidArgument,0};
    return install(cfg,Profile{p.timestamp,p.rva,p.bytes,p.fingerprint,p.request_rva,p.request_bytes,p.request_fingerprint});
}
bool detach_fixture_when_quiescent() noexcept {
    std::lock_guard lock(installation);
    if(!target || !request_target || flight.load()!=0)return false;
    active.store(Mode::Off);
    if(MH_DisableHook(request_target)!=MH_OK || MH_DisableHook(target)!=MH_OK || flight.load()!=0 ||
       MH_RemoveHook(request_target)!=MH_OK || MH_RemoveHook(target)!=MH_OK)return false;
    original.store(nullptr);original_request.store(nullptr);target=nullptr;request_target=nullptr;installed.store(false);caller_count=0;request_caller_count=0;
    for(auto& e:events)e.ready.store(false);
    reservations.store(0);return true;
}
#endif
}
