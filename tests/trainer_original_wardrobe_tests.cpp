#include "../src/trainer/original_wardrobe.hpp"
#include "../src/trainer/npc_wardrobe.hpp"
#include <iostream>
#include <stdexcept>
namespace {
using namespace mandy;int checks{};void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
CompositionSubject subject(){
    CompositionSubject out;out.ped={1,2};out.persona=0x072b3ff4;out.model=0xfbf1dae41545b75dull;out.process_token=123;
    out.parts={{0x1ffa54dc,0x44e21c90,0x378ad10c,0,CompositionKind::Identity,true},{0xb9bab173,0x44e21c90,0x3817131d,0,CompositionKind::Identity,true},{0x25789079,0x44e21c90,0x44925bfd,0,CompositionKind::Identity,true},
        {0x7d49e472,0x6e40ccf6,0x2a7a13a4,0,CompositionKind::BodyDetail,true},{0x76978833,0x6e40ccf6,0x8c8f5410,0,CompositionKind::Identity,true},{201,202,203,0,CompositionKind::Clothing,true}};
    for(auto& p:out.parts){p.requested_state=p.key==0x7d49e472?0x339ebdba:p.key==0x76978833?0x44e21c90:p.state;p.context=0x3d00fbce;p.source_extra=1;p.source_provenance=true;p.source_basis=CompositionSource::ActualActor;}return out;
}
struct Harness {
    inline static Harness* active{};CompositionSubject current=subject(),stored;std::uint64_t token{},session=77;bool native_held{},ready=true,refuse_capture{},bad_getter{},refuse_opaque_profile{};
    unsigned captures{},recaptures{},prepares{},replacements{},caller_releases{},token_releases{},captures_read{};
    Harness(){active=this;}
    OriginalWardrobeFunctions functions(){OriginalWardrobeFunctions f;
        f.capability=[](){return 1u;};
        f.capture=[](auto ped,auto session,std::uint64_t* out){auto& h=*active;check(ped==0x20000&&session==h.session,"host baseline is bound to real actor pointer and explicit session");if(h.refuse_capture)return 5;if(!h.token){h.token=10;h.stored=h.current;++h.captures;}*out=h.token;return 0;};
        f.recapture=[](auto old,auto ped,auto session,std::uint64_t* out){auto& h=*active;check(old==h.token&&ped==0x20000&&session==h.session&&!h.native_held,"atomic recapture never forgets a pending native restore");++h.recaptures;if(h.refuse_capture)return 5;for(const auto& p:h.current.parts)if((p.source_extra>>16)&&h.refuse_opaque_profile)return 3;h.stored=h.current;*out=++h.token;return 0;};
        f.original=[](auto token,auto ped,auto session,void* output,std::uint32_t capacity,std::uint32_t* count){auto& h=*active;check(token==h.token&&ped==0x20000&&session==h.session&&capacity==128,"readonly original getter uses opaque host-owned actor receipt");*count=static_cast<std::uint32_t>(h.stored.parts.size());auto* rows=static_cast<CompositionRow*>(output);for(std::size_t i=0;i<h.stored.parts.size();++i)rows[i]=composition_row(h.stored.parts[i]);if(h.bad_getter)rows[0].category^=1;return 0;};
        f.prepare=[](auto token,auto ped,auto session,void* out){auto& h=*active;check(token==h.token&&ped==0x20000&&session==h.session&&!h.native_held,"full restore uses captured token, never caller body-state requests");++h.prepares;h.native_held=true;*static_cast<OutfitDescriptor*>(out)={0x12345678,0xff0f0002};return 0;};
        f.matches=[](auto token,auto ped,auto session,auto low,auto high){auto& h=*active;return h.native_held&&token==h.token&&ped==0x20000&&session==h.session&&low==0x12345678&&high==0xff0f0002?1u:0u;};
        f.verified=[](auto token,auto ped,auto session){auto& h=*active;return token==h.token&&ped==0x20000&&session==h.session&&!h.native_held&&same_subject(h.current,h.stored)&&same_parts(h.current.parts,h.stored.parts)?1u:0u;};
        f.release=[](auto token,auto ped,auto session){auto& h=*active;if(token!=h.token||ped!=0x20000||session!=h.session||h.native_held)return 5;++h.token_releases;h.token=0;return 0;};return f;
    }
    CompositionBackend engine(){CompositionBackend b;b.qualified=[](){return true;};b.capture=[this](){++captures_read;return std::optional{current};};
        b.ready=[this](OutfitDescriptor){return ready;};b.definitions=[](OutfitDescriptor,const CompositionPlan&){return true;};
        b.replace=[this](Entity target,OutfitDescriptor){check(target.lo==current.ped.lo&&target.hi==current.ped.hi,"full original restore applies to actual captured entity");for(const auto& p:stored.parts)if(p.key==0x7d49e472)check(p.requested_state==0x339ebdba&&p.state==0x6e40ccf6,"original source retains requested339 and resolved6E without substitution");++replacements;current=stored;return GarmentSubmission::Accepted;};
        b.release=[this](OutfitDescriptor){check(native_held,"native caller lease released exactly once");++caller_releases;native_held=false;return GarmentSubmission::Accepted;};b.attached=[](Entity,OutfitDescriptor){return true;};
        b.abandon_attached=b.release;return b;
    }
    OriginalWardrobe port(){return OriginalWardrobe(engine(),functions(),[](Entity e){return e.lo==1&&e.hi==2?std::uint64_t{0x20000}:0ull;},session);}
};
void full_restore_and_atomic_capture(){
    Harness h;auto original=h.port();const auto before=h.current;check(original.capture(before)&&original.valid()&&original.token()==10,"initial real-source baseline captures before any mutation");
    for(auto& p:h.current.parts){if(p.key==0x7d49e472)p.state=0x339ebdba;if(p.key==0x76978833)p.state=0x44e21c90;}
    check(!original.verified()&&same_parts(h.current.parts,before.parts)==false,"same clothes do not mean original body conditions restored");
    check(original.restore(0).accepted,"full original source restore runs even after all garments already match");
    auto result=original.poll(0);check(!original.capture(h.current)&&h.recaptures==0&&h.native_held,"new capture cannot replace original authority while a native caller lease is pending");const auto read_count=h.captures_read;for(std::uint64_t t=100;t<500;t+=100)original.poll(t);check(h.captures_read==read_count,"full restore gives engine idle time between bounded500ms observations");
    for(std::uint64_t t=500;t<4000&&result.state==WardrobeFlowJobState::Pending;t+=100)result=original.poll(t);
    check(result.state==WardrobeFlowJobState::Succeeded&&result.resources_released&&h.prepares==1&&h.replacements==1&&h.caller_releases==1&&!original.held()&&original.verified(),"full original conditions are exact before verified cleanup; one acquire/apply/release");
    check(original.message().find("Captured outfit restored")!=std::string::npos,"successful user Reset does not report a false clothing failure");
    h.current.parts.push_back({301,302,303,0,CompositionKind::Clothing,true,302,0x3f800001,true,CompositionSource::ActualActor});h.refuse_capture=true;
    check(!original.capture(h.current)&&original.valid()&&original.token()==10&&h.stored.parts.size()==before.parts.size(),"refused atomic newClear retains old exact Reset authority");
    h.refuse_capture=false;h.refuse_opaque_profile=true;check(!original.capture(h.current)&&original.token()==10&&h.stored.parts.size()==before.parts.size(),"unqualified opaque-copy profile refuses without silently erasing genuine padding or losing prior authority");
    h.refuse_opaque_profile=false;check(original.capture(h.current)&&original.token()==11&&h.stored.parts.size()==before.parts.size()+1,"qualified explicit newClear atomically captures currently worn native-source outfit");
    const auto new_snapshot=original.snapshot();check(new_snapshot&&new_snapshot->parts.back().key==301&&new_snapshot->parts.back().source_extra==0x3f800001&&new_snapshot->parts.back().context==0,"host-qualified opaque source fields are retained byte-exact without frontend normalization");
    check(original.discard(false)&&h.token_releases==1&&!original.valid(),"read-only snapshot discard makes no game/Native lease mutation");
}
void session_forces_original_restore(){
    Harness h;auto port=h.port();unsigned phases=0;WardrobeFlowJobResult clothing{};
    OriginalWardrobeHooks hooks{[&](const auto& before){return port.capture(before);},[&](){return port.restore(500);},[&](){return port.poll(500+100*phases++);},[&](){port.cancel();},[&](){return port.held();},[&](){return port.verified();},[&](bool exact){return port.discard(exact);},[&](){return port.valid();},[&](){return port.snapshot();}};
    const auto lookup=[&](auto key,auto state)->std::optional<CompositionPart>{for(const auto& p:h.current.parts)if(p.key==key&&p.state==state)return p;for(const auto& p:h.stored.parts)if(p.key==key&&p.state==state)return p;return {};};
    WardrobeFlowBackend backend;backend.begin=[&](const WardrobeFlowSubject&,WardrobeFlowPhase phase,const std::vector<WardrobeFlowChange>& changes){check(phase==WardrobeFlowPhase::ClearClothing,"Reset bypasses per-leaf clothing restoration when original token exists");for(const auto& c:changes)std::erase_if(h.current.parts,[&](const auto& p){return p.key==c.part.key;});for(auto& p:h.current.parts){if(p.key==0x7d49e472)p.state=0x339ebdba;if(p.key==0x76978833)p.state=0x44e21c90;}clothing={WardrobeFlowJobState::Succeeded,true,"fixture clear"};return WardrobeFlowStart{true,"fixture"};};backend.poll=[&](){return clothing;};backend.cancel=[]{};
    NpcWardrobeSession session([&](){return std::optional{h.current};},lookup,backend,[&](){return port.held();},JasonWardrobeScope::ActualPlayer,hooks);
    check(session.clear(0),"actual-player Clear captures original token before first clothing operation");session.advance(100);check(session.verified()&&!session.blocks_other_actions(),"clean Clear leaves normal dressing/gameplay unlocked");
    // Simulate the measured failed per-leaf reset: clothes match but masks do not.
    for(const auto& p:h.stored.parts)if(p.kind==CompositionKind::Clothing)h.current.parts.push_back(p);
    check(session.reset(200),"Reset starts original operation even with no clothing diff");for(std::uint64_t now=300;now<10000&&session.active();now+=100)session.advance(now);
    check(session.verified()&&same_parts(h.current.parts,h.stored.parts)&&h.replacements==1&&!port.held(),"forced full original recipe restores both covered-state masks and exact outfit");
}
}
int main(){try{full_restore_and_atomic_capture();session_forces_original_restore();std::cout<<checks<<" original wardrobe baseline checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
