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
#include "appearance/appearance.hpp"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace a=pm::appearance;
unsigned test_transient_appearance();
unsigned test_wardrobe_appearance();
unsigned test_recipe_appearance();
unsigned test_composition_bridge();
namespace {
unsigned checks=0;
void check(bool condition,const char* text){++checks;if(!condition){std::fprintf(stderr,"FAILED: %s\n",text);std::exit(1);}}
std::atomic<bool> missing_mandy{false};
thread_local std::uint64_t last_key=0;
thread_local std::uint32_t* last_out=nullptr;
thread_local std::uint8_t last_query=0;
volatile std::uintptr_t after_call=0;
__declspec(noinline) std::uintptr_t fixture(std::uint64_t key,std::uint32_t* out,std::uint8_t query){
    last_key=key;last_out=out;last_query=query;
    if(key==a::mandy_key&&missing_mandy.load()){SetLastError(0xabcd);return 0;}
    const std::uint32_t index=key==a::lucia_key?101u:key==a::mandy_key?202u:303u;
    if(out)*out=index;
    SetLastError(0x2300u+query);
    return 0xfeed0000u+index;
}
using Lookup=std::uintptr_t(*)(std::uint64_t,std::uint32_t*,std::uint8_t);
Lookup volatile fixture_call=&fixture;
std::atomic<bool> flip_during_request{false};
thread_local std::uint64_t requested_model=0;
thread_local std::uint32_t requested_flags=0;
__declspec(noinline) std::uint32_t fixture_request(std::uint64_t key,std::uint32_t flags){
    requested_model=key;requested_flags=flags;
    if(flip_during_request.exchange(false))a::set_mode(a::Mode::ExperimentalModelAlias,true);
    std::uint32_t index=0;
    fixture_call(key,&index,static_cast<std::uint8_t>(flags));
    SetLastError(0x99887766);return index;
}
using Request=std::uint32_t(*)(std::uint64_t,std::uint32_t);
Request volatile request_call=&fixture_request;
__declspec(noinline) std::uintptr_t via_caller(std::uint64_t key,std::uint32_t* out,std::uint8_t query){
    const auto result=fixture_call(key,out,query);after_call=result;return result;
}
__declspec(noinline) std::uint32_t via_request(std::uint64_t key,std::uint32_t flags){
    const auto result=request_call(key,flags);after_call=result;return result;
}
a::FixtureProfile profile(){
    auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    const auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    const auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    a::FixtureProfile p{base,nt->OptionalHeader.SizeOfImage,nt->FileHeader.TimeDateStamp,
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&fixture)-reinterpret_cast<std::uintptr_t>(base)),64,{}};
    p.request_rva=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&fixture_request)-reinterpret_cast<std::uintptr_t>(base));
    p.request_bytes=64;
    check(a::sha256(&fixture,p.bytes,p.fingerprint),"hash synthetic fixture");
    check(a::sha256(&fixture_request,p.request_bytes,p.request_fingerprint),"hash request fixture");return p;
}
}
int main(){
    const std::array<unsigned char,32> empty_sha{0xe3,0xb0,0xc4,0x42,0x98,0xfc,0x1c,0x14,0x9a,0xfb,0xf4,0xc8,0x99,0x6f,0xb9,0x24,0x27,0xae,0x41,0xe4,0x64,0x9b,0x93,0x4c,0xa4,0x95,0x99,0x1b,0x78,0x52,0xb8,0x55};
    const std::array<unsigned char,32> abc_sha{0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    std::array<unsigned char,32> hash{};
    check(a::sha256("",0,hash)&&hash==empty_sha,"fresh SHA256 matches the empty standard vector");
    char changing[]{'a','b','c'};
    check(a::sha256(changing,3,hash)&&hash==abc_sha,"fresh SHA256 matches abc standard vector");
    changing[2]='d';check(a::sha256(changing,3,hash)&&hash!=abc_sha,"changing bytes at the same address changes the fingerprint");
    changing[2]='c';check(a::sha256(changing,3,hash)&&hash==abc_sha,"a later call rehashes restored bytes");
    std::atomic<unsigned> hash_errors{};std::vector<std::thread> hash_workers;
    for(unsigned t=0;t<4;++t)hash_workers.emplace_back([&]{for(unsigned i=0;i<64;++i){std::array<unsigned char,32> actual{};const bool odd=(i&1)!=0;if(!a::sha256(odd?"abc":"",odd?3:0,actual)||actual!=(odd?abc_sha:empty_sha))++hash_errors;}});
    for(auto& worker:hash_workers)worker.join();
    check(hash_errors==0,"parallel fingerprints use independent per-call hash objects");
    auto p=profile();
    a::Config cfg{p.image_base,p.image_size,a::Mode::Observe,false,nullptr,0};
    check(a::attach({}).status==a::Status::Disabled,"off does not inspect image");
    check(a::attach({nullptr,0,a::Mode::Observe}).status==a::Status::UnsupportedImage,"null image refused");
    auto invalid=cfg;invalid.mode=a::Mode::ExperimentalModelAlias;
    check(a::attach_fixture(invalid,p).status==a::Status::ExperimentalConsentRequired,"alias requires consent");
    invalid.experimental_consent=true;invalid.mode=a::Mode::ExperimentalCallerAlias;
    check(a::attach_fixture(invalid,p).status==a::Status::CallerScopeRequired,"caller alias requires scope");
    auto bad=p;bad.fingerprint[0]^=1;
    check(a::attach_fixture(cfg,bad).status==a::Status::FingerprintMismatch,"fingerprint mismatch refused");
    bad=p;bad.request_fingerprint[0]^=1;
    check(a::attach_fixture(cfg,bad).status==a::Status::FingerprintMismatch,"request fingerprint mismatch refused before either hook");
    bad=p;bad.timestamp^=1;
    check(a::attach_fixture(cfg,bad).status==a::Status::UnsupportedImage,"timestamp mismatch refused");
    bad=p;bad.rva=static_cast<std::uint32_t>(p.image_size-1);
    check(a::attach_fixture(cfg,bad).status==a::Status::UnsupportedImage,"out of image refused");
    SetLastError(0x778899);
    check(a::attach_fixture(cfg,p).status==a::Status::Installed,"real MinHook attach");
    check(GetLastError()==0x778899,"attach preserves LastError");
    check(a::attach_fixture(cfg,p).status==a::Status::AlreadyInstalled,"second attach refused");
    std::uint32_t index=0;
    auto result=via_caller(a::lucia_key,&index,0xfe);
    check(result==0xfeed0000u+101&&index==101,"observe forwards coherent return and index");
    check(last_key==a::lucia_key&&last_out==&index&&last_query==0xfe,"observe forwards full arguments");
    check(GetLastError()==0x23fe,"observe preserves returned LastError");
    a::Event e{};check(a::event(0,e)&&e.requested_key==a::lucia_key&&!e.remapped&&e.caller_return_rva,"bounded event");
    const auto allowed_return=e.caller_return_rva;
    check(via_request(a::lucia_key,0xfedcba98)==101,"observe request is original model");
    check(requested_model==a::lucia_key&&requested_flags==0xfedcba98&&last_key==a::lucia_key,"observe request preserves full key and flags");
    check(a::event(2,e)&&e.streaming_request&&e.caller_return_rva&&e.request_flags==0xfedcba98,"request event records raw flags and caller");
    const auto allowed_request_return=e.caller_return_rva;
    check(a::set_mode(a::Mode::ExperimentalModelAlias,false)==a::Status::ExperimentalConsentRequired,"live consent gate");
    check(a::set_mode(a::Mode::ExperimentalModelAlias,true)==a::Status::Installed,"enable diagnostic alias");
    index=0;result=via_caller(a::lucia_key,&index,0xa5);
    check(result==0xfeed0000u+202&&index==202,"alias pointer and index are both Mandy");
    check(last_key==a::mandy_key&&last_out==&index&&last_query==0xa5,"alias preserves raw mode and out pointer");
    check(GetLastError()==0x23a5,"alias returned LastError preserved");
    check(via_request(a::lucia_key,0x80fedcba)==202,"paired request and lookup resolve Mandy");
    check(requested_model==a::mandy_key&&requested_flags==0x80fedcba&&last_key==a::mandy_key,"stream builder and lookup receive the same effective key");
    check(GetLastError()==0x99887766,"request returned LastError preserved");
    check(a::set_mode(a::Mode::Observe,false)==a::Status::Installed,"observe for mid-request toggle");
    flip_during_request.store(true);
    check(via_request(a::lucia_key,0x14)==101&&requested_model==a::lucia_key&&last_key==a::lucia_key,"mid-request mode toggle cannot split request key and lookup key");
    via_caller(static_cast<std::uint32_t>(a::lucia_key),&index,1);
    check(last_key==static_cast<std::uint32_t>(a::lucia_key)&&index==303,"truncated 32-bit control not redirected");
    missing_mandy.store(true);index=0;result=via_caller(a::lucia_key,&index,0x11);
    check(result==0xfeed0000u+101&&index==101&&last_key==a::lucia_key,"missing target falls back coherently");
    check(GetLastError()==0x2311,"fallback retains original call error");missing_mandy.store(false);
    result=via_caller(a::mandy_key,nullptr,3);
    check(result==0xfeed0000u+202&&last_out==nullptr,"nullable output forwarded");
    const auto count=a::snapshot().lucia_requests;
    check(a::set_mode(a::Mode::Off,false)==a::Status::Installed,"disable retains forwarding hook");
    via_caller(a::lucia_key,&index,0);
    check(index==101&&a::snapshot().lucia_requests==count,"disabled does not observe or redirect");
    check(a::set_mode(a::Mode::ExperimentalModelAlias,true)==a::Status::Installed,"reenable");
    std::atomic<unsigned> failures=0;
    std::vector<std::thread> threads;
    for(unsigned t=0;t<8;++t)threads.emplace_back([&]{for(unsigned n=0;n<200;++n){
        std::uint32_t output=0;const auto value=fixture_call(a::lucia_key,&output,0x42);
        if(output!=202||value!=0xfeed0000u+202||GetLastError()!=0x2342)failures.fetch_add(1);
        const auto requested=request_call(a::lucia_key,0x12345678);
        if(requested!=202||requested_model!=a::mandy_key||last_key!=a::mandy_key||requested_flags!=0x12345678||GetLastError()!=0x99887766)failures.fetch_add(1);
    }});
    for(auto& t:threads)t.join();
    check(failures.load()==0,"concurrent calls preserve coherent alias outputs");
    const auto snapshot=a::snapshot();
    check(snapshot.in_flight==0&&snapshot.event_overflow>0,"bounded events overflow without blocking");
    check(!snapshot.wardrobe_retention_verified&&!snapshot.global_scene_coverage_verified,"lookup is not a wardrobe/global claim");
    check(a::detach_fixture_when_quiescent(),"fixture detach after join");
    via_caller(a::lucia_key,&index,0);check(index==101,"original restored");
    cfg.mode=a::Mode::ExperimentalCallerAlias;cfg.experimental_consent=true;
    cfg.appearance_return_rvas=&allowed_return;cfg.appearance_return_rva_count=1;
    check(a::attach_fixture(cfg,p).status==a::Status::RequestScopeRequired,"scoped alias needs both lookup and request scopes");
    cfg.request_return_rvas=&allowed_request_return;cfg.request_return_rva_count=1;
    check(a::attach_fixture(cfg,p).status==a::Status::Installed,"scoped alias attach");
    via_caller(a::lucia_key,&index,0);check(index==202,"allowlisted return site redirected");
    fixture_call(a::lucia_key,&index,0);check(index==101,"unlisted caller preserved");
    check(via_request(a::lucia_key,7)==202&&requested_model==a::mandy_key,"allowlisted request is coherently redirected");
    check(request_call(a::lucia_key,7)==101&&requested_model==a::lucia_key&&last_key==a::lucia_key,"unlisted request remains coherent despite scoped lookup hook");
    check(!a::select_replacement(0x123456789abcdef0ull,false),"replacement selection requires consent");
    check(!a::select_replacement(0,true)&&!a::select_replacement(a::lucia_key,true),"zero and recursive source targets refused");
    check(a::select_replacement(0x123456789abcdef0ull,true),"private replacement identity can be selected");
    via_caller(a::lucia_key,&index,0x12);
    check(index==303&&last_key==0x123456789abcdef0ull,"scoped lookup substitutes complete selected target key");
    check(via_request(a::lucia_key,0x37)==303&&requested_model==0x123456789abcdef0ull&&last_key==requested_model,"request and nested lookup share selected replacement");
    check(a::set_mode(a::Mode::Off,false)==a::Status::Installed,"disable selected replacement routing");
    via_caller(a::lucia_key,&index,0);check(index==101,"disabled replacement restores original future lookup");
    check(a::select_replacement(a::mandy_key,true),"legacy Mandy target restored for other fixtures");
    check(a::detach_fixture_when_quiescent(),"second fixture detach");
    checks += test_transient_appearance();
    checks += test_wardrobe_appearance();
    checks += test_recipe_appearance();
    checks += test_composition_bridge();
    std::printf("%u checks passed; actual MinHook fixture; no game or GPU executed.\n",checks);
}
