#include "../src/trainer/npc_wardrobe.hpp"
#include "../src/trainer/targeted_clothing.hpp"
#include "../src/trainer/player_wardrobe.hpp"
#include "../src/trainer/clothing_leaf_controller.hpp"
#include <iostream>
#include <stdexcept>
namespace {
using namespace mandy;int checks{};
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
CompositionSubject original(){
    CompositionSubject out;out.ped={0x00860000,0x7766554433221100ull};out.persona=0x072b3ff4;out.model=0xfbf1dae41545b75dull;out.process_token=123;out.selector=0;
    out.parts={{0x1ffa54dc,0x44e21c90,0x378ad10c,0,CompositionKind::Identity,true},{0xb9bab173,0x44e21c90,0x3817131d,0,CompositionKind::Identity,true},
        {0x25789079,0x44e21c90,0x44925bfd,0,CompositionKind::Identity,true},{101,102,103,0,CompositionKind::Unknown,true},
        {0x76978833,0x6e40ccf6,0x8c8f5410,0,CompositionKind::Identity,true},
        {201,202,203,0,CompositionKind::Clothing,true},{301,302,303,0,CompositionKind::Clothing,true},
        {kJasonBodyDetailKey,0x6e40ccf6,kJasonBodyDetailCategory,0x2eca5f61,CompositionKind::BodyDetail,true,0x339ebdba,1,true}};
    for(auto& part:out.parts){part.requested_state=part.key==kJasonBodyDetailKey?0x339ebdba:part.key==0x76978833?0x44e21c90:part.state;part.context=0x3d00fbce;part.source_extra=1;part.source_provenance=true;part.source_basis=CompositionSource::ActualActor;}
    return out;
}
struct Fixture {
    CompositionSubject world=original(),player=original();bool available=true,held=false,resolve_clothing=false;unsigned submitted=0,native_adds=0,native_removes=0;
    WardrobeFlowPhase phase{};std::vector<WardrobeFlowChange> changes;WardrobeFlowJobResult result{};
    Fixture(){player.ped={999,998};player.persona=0xd058819f;player.model=0x6b13b6b43f959856ull;}
    CompositionLookup lookup(){return [this](auto key,auto state)->std::optional<CompositionPart>{for(const auto& part:world.parts)if(part.key==key&&part.state==state)return part;
        for(const auto& part:original().parts)if(part.key==key&&part.state==state)return part;
        if(key==kJasonBodyDetailKey&&state==kJasonBodyDetailState)return CompositionPart{key,state,kJasonBodyDetailCategory,0xb2a72a35,CompositionKind::BodyDetail,true};return {};};}
    WardrobeFlowBackend backend(){return {{},[this](const WardrobeFlowSubject& subject,WardrobeFlowPhase next,const std::vector<WardrobeFlowChange>& input){
        check(subject.entity.lo==world.ped.lo&&subject.entity.hi==world.ped.hi,"NPC operation uses actual full Entity16, not player handle");
        check(subject.persona==world.persona&&subject.model==world.model,"NPC phase retains its actual persona/model");++submitted;phase=next;changes=input;result={};return WardrobeFlowStart{true,"fixture queued real NPC phase"};},
        [this]{return result;},[this]{result={WardrobeFlowJobState::Failed,!held,"fixture canceled"};}};}
    NpcWardrobeSession session(JasonWardrobeScope scope=JasonWardrobeScope::NpcDiagnostic){return NpcWardrobeSession{[this]()->std::optional<CompositionSubject>{return available?std::optional{world}:std::nullopt;},lookup(),backend(),[this]{return held;},scope};}
    void finish(bool resources=true,bool success=true){
        for(const auto& change:changes){std::erase_if(world.parts,[&](const auto& p){return p.key==change.part.key;});
            if(change.kind==WardrobeFlowChangeKind::Merge){auto part=lookup()(change.part.key,change.part.state);check(part.has_value(),"mutation state came from registered metadata");world.parts.push_back(*part);}
            if(change.part.key==kJasonBodyDetailKey){if(change.kind==WardrobeFlowChangeKind::Merge)++native_adds;else ++native_removes;}}
        if(resolve_clothing){const bool dressed=std::any_of(world.parts.begin(),world.parts.end(),[](const auto& p){return p.kind==CompositionKind::Clothing;});
            for(auto& part:world.parts){part.context=dressed?0x3d00fbce:0xa9b35519;if(part.key==kJasonBodyDetailKey)part.state=dressed?0x6e40ccf6:0x339ebdba;if(part.key==0x76978833)part.state=dressed?0x6e40ccf6:0x44e21c90;}}
        result={success?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,resources,"fixture native readback confirmed"};
    }
};
void preserve_and_restore(){
    Fixture f;const auto player_before=f.player;auto session=f.session();
    check(session.clear(0)&&session.session()&&session.active(),"genuine existing Jason opens isolated Clear session");
    check(!session.exit(),"exit refuses while actual NPC operation is pending");
    f.finish();session.advance(100);check(session.verified()&&!session.active()&&session.session()&&session.addon_parts()==0,"pre-existing native variant is not added or owned by addon");
    check(f.native_adds==0&&f.native_removes==0,"Clear never submits resolved6E as request or overwrites it with339");
    const auto selected=std::find_if(f.world.parts.begin(),f.world.parts.end(),[](const auto& p){return p.key==kJasonBodyDetailKey;});
    check(selected!=f.world.parts.end()&&selected->state==0x6e40ccf6&&selected->requested_state==0x339ebdba&&selected->context==0x3d00fbce,"actual resolved/requested/context body provenance is preserved");
    check(!session.exit()&&!session.clear(200),"cleared session retains global reservation and cannot clobber its baseline");
    check(session.reset(300),"Reset uses separately captured NPC outfit");f.finish();session.advance(400);
    check(session.verified()&&same_parts(f.world.parts,original().parts)&&session.addon_parts()==0,"NPC original exact clothing and pre-existing body state restored");
    check(session.exit()&&!session.session()&&!session.held(),"exit releases diagnostic target only after exact restoration/cleanup");
    check(same_subject(f.player,player_before)&&same_parts(f.player.parts,player_before.parts),"player actor and outfit remain untouched by NPC operations");
}
void cleanup_and_binding(){
    Fixture f;auto session=f.session();session.clear(0);f.held=true;f.finish(false);session.advance(100);
    check(session.active()&&!session.verified()&&!session.exit()&&!session.reset(200),"cleanup acknowledgment is mandatory; no timeout release or premature Reset");
    f.held=false;f.result.resources_released=true;session.advance(300);check(session.verified(),"actual cleanup permits completion");
    f.available=false;check(!session.reset(400)&&!session.exit()&&f.submitted==1,"despawned target never redirects mutation to player/another NPC");
    f.available=true;auto stable=f.world;f.world.ped.hi++;check(!session.reset(500)&&!session.exit(),"real Entity16 generation drift refuses");f.world=stable;
    f.world.process_token++;check(!session.reset(600),"NPC process binding drift refuses");f.world=stable;
    f.world.selector++;check(!session.reset(700),"NPC original selector drift refuses");f.world=stable;
    check(session.reset(800),"same actual target can restore after transient capture refusal");f.finish();session.advance(900);check(session.exit(),"restored original target exits cleanly");
}
void refusal_and_missing_body(){
    auto no_body=original();no_body.parts.pop_back();unsigned fallbacks=0;
    const auto fallback=[&](auto key,auto state)->std::optional<CompositionPart>{++fallbacks;return CompositionPart{key,state,kBodyDetailCategory,0,CompositionKind::BodyDetail,true};};
    check(!selected_native_body(no_body,kJasonBodyDetailKey,kJasonBodyDetailCategory,fallback)&&fallbacks==0,"ordinary male body flow also refuses unqualified absent-part request before preparation");
    check(selected_native_body(no_body,kBodyDetailKey,kBodyDetailCategory,fallback).has_value()&&fallbacks==1,"qualified female missing-detail fallback remains available");
    Fixture bad;bad.world.parts.erase(bad.world.parts.begin());auto refused=bad.session();check(!refused.clear(0)&&bad.submitted==0,"incomplete actual male marker set refuses before native action");
    Fixture absent;absent.world.parts.pop_back();auto session=absent.session();check(!session.clear(0)&&!session.session()&&absent.submitted==0,"missing male detail refuses before any clothing or unverified339-resolved-state experiment");
    Fixture changed;auto guarded=changed.session();guarded.clear(0);changed.finish();guarded.advance(100);changed.world.parts.back().state^=1;
    check(!guarded.reset(200)&&!guarded.exit(),"unverified native variant drift is not silently overwritten or re-labelled addon-owned");
}
void recovery_retry(){
    Fixture f;auto session=f.session();session.clear(0);f.finish(true,false);session.advance(100);
    check(!session.active()&&session.session()&&!session.verified(),"failed clothing step retains original NPC baseline after actual resource cleanup");
    f.held=true;unsigned retries=0;
    check(!session.reset(200,[&]{++retries;return false;})&&retries==1&&!session.exit(),"temporarily refused exact recovery retains session and blocks unsafe exit");
    check(session.reset(300,[&]{++retries;return true;})&&retries==2&&!session.exit(),"explicit Reset can retry exact host recovery before starting another outfit mutation");
    f.world=original();f.held=false;
    check(session.reset(400)&&session.verified()&&session.exit(),"acknowledged exact recovery permits final baseline Reset and clean exit");
}
void measured_resolution_and_exact_reset(){
    Fixture f;f.resolve_clothing=true;auto session=f.session();const auto before=f.world;
    check(session.clear(0),"source-backed existing Jason resolution fixture starts");f.finish();session.advance(100);
    check(session.verified()&&!session.active()&&f.native_adds==0&&f.native_removes==0,"measured source-backed resolution does not cause false identity recovery or a body mutation");
    const auto body=std::find_if(f.world.parts.begin(),f.world.parts.end(),[](const auto& p){return p.key==kJasonBodyDetailKey;});
    const auto hair=std::find_if(f.world.parts.begin(),f.world.parts.end(),[](const auto& p){return p.key==0x76978833;});
    check(body!=f.world.parts.end()&&body->state==0x339ebdba&&body->requested_state==0x339ebdba&&body->context==0xa9b35519&&hair!=f.world.parts.end()&&hair->state==0x44e21c90,"raw actual after-resolution rows are retained, never normalized back to6E");
    check(!session.exit(),"resolution-equivalent Clear does not weaken exact original outfit exit");
    check(session.reset(200),"Reset restores original captured clothes instead of requesting resolved6E body states");
    check(std::none_of(f.changes.begin(),f.changes.end(),[](const auto& c){return c.part.key==kJasonBodyDetailKey||c.part.key==0x76978833||c.part.state==0x6e40ccf6;}),"no direct body/variant or resolved6E request enters Reset");
    f.finish();session.advance(300);check(session.verified()&&same_parts(f.world.parts,before.parts)&&session.exit(),"original clothing resolves both body components back to exact6E before verified Reset/exit");
    auto after=before;for(auto& part:after.parts){if(part.key==kJasonBodyDetailKey)part.state=0x339ebdba;if(part.key==0x76978833)part.state=0x44e21c90;}
    check(measured_jason_resolution(before,after,kJasonBodyDetailKey)&&measured_jason_resolution(before,after,0x76978833),"only two measured actual requested/resolved pairs qualify");
    auto invalid=after;invalid.parts.back().requested_state=0x44e21c90;check(!measured_jason_resolution(before,invalid,kJasonBodyDetailKey),"wrong before/after requested body state refuses");
    invalid=after;invalid.parts.back().source_provenance=false;check(!measured_jason_resolution(before,invalid,kJasonBodyDetailKey),"metadata-only body record cannot claim actual owner provenance");
    invalid=after;invalid.parts[0].source_provenance=false;check(!measured_jason_resolution(before,invalid,kJasonBodyDetailKey),"all three male markers need actual source receipts");
    invalid=after;invalid.process_token++;check(!measured_jason_resolution(before,invalid,kJasonBodyDetailKey),"process drift cannot reuse measured equivalence");
    invalid=after;invalid.parts.back().context=0;check(!measured_jason_resolution(before,invalid,kJasonBodyDetailKey),"invented context0 refuses");
    invalid=after;invalid.parts.back().source_extra=2;check(!measured_jason_resolution(before,invalid,kJasonBodyDetailKey),"unmeasured source flags refuse");
    check(!measured_jason_resolution(before,after,101),"other protected identity keys never gain an equivalence rule");
    Fixture unfinished;unfinished.resolve_clothing=true;auto strict=unfinished.session();strict.clear(0);unfinished.finish();strict.advance(100);strict.reset(200);unfinished.resolve_clothing=false;unfinished.finish();strict.advance(300);
    check(!strict.verified()&&!strict.exit(),"restored clothes without original exact body resolutions cannot claim Reset or exit");
}
void targeted_resolution_is_scoped(){
    const auto run=[](bool measured){
        Fixture f;unsigned removes=0,finishes=0;TargetedClothingBackend backend;
        backend.capture=[&](){return std::optional{f.world};};backend.metadata=f.lookup();
        backend.remove=[&](Entity actual,auto key,auto state){check(actual.lo==f.world.ped.lo&&actual.hi==f.world.ped.hi&&key==201&&state==202,"targeted resolution phase mutates only the captured actual NPC garment");++removes;std::erase_if(f.world.parts,[&](const auto& p){return p.key==key;});for(auto& p:f.world.parts){if(p.key==kJasonBodyDetailKey)p.state=0x339ebdba;if(p.key==0x76978833)p.state=0x44e21c90;}return 0;};
        backend.observe_remove=[](){return 1u;};backend.finish_remove=[&](bool recovery){check(!recovery,"measured body resolution is not false identity-recovery authority");++finishes;return 0;};
        backend.wear=[](Entity,auto,auto,auto){return false;};backend.poll_wear=[](auto){return WardrobeFlowJobResult{};};backend.cancel_wear=[]{};
        if(measured)backend.resolution_equivalent=measured_jason_resolution;
        TargetedClothingBatch batch(backend);const auto world=f.world;const WardrobeFlowSubject target{world.ped,world.model,world.persona,NativeBodyType::Male,"fixture-actual-jason"};
        const std::array changes{WardrobeFlowChange{{201,202,203},WardrobeFlowChangeKind::Remove}};
        check(batch.begin(target,changes,0),"scoped protected-state fixture begins");batch.advance(0);batch.advance(500);
        check(!batch.active()&&!batch.held()&&batch.verified()==measured&&removes==1&&finishes==1,measured?"explicit genuine NPC policy accepts only measured body resolution after removal":"default targeted frontend remains exact and refuses changed body states");
    };run(true);run(false);
    Fixture metadata;metadata.world.parts[0].source_provenance=false;auto session=metadata.session();check(!session.clear(0)&&metadata.submitted==0,"NPC refuses metadata-only initial core before native mutation");
}
void normal_player_clear_wear_reset(){
    Fixture f;f.resolve_clothing=true;const auto original_player=f.world;auto player=f.session(JasonWardrobeScope::ActualPlayer);
    check(player.clear(0)&&player.blocks_other_actions(),"actual-player scope blocks while Clear is pending");f.finish();player.advance(100);
    check(player.verified()&&player.session()&&!player.blocks_other_actions(),"ordinary male Clear retains baseline without NPC research session lock");
    const auto generation=f.world.ped.hi;f.world.ped.hi++;const auto submitted=f.submitted;
    check(!player.reset(200)&&!player.remember()&&f.submitted==submitted,"changed actual player cannot redirect Reset or overwrite original captured male baseline");f.world.ped.hi=generation;
    check(player.remember(),"dressing after Clear reuses the original male baseline");
    const auto selected=[&](){auto metadata=f.world;for(auto& p:metadata.parts){p.source_provenance=false;p.source_basis=CompositionSource::Metadata;p.requested_state=p.source_extra=0;}return std::optional{metadata};};
    check(capture_player_wardrobe(selected,[&](){return std::optional{f.world};}).has_value(),"direct male Wear qualifies full actual-player Source24 after Clear");
    const auto before_wear=f.world;unsigned acquired=0,merged=0,released=0;OutfitDescriptor expected{(std::uint64_t{402}<<32)|401,0xff0f0401};
    ClothingLeafBackend backend;backend.qualified=[&](){return qualified_jason_player_source(f.world);};
    backend.prepare=[&](auto ped,auto key,auto state){check(ped==0x20000&&key==401&&state==402,"direct player Wear uses the actual player CPed and requested garment");++acquired;f.held=true;return ClothingLeafPreparation{GarmentSubmission::Accepted,expected,false};};
    backend.owned=[&](OutfitDescriptor d){return f.held&&d.low==expected.low&&d.high==expected.high;};backend.definitions=[](OutfitDescriptor){return 1u;};
    backend.merge=[&](auto ped,OutfitDescriptor d){check(ped==0x20000&&d.low==expected.low,"one normal Kind1 merge stays bound to actual player");++merged;f.world.parts.push_back({401,402,403,0,CompositionKind::Clothing,true,402,0x3f800001,true,CompositionSource::ActualActor});for(auto& p:f.world.parts){if(p.key==kJasonBodyDetailKey)p.state=0x6e40ccf6;if(p.key==0x76978833)p.state=0x6e40ccf6;}return GarmentSubmission::Accepted;};
    backend.verified=[&](OutfitDescriptor){bool garment=false;for(const auto& p:f.world.parts)garment|=p.key==401&&p.state==402;for(const auto& old:before_wear.parts)if(old.kind!=CompositionKind::Clothing){const auto current=std::find_if(f.world.parts.begin(),f.world.parts.end(),[&](const auto& p){return p.key==old.key&&p.category==old.category;});if(current==f.world.parts.end()||(current->state!=old.state&&!measured_jason_resolution(before_wear,f.world,old.key)))return 0u;}return garment?1u:0u;};
    backend.attached=[](OutfitDescriptor){return 1u;};backend.release=[&](OutfitDescriptor){++released;f.held=false;return GarmentSubmission::Accepted;};backend.abandon=[](OutfitDescriptor){return GarmentSubmission::Refused;};backend.start_recovery=[](){return false;};backend.recovery=[](){return LeafRecoveryState::Refused;};
    ClothingLeafController clothing(backend);check(clothing.begin(0x20000,401,402,300),"direct wardrobe item starts after ordinary male Clear");for(std::uint64_t now=300;now<5000&&clothing.active();now+=100)clothing.advance(now);
    check(clothing.verified()&&!clothing.held()&&acquired==1&&merged==1&&released==1&&!player.blocks_other_actions(),"male Wear resolves covered parts, protects all markers and releases caller once without locking idle menu");
    check(player.reset(5000),"Reset remains available after dressing through ordinary item controls");
    check(std::none_of(f.changes.begin(),f.changes.end(),[](const auto& change){return change.part.key==kJasonBodyDetailKey||change.part.key==0x76978833||change.part.state==0x6e40ccf6;}),"normal Reset never applies a resolved body state directly");
    f.finish();player.advance(5100);check(player.verified()&&same_parts(f.world.parts,original_player.parts)&&!player.blocks_other_actions()&&f.native_adds==0&&f.native_removes==0,"ordinary male Reset restores original outfit and exact pre-existing resolutions with no NPC/body mutation");
    f.world.ped.hi++;check(!player.clear(5200)&&!player.reset(5300),"later actor change cannot replace the verified original male baseline");f.world.ped.hi=generation;check(player.reset(5400)&&player.verified(),"original actual player baseline remains usable after refused actor drift");
    Fixture capture;auto remembered=capture.session(JasonWardrobeScope::ActualPlayer);check(remembered.remember()&&!remembered.blocks_other_actions()&&capture.submitted==0,"first direct item may capture male Reset baseline without clearing or changing clothes");
}
}
int main(){try{preserve_and_restore();cleanup_and_binding();refusal_and_missing_body();recovery_retry();measured_resolution_and_exact_reset();targeted_resolution_is_scoped();normal_player_clear_wear_reset();std::cout<<checks<<" scoped Jason wardrobe checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
