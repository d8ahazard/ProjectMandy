#ifndef PM_APPEARANCE_TEST
#define PM_APPEARANCE_TEST
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "appearance/recipe_bridge.hpp"
#include "appearance/appearance.hpp"
#include "appearance/transient.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace r=pm::appearance::recipe;
namespace t=pm::appearance::transient;
namespace {
unsigned checks=0,acquires=0,releases=0,merges=0;
bool exact=false,fault=false,accept=true;
std::uint32_t expected_key=0xc4a50ff5,expected_state=0x44e21c90;
alignas(16) std::array<unsigned char,272> group{};
std::uint32_t groups=1;
std::uintptr_t data=reinterpret_cast<std::uintptr_t>(group.data());
alignas(16) std::array<unsigned char,0x500> resource{};
alignas(16) std::array<unsigned char,128> part{};
struct SourceSpan{const r::SourceRow* rows;std::uint32_t count,padding;};
void verify(bool value,const char* name){++checks;if(!value){std::fprintf(stderr,"FAILED recipe: %s\n",name);std::exit(1);}}
__declspec(noinline) std::uint32_t hash_fixture(const r::SourceRow* rows,std::int32_t count){
    exact=rows&&count==1&&rows->key==expected_key&&rows->state==expected_state;
    return expected_key^0x01010101;
}
__declspec(noinline) void key_fixture(std::uint32_t* out,const t::Descriptor* desc){out[0]=desc->key;out[1]=desc->state;}
__declspec(noinline) void* acquire_fixture(const t::Descriptor* desc,std::uint32_t priority,const void* origin,const SourceSpan* span){
    ++acquires;const std::array<float,4> zero{};
    exact=exact&&desc&&desc->key==(expected_key^0x01010101)&&!desc->state&&desc->flags==0xff0f0002&&priority==0x1d&&origin&&
        reinterpret_cast<std::uintptr_t>(origin)%16==0&&!std::memcmp(origin,zero.data(),16)&&span&&span->count==1&&!span->padding&&span->rows&&
        span->rows->key==expected_key&&span->rows->state==expected_state&&span->rows->selected_state==expected_state&&
        span->rows->category==(expected_key==0xc4a50ff5?0x560bfb65u:0x2a7a13a4u)&&
        span->rows->context==(expected_key==0xc4a50ff5?0x3a30a5f3u:0xb2a72a35u);
    SetLastError(0x9876);
    if(fault)RaiseException(0xe0000044,0,0,nullptr);
    if(!accept)return nullptr;
    resource.fill(0);std::memcpy(resource.data()+0x3e0,desc,12);return resource.data();
}
__declspec(noinline) void release_fixture(const t::Descriptor* desc){
    ++releases;exact=desc&&desc->key==(expected_key^0x01010101)&&!desc->state&&desc->flags==0xff0f0002;
    if(fault)RaiseException(0xe0000044,0,0,nullptr);
}
__declspec(noinline) bool merge_fixture(void* ped,const t::Descriptor* desc,std::uint8_t mode,void* extra,const t::EmptyCapture* a,const t::EmptyCapture* b){
    ++merges;const t::EmptyCapture zero{};
    exact=ped&&desc&&desc->key==(expected_key^0x01010101)&&desc->flags==0xff0f0002&&mode==1&&!extra&&a&&b&&
        !std::memcmp(a,&zero,sizeof(zero))&&!std::memcmp(b,&zero,sizeof(zero));
    return true;
}
r::FixtureProfile fixture(){
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    const auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    const auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    r::FixtureProfile result{base,nt->OptionalHeader.SizeOfImage,nt->FileHeader.TimeDateStamp,{},{},{}};
    auto span=[&](const void* fn){
        r::Span s{static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(fn)-reinterpret_cast<std::uintptr_t>(base)),64,{}};
        verify(pm::appearance::sha256(fn,64,s.hash),"synthetic helper hashed");return s;
    };
    for(auto& item:result.spans)item=span(reinterpret_cast<void*>(&hash_fixture));
    result.spans[1]=span(reinterpret_cast<void*>(&acquire_fixture));
    result.spans[2]=span(reinterpret_cast<void*>(&release_fixture));
    result.spans[3]=span(reinterpret_cast<void*>(&key_fixture));
    result.spans[8]=span(reinterpret_cast<void*>(&merge_fixture));
    result.cache_count_rva=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&groups)-reinterpret_cast<std::uintptr_t>(base));
    result.cache_data_rva=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&data)-reinterpret_cast<std::uintptr_t>(base));
    return result;
}
void definition(std::uint32_t count,std::uint32_t category=0x560bfb65){
    const std::uint32_t capacity=4;const auto ptr=reinterpret_cast<std::uintptr_t>(part.data());
    std::memcpy(resource.data()+0x270,&capacity,4);std::memcpy(resource.data()+0x274,&count,4);std::memcpy(resource.data()+0x278,&ptr,8);
    part.fill(0);std::memcpy(part.data()+0x50,&expected_key,4);std::memcpy(part.data()+0x3c,&expected_state,4);std::memcpy(part.data()+0x54,&category,4);
}
std::uint64_t low(const t::Descriptor& desc){return static_cast<std::uint64_t>(desc.state)<<32|desc.key;}
}
unsigned test_recipe_appearance(){
    group.fill(0x80);
    verify(pm_body_recipe_capability()==0,"unconfigured profile refused");
    auto profile=fixture();
    verify(!r::configure(profile.base,profile.size,true),"production profile rejects synthetic image");
    verify(r::configure_fixture(profile,false)&&pm_body_recipe_capability()==1,"synthetic profile independently qualified");
    t::Descriptor desc{};alignas(16) std::array<unsigned char,0xa0> ped{};
    std::uint32_t handle=0x60001;std::memcpy(ped.data()+0x9c,&handle,4);auto ptr=reinterpret_cast<std::uint64_t>(ped.data());
    verify(pm_prepare_body_recipe(ptr,expected_key,expected_state,&desc)==7,"consent required");
    verify(r::configure_fixture(profile,true),"fixture consent configured");
    verify(pm_prepare_body_recipe(0,expected_key,expected_state,&desc)==4,"invalid actor rejected");
    verify(pm_prepare_body_recipe(ptr,expected_key,1,&desc)==3,"unknown state rejected");
    verify(pm_prepare_body_recipe(ptr,0xda41b1ae,expected_state,&desc)==3,"unrelated identity rejected");
    verify(pm_prepare_body_recipe(ptr,expected_key,expected_state,nullptr)==3,"output required before acquisition");
    SetLastError(0xabcdef);
    verify(pm_prepare_body_recipe(ptr,expected_key,expected_state,&desc)==0&&exact&&acquires==1,"normal Kind2 hash/span/priority/context acquired once");
    verify(GetLastError()==0xabcdef,"LastError preserved");
    verify(pm_body_recipe_matches(low(desc),desc.flags,expected_key,expected_state)==1,"exact owned provenance available");
    verify(pm_body_recipe_matches(low(desc),desc.flags,expected_key,1)==0,"wrong requested pair cannot inherit ownership");
    verify(pm_prepare_body_recipe(ptr,expected_key,expected_state,&desc)==5,"overlap cannot acquire second lease");
    verify(!r::configure_fixture(profile,true),"cannot reconfigure an owned lease");
    definition(0);verify(pm_body_recipe_definition_present(low(desc),desc.flags)==0,"capacity is not definition count");
    verify(pm_merge_body_recipe(ptr,low(desc),desc.flags)==5&&merges==0,"empty definitions refuse before merge");
    definition(1,1);verify(pm_body_recipe_definition_present(low(desc),desc.flags)==UINT32_MAX,"wrong category is invalid");
    definition(1);verify(pm_body_recipe_definition_present(low(desc),desc.flags)==1,"exact selected definition proven");
    verify(pm_merge_body_recipe(ptr,low(desc),desc.flags)==0&&exact&&merges==1,"mode1 exact ABI forwarded once");
    verify(pm_merge_body_recipe(ptr,low(desc),desc.flags)==3&&merges==1,"duplicate merge refused");
    verify(pm_release_body_recipe(low(desc),desc.flags)==0&&exact&&releases==1,"exact direct lease disposed once");
    verify(pm_release_body_recipe(low(desc),desc.flags)==3&&releases==1,"duplicate release cannot decrement again");
    verify(pm_body_recipe_definition_present(low(desc),desc.flags)==UINT32_MAX,"released memory not read");
    verify(pm_body_recipe_matches(low(desc),desc.flags,expected_key,expected_state)==0,"released provenance removed");
    auto bad=profile;bad.spans[0].hash[0]^=1;verify(!r::configure_fixture(bad,true),"fingerprint mutation blocks profile");
    verify(r::configure_fixture(profile,true),"fixture restored");
    accept=false;verify(pm_prepare_body_recipe(ptr,expected_key,expected_state,&desc)==5,"engine rejection reports no lease");accept=true;
    expected_key=0x7d49e472;expected_state=0x339ebdba;
    verify(pm_prepare_body_recipe(ptr,expected_key,expected_state,&desc)==0&&exact,"Jason exact profile/state/context acquired");
    definition(1,0x2a7a13a4);
    verify(pm_body_recipe_definition_present(low(desc),desc.flags)==1,"Jason native body definition exact");
    fault=true;verify(pm_release_body_recipe(low(desc),desc.flags)==6,"uncertain release fault reported");fault=false;
    const auto after_fault=releases;
    verify(pm_release_body_recipe(low(desc),desc.flags)==3&&releases==after_fault,"uncertain release never retried");
    verify(pm_prepare_body_recipe(ptr,expected_key,expected_state,&desc)==5,"uncertain ownership blocks new acquisition");
    verify(!r::configure_fixture(profile,true),"uncertain ownership cannot be erased by reconfiguration");
    return checks;
}
