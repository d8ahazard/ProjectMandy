#include <windows.h>
#include "appearance/appearance.hpp"
#include "appearance/transient.hpp"
#include "appearance/wardrobe_bridge.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
namespace w=pm::appearance::wardrobe;
namespace t=pm::appearance::transient;
unsigned checked=0,merges=0,removes=0;
bool exact=false,raises=false,accepts=true;
std::uint32_t expected_key=0xf7b47268,expected_state=0x0ca9532a;
std::uint32_t expected_flags=0xff030401;
void* wanted=nullptr;
struct CacheHeader {std::uint32_t count{},padding{};std::uintptr_t data{};};
alignas(16) CacheHeader cache_header;
alignas(16) std::array<unsigned char,272> cache_group{};
alignas(16) std::array<unsigned char,0x280> cached_request{};
alignas(16) std::array<unsigned char,128> cached_definition{};
void make_cache(std::uint32_t key,std::uint32_t state,std::uint32_t count,std::uint32_t capacity=UINT32_MAX) {
    if(capacity==UINT32_MAX)capacity=count;
    cache_group.fill(0);std::fill_n(cache_group.begin(),16,static_cast<unsigned char>(0x80));
    cached_request.fill(0);cache_header={1,0,reinterpret_cast<std::uintptr_t>(cache_group.data())};
    cache_group[0]=static_cast<unsigned char>(key&0x7f);
    const auto pointer=reinterpret_cast<std::uintptr_t>(cached_request.data());
    const auto definitions=reinterpret_cast<std::uintptr_t>(cached_definition.data());
    std::memcpy(cache_group.data()+16,&key,4);std::memcpy(cache_group.data()+20,&state,4);
    std::memcpy(cache_group.data()+24,&pointer,8);
    std::memcpy(cached_request.data()+0x270,&capacity,4);std::memcpy(cached_request.data()+0x274,&count,4);std::memcpy(cached_request.data()+0x278,&definitions,8);
}
void verify(bool value,const char* text) {
    ++checked;
    if(!value){std::fprintf(stderr,"FAILED clothing bridge: %s\n",text);std::exit(1);}
}
__declspec(noinline) bool merge_fixture(void* ped,const t::Descriptor* desc,std::uint8_t mode,
    void* context,const t::EmptyCapture* first,const t::EmptyCapture* second) {
    ++merges;const t::EmptyCapture empty{};
    exact=ped==wanted && desc->key==expected_key && desc->state==expected_state && desc->flags==expected_flags &&
        mode==1 && !context && first && second && first!=second &&
        !std::memcmp(first,&empty,sizeof(empty)) && !std::memcmp(second,&empty,sizeof(empty));
    SetLastError(0xbadf00d);
    if(raises) RaiseException(0xe0000043,0,0,nullptr);
    return accepts;
}
__declspec(noinline) void remove_fixture(std::uint32_t handle,std::uint32_t key,std::uint32_t option) {
    ++removes;exact=handle==0x60001 && key==expected_key && option==0;
    SetLastError(0xbadf00d);
    if(raises) RaiseException(0xe0000043,0,0,nullptr);
}
w::FixtureProfile fixture() {
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    const auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    const auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    w::FixtureProfile value{base,nt->OptionalHeader.SizeOfImage,nt->FileHeader.TimeDateStamp,{},{}};
    auto span=[&](const void* function){
        w::FixtureSpan out{static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(function)-reinterpret_cast<std::uintptr_t>(base)),64,{}};
        verify(pm::appearance::sha256(function,64,out.hash),"synthetic helper hashed");return out;
    };
    for(auto& part:value.merge) part=span(reinterpret_cast<const void*>(&merge_fixture));
    for(auto& part:value.remove) part=span(reinterpret_cast<const void*>(&remove_fixture));
    value.lookup=span(reinterpret_cast<const void*>(&merge_fixture));
    value.cache_count_rva=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&cache_header.count)-reinterpret_cast<std::uintptr_t>(base));
    value.cache_data_rva=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&cache_header.data)-reinterpret_cast<std::uintptr_t>(base));
    return value;
}
int merge(std::uint64_t ped,std::uint32_t key=0xf7b47268,std::uint32_t state=0x0ca9532a,std::uint32_t flags=0xff030401) {
    return pm_merge_clothing_kit(ped,static_cast<std::uint64_t>(state)<<32|key,flags);
}
}
unsigned test_wardrobe_appearance() {
    verify(pm_clothing_merge_capability()==0 && pm_clothing_remove_capability()==0,"unconfigured capabilities refused");
    verify(pm_body_detail_capability()==0,"unconfigured body detail capability refused");
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==UINT32_MAX,"unconfigured preflight cannot masquerade as empty resource");
    verify(pm_body_detail_policy(0xc4a50ff5,0x44e21c90)==0x560bfb65,"female body detail has exact category policy");
    verify(pm_body_detail_policy(0x7d49e472,0x339ebdba)==0x2a7a13a4,"Jason profile body detail has exact nondefault state");
    verify(pm_body_detail_policy(0x7d49e472,0x44e21c90)==0,"male state cannot be guessed as generic default");
    verify(pm_body_detail_policy(0x8d68149d,0x44e21c90)==0,"unselected male variant stays unqualified");
    verify(merge(0)==static_cast<int>(t::ApplyResult::Unconfigured),"unconfigured merge refused");
    for(const auto& row:w::clothing) {
        verify(pm_clothing_policy(row.key,row.state)==row.category,"positive clothing key and state recognized");
        verify(pm_clothing_policy(row.key,row.state^1)==0,"unknown state refused");
    }
    for(const auto key:{0xda41b1aeu,0x4f8b73ebu,0x5d788b10u,0x09002d44u,0xec487e52u,0xf2399373u,0x343c3d48u,0x1058a252u,0x8241e9c0u,0x12345678u})
        verify(pm_clothing_policy(key,0x44e21c90)==0,"identity nails body presets and unknown keys protected");
    verify(pm_clothing_policy(0x1058a252,0x6e40ccf6)==0,"actual bodyhair state stays protected");
    auto profile=fixture();
    verify(!w::configure(profile.base,profile.size,true),"production build rejects synthetic image");
    SetLastError(0x12345678);
    verify(w::configure_fixture(profile,false),"fixture profile qualifies independently of consent");
    verify(GetLastError()==0x12345678,"configuration preserves LastError");
    verify(pm_clothing_merge_capability()==1 && pm_clothing_remove_capability()==1,"both profiles qualified");
    verify(merge(0)==static_cast<int>(t::ApplyResult::ExperimentalConsentRequired),"consent enforced");
    verify(pm_merge_body_detail(0,0x44e21c90c4a50ff5ull,0xff030401)==static_cast<int>(t::ApplyResult::ExperimentalConsentRequired),"body detail consent enforced");
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==UINT32_MAX,"preflight consent guard retained");
    verify(w::configure_fixture(profile,true),"fixture configured with consent");
    alignas(16) std::array<unsigned char,0xa0> ped{};
    std::uint32_t handle=0x60001;std::memcpy(ped.data()+0x9c,&handle,4);wanted=ped.data();
    const auto ptr=reinterpret_cast<std::uint64_t>(ped.data());
    SetLastError(0xabcdef);
    verify(merge(ptr)==0 && exact && merges==1,"mode1 exact ABI two empty captures forwarded");
    verify(GetLastError()==0xabcdef,"merge preserves LastError");
    verify(pm_remove_clothing_kit(ptr,0xf7b47268,0x0ca9532a)==0 && exact && removes==1,"exact leaf remove ABI forwarded");
    verify(GetLastError()==0xabcdef,"remove preserves LastError");
    for(const auto flags:{0xff030404u,0xff030411u,0xff0f0401u,0xff030001u})
        verify(merge(ptr,0xf7b47268,0x0ca9532a,flags)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"wrong owner kind or policy refused");
    verify(merge(ptr,0xda41b1ae,0x44e21c90)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"identity mutation refused");
    verify(merge(ptr,0xf7b47268,1)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"unmeasured state refused");
    verify(pm_remove_clothing_kit(ptr,0x8241e9c0,0x44e21c90)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"preset removal refused");
    for(const auto invalid:{0ull,1ull,~0ull}) verify(merge(invalid)==static_cast<int>(t::ApplyResult::InvalidPed),"invalid pointer refused");
    handle=0x20001;std::memcpy(ped.data()+0x9c,&handle,4);
    verify(merge(ptr)==static_cast<int>(t::ApplyResult::InvalidPed),"nonped ECS class refused");
    handle=0x60001;std::memcpy(ped.data()+0x9c,&handle,4);
    verify(merges==1 && removes==1,"all invalid calls stopped before engine");
    accepts=false;verify(merge(ptr)==static_cast<int>(t::ApplyResult::EngineRejected),"queue refusal reported");accepts=true;
    raises=true;
    verify(merge(ptr)==static_cast<int>(t::ApplyResult::EngineFault),"merge fault contained");
    verify(pm_remove_clothing_kit(ptr,0xf7b47268,0x0ca9532a)==static_cast<int>(t::ApplyResult::EngineFault),"remove fault contained");
    verify(GetLastError()==0xabcdef,"fault paths preserve LastError");raises=false;
    for(std::size_t i=0;i<profile.merge.size();++i) {
        auto bad=profile;bad.merge[i].hash[0]^=1;
        verify(!w::configure_fixture(bad,true) && pm_clothing_merge_capability()==0,"each merge fingerprint blocks qualification");
        verify(pm_body_detail_capability()==0,"body detail requires every merge fingerprint");
    }
    for(std::size_t i=0;i<profile.remove.size();++i) {
        auto bad=profile;bad.remove[i].hash[0]^=1;
        verify(w::configure_fixture(bad,true) && pm_clothing_merge_capability()==1 && pm_clothing_remove_capability()==0,"remove fingerprint independently blocks remove");
        verify(pm_remove_clothing_kit(ptr,0xf7b47268,0x0ca9532a)==static_cast<int>(t::ApplyResult::UnsupportedImage),"unqualified remove refuses before engine");
        verify(pm_body_detail_capability()==0 && pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,0xff030401)==static_cast<int>(t::ApplyResult::UnsupportedImage),"body detail also requires every removal fingerprint");
    }
    verify(w::configure_fixture(profile,true) && pm_body_detail_capability()==1,"body detail requires all nine synthetic spans");
    expected_key=0xe043fc8f;expected_state=0x44e21c90;
    verify(pm_clothing_policy(expected_key,expected_state)==0x768bc00a,"controlled visual coverage layer has explicit policy");
    verify(merge(ptr,expected_key,expected_state)==0 && exact,"explicit coverage layer forwards mode1 merge ABI");
    verify(pm_remove_clothing_kit(ptr,expected_key,expected_state)==0 && exact,"explicit coverage layer forwards targeted remove ABI");
    verify(pm_merge_body_detail(ptr,0x44e21c90e043fc8full,0xff030401)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"coverage layer is not anatomical body detail");
    verify(pm_clothing_policy(0xc4a50ff5,0x44e21c90)==0,"body detail never becomes clothing policy");
    verify(merge(ptr,0xc4a50ff5,0x44e21c90)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"clothing merge cannot change body detail");
    verify(pm_remove_clothing_kit(ptr,0xc4a50ff5,0x44e21c90)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"clothing clear cannot strip body detail");
    verify(pm_clothing_policy(0x7d49e472,0x339ebdba)==0 && pm_remove_clothing_kit(ptr,0x7d49e472,0x339ebdba)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"clothing clear cannot strip Jason native body detail");
    expected_key=0xc4a50ff5;expected_state=0x44e21c90;SetLastError(0xabcdef);
    verify(pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,0xff030401)==0 && exact,"body detail forwards exact mode1 merge ABI");
    verify(GetLastError()==0xabcdef,"body detail merge preserves LastError");
    verify(pm_remove_body_detail(ptr,0xc4a50ff5,0x44e21c90)==0 && exact,"body detail forwards exact targeted remove ABI");
    verify(GetLastError()==0xabcdef,"body detail removal preserves LastError");
    verify(pm_merge_body_detail(ptr,0x44e21c90da41b1aeull,0xff030401)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"body detail refuses unrelated identity kit");
    verify(pm_merge_body_detail(ptr,0x44e21c90f7b47268ull,0xff030401)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"body detail refuses garments");
    verify(pm_merge_body_detail(ptr,0x00000001c4a50ff5ull,0xff030401)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"body detail refuses unknown state");
    verify(pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,0xff030411)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"body detail refuses other owner");
    verify(pm_merge_body_detail(0,0x44e21c90c4a50ff5ull,0xff030401)==static_cast<int>(t::ApplyResult::InvalidPed),"body detail requires valid current CPed");
    accepts=false;verify(pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,0xff030401)==static_cast<int>(t::ApplyResult::EngineRejected),"body detail reports queue rejection");accepts=true;
    raises=true;
    verify(pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,0xff030401)==static_cast<int>(t::ApplyResult::EngineFault),"body detail merge fault remains uncertain");
    verify(pm_remove_body_detail(ptr,0xc4a50ff5,0x44e21c90)==static_cast<int>(t::ApplyResult::EngineFault),"body detail removal fault remains uncertain");
    verify(GetLastError()==0xabcdef,"body detail fault paths preserve LastError");raises=false;
    expected_key=0x7d49e472;expected_state=0x339ebdba;
    verify(pm_merge_body_detail(ptr,0x339ebdba7d49e472ull,0xff030401)==0 && exact,"Jason exact profile state forwards normal merge ABI");
    verify(pm_remove_body_detail(ptr,expected_key,expected_state)==0 && exact,"Jason exact body detail forwards targeted removal ABI");
    verify(pm_merge_body_detail(ptr,0x44e21c907d49e472ull,0xff030401)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"Jason guessed default state refused by runtime boundary");
    verify(GetLastError()==0xabcdef,"Jason body detail preserves LastError");
    expected_flags=0xff0f0401;
    verify(pm_merge_body_detail(ptr,0x339ebdba7d49e472ull,expected_flags)==0 && exact,"actor-derived mask0F forwards for exact Jason recipe");
    expected_key=0xc4a50ff5;expected_state=0x44e21c90;
    verify(pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,expected_flags)==0 && exact,"actor-derived mask0F forwards for exact female detail");
    for(const auto flags:{0xff010401u,0xff070401u,0xff0f0411u,0xff0f0404u,0xff0f0001u})
        verify(pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,flags)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"other masks owners kinds and flags remain refused");
    verify(merge(ptr,0xf7b47268,0x0ca9532a,expected_flags)==static_cast<int>(t::ApplyResult::InvalidDescriptor),"body experiment does not relax clothing flags");
    verify(GetLastError()==0xabcdef,"mask0F experiment preserves LastError");
    const auto calls_before_preflight=merges+removes;
    make_cache(0xc4a50ff5,0x44e21c90,0);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==0,"empty prepared request distinguished from invalid query");
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff0f0401)==0,"cache identity excludes the measured request stage mask");
    make_cache(0xc4a50ff5,0x44e21c90,1);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff0f0401)==1,"nonempty original fixture request counted");
    make_cache(0xc4a50ff5,0x44e21c90,1,4);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff0f0401)==1,"live count at274 is returned instead of capacity4 at270");
    make_cache(0xc4a50ff5,0x44e21c90,0,4);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff0f0401)==0,"allocated capacity with zero live definitions remains an empty request");
    make_cache(0xc4a50ff5,0x44e21c90,2,1);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff0f0401)==UINT32_MAX,"live definition count greater than capacity is refused");
    make_cache(0xc4a50ff5,0x44e21c90,1,4097);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff0f0401)==UINT32_MAX,"unbounded allocation capacity is refused independently of live count");
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff070401)==UINT32_MAX,"unqualified stage mask refused before cache lookup");
    verify(pm_body_detail_definition_count(0x44e21c90f7b47268ull,0xff030401)==UINT32_MAX,"clothing is outside anatomical preflight scope");
    make_cache(0xc4a50ff5,0x44e21c90,4097);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==UINT32_MAX,"unbounded prepared definitions refused");
    make_cache(0xc4a50ff5,0x44e21c90,1);std::uintptr_t unreadable=1;
    std::memcpy(cached_request.data()+0x278,&unreadable,8);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==UINT32_MAX,"unreadable definition array refused");
    make_cache(0xc4a50ff5,0x44e21c90,1);cache_group[0]=0x80;
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==UINT32_MAX,"missing cached request is not reported as a valid empty request");
    make_cache(0xc4a50ff5,0x44e21c90,1);cache_group[1]=cache_group[0];
    std::memcpy(cache_group.data()+32,cache_group.data()+16,16);
    verify(pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==UINT32_MAX,"duplicate cache identity refused");
    make_cache(0x7d49e472,0x339ebdba,1);
    verify(pm_body_detail_definition_count(0x339ebdba7d49e472ull,0xff0f0401)==1,"Jason exact profile state has the same bounded cache contract");
    cache_header.count=3;
    verify(pm_body_detail_definition_count(0x339ebdba7d49e472ull,0xff0f0401)==UINT32_MAX,"nonpoweroftwo cache header refused");
    verify(merges+removes==calls_before_preflight,"preflight makes no engine or mutation calls");
    verify(GetLastError()==0xabcdef,"read-only preflight preserves LastError");
    expected_key=0xc4a50ff5;expected_state=0x44e21c90;make_cache(expected_key,expected_state,1);
    cached_definition.fill(0);std::uint32_t category=0x560bfb65;
    verify(pm_body_detail_definition_present(0x44e21c90c4a50ff5ull,0xff0f0401)==0,"nonempty unrelated definition does not qualify requested body detail");
    std::memcpy(cached_definition.data()+0x50,&expected_key,4);std::memcpy(cached_definition.data()+0x3c,&expected_state,4);std::memcpy(cached_definition.data()+0x54,&category,4);
    verify(pm_body_detail_definition_present(0x44e21c90c4a50ff5ull,0xff0f0401)==1,"exact resolved128 key state and category qualify together");
    category^=1;std::memcpy(cached_definition.data()+0x54,&category,4);
    verify(pm_body_detail_definition_present(0x44e21c90c4a50ff5ull,0xff0f0401)==UINT32_MAX,"wrong resolved category cannot become applicability evidence");
    auto wrong_lookup=profile;wrong_lookup.lookup.hash[0]^=1;
    verify(w::configure_fixture(wrong_lookup,true) && pm_clothing_merge_capability()==1 && pm_clothing_remove_capability()==1,"lookup fingerprint does not change clothing profile support");
    verify(pm_body_detail_capability()==0 && pm_body_detail_definition_count(0x44e21c90c4a50ff5ull,0xff030401)==UINT32_MAX,"additional lookup fingerprint gates body APIs only");
    verify(pm_merge_body_detail(ptr,0x44e21c90c4a50ff5ull,0xff0f0401)==static_cast<int>(t::ApplyResult::UnsupportedImage),"body mutation also requires its preflight profile");
    auto bad=profile;bad.timestamp^=1;
    verify(!w::configure_fixture(bad,true),"wrong timestamp refused");
    std::printf("%u clothing bridge checks passed; synthetic helpers only.\n",checked);
    return checked;
}
