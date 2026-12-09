#include "../src/trainer/wardrobe_flow.hpp"
#include "../src/trainer/native_subject_profile.hpp"
#include "../src/trainer/wardrobe_ownership.hpp"
#include <iostream>
#include <stdexcept>

namespace {
int checks{};void check(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
using namespace mandy;
const WardrobeFlowPart identity{1,11,100},shirt{2,22,200},shoes{3,33,300},native_part{4,44,400},other_shirt{5,55,200};
bool contains(const std::vector<WardrobeFlowPart>& parts,WardrobeFlowPart part){return std::any_of(parts.begin(),parts.end(),[&](const auto& value){return value.key==part.key&&value.state==part.state&&value.category==part.category;});}
struct Fixture {
    WardrobeFlowSnapshot world;WardrobeFlowJobResult result;std::vector<WardrobeFlowPhase> phases;std::vector<std::vector<WardrobeFlowChange>> plans;
    WardrobeFlowPhase phase{};std::vector<WardrobeFlowChange> changes;bool masked{},refuse{},corrupt_identity{},begin_throws{},cancelled{};unsigned captures{},cancel_calls{};
    Fixture(){world.supported=true;world.subject={{101,102},103,104,NativeBodyType::Female,"synthetic-qualified-female"};world.selector=9;world.identity={identity};world.clothing={shirt,shoes};world.required_parts={native_part};}
    WardrobeFlowBackend backend(){return {
        [this](){++captures;auto snapshot=world;if(masked&&!snapshot.clothing.empty())snapshot.native_parts.clear();return snapshot;},
        [this](const WardrobeFlowSubject& subject,WardrobeFlowPhase requested,const std::vector<WardrobeFlowChange>& requested_changes){check(subject.entity.lo==world.subject.entity.lo&&subject.model==world.subject.model,"phase remains bound to actual subject");if(refuse)return WardrobeFlowStart{false,"fixture refusal"};phase=requested;changes=requested_changes;phases.push_back(phase);plans.push_back(changes);result={};if(begin_throws)throw std::runtime_error("uncertain start");return WardrobeFlowStart{true,"fixture phase queued"};},
        [this](){return result;},[this](){++cancel_calls;cancelled=true;}
    };}
    void finish(bool success=true,bool resources=true,bool mutate=true){
        if(mutate)for(const auto& change:changes){auto& parts=(phase==WardrobeFlowPhase::EnableNativeParts||phase==WardrobeFlowPhase::RemoveAddedParts)?world.native_parts:world.clothing;
            parts.erase(std::remove_if(parts.begin(),parts.end(),[&](const auto& value){return value.key==change.part.key||(change.kind==WardrobeFlowChangeKind::Merge&&value.category==change.part.category);}),parts.end());
            if(change.kind==WardrobeFlowChangeKind::Merge)parts.push_back(change.part);
        }
        if(corrupt_identity)world.identity.clear();result={success?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,resources,"fixture terminal"};
    }
};
void clear_reset_test(){
    Fixture fixture;WardrobeFlow flow(fixture.backend());check(flow.clear(0)&&flow.active()&&fixture.phases[0]==WardrobeFlowPhase::ClearClothing,"Clear captures then clears clothing before native parts");
    fixture.finish();flow.advance(100);check(flow.active()&&fixture.phases.back()==WardrobeFlowPhase::EnableNativeParts&&!flow.verified(),"native-part phase starts only after actual clothing clear");
    fixture.finish();flow.advance(200);check(!flow.active()&&flow.verified()&&flow.stage()=="cleared"&&fixture.world.clothing.empty()&&flow.addon_parts()==1,"Clear completion waits for native selection and records addon ownership");
    fixture.world.clothing={other_shirt};check(flow.reset(300)&&fixture.phases.back()==WardrobeFlowPhase::ClearClothing,"Reset uncovers added native parts before removing them");
    fixture.finish();flow.advance(400);check(fixture.phases.back()==WardrobeFlowPhase::RemoveAddedParts,"Reset removes only addon-owned native parts while unmasked");
    fixture.finish();flow.advance(500);check(fixture.phases.back()==WardrobeFlowPhase::RestoreClothing,"captured outfit is restored after native cleanup");
    fixture.finish();flow.advance(600);check(flow.verified()&&!flow.active()&&flow.addon_parts()==0&&contains(fixture.world.clothing,shirt)&&contains(fixture.world.clothing,shoes)&&fixture.world.native_parts.empty(),"Reset restores captured known clothes and removes only added part");
}
void masked_and_preexisting_tests(){
    Fixture masked;masked.masked=true;WardrobeFlow flow(masked.backend());check(flow.clear(0),"masked fixture Clear starts");masked.finish();flow.advance(100);check(masked.phases.back()==WardrobeFlowPhase::EnableNativeParts,"body is enabled only after clothes no longer mask its readback");masked.finish();flow.advance(200);check(flow.verified(),"masked fixture confirms native part after clothing clear");
    masked.world.clothing={other_shirt};flow.reset(300);masked.finish();flow.advance(400);masked.finish();flow.advance(500);masked.finish();flow.advance(600);check(flow.verified()&&masked.world.native_parts.empty(),"Reset never mistakes masked readback0 for actual addon-part removal");
    Fixture existing;existing.masked=true;existing.world.native_parts={native_part};WardrobeFlow preserve(existing.backend());preserve.clear(0);existing.finish();preserve.advance(100);
    check(preserve.verified()&&preserve.addon_parts()==0&&existing.phases.size()==1,"part revealed naturally after clothes removal was pre-existing, not addon-added");preserve.reset(200);existing.finish();preserve.advance(300);
    check(preserve.verified()&&contains(existing.world.native_parts,native_part)&&existing.phases.back()==WardrobeFlowPhase::RestoreClothing,"pre-existing masked native part survives Reset");
}
void empty_and_repeated_clear_tests(){
    Fixture empty;empty.world.clothing.clear();WardrobeFlow flow(empty.backend());check(flow.clear(0)&&empty.phases.back()==WardrobeFlowPhase::EnableNativeParts,"zero clothing baseline is valid with protected identity");empty.finish();flow.advance(100);check(flow.verified()&&flow.baseline().clothing.empty(),"empty outfit is captured honestly");flow.reset(200);empty.finish();flow.advance(300);check(flow.verified()&&empty.world.clothing.empty()&&empty.world.native_parts.empty(),"empty baseline Reset removes only addon part");
    Fixture repeat;WardrobeFlow again(repeat.backend());again.clear(0);repeat.finish();again.advance(100);repeat.finish();again.advance(200);repeat.world.clothing={other_shirt};check(again.clear(300),"second Clear captures current outfit");repeat.finish();again.advance(400);
    check(again.verified()&&again.addon_parts()==1&&again.baseline().clothing.size()==1,"second Clear retains addon ownership instead of relabeling it pre-existing");again.reset(500);repeat.finish();again.advance(600);repeat.finish();again.advance(700);check(again.verified()&&contains(repeat.world.clothing,other_shirt)&&repeat.world.native_parts.empty(),"second baseline restores latest outfit and still removes addon-owned part");
}
void cleanup_failure_and_subject_tests(){
    Fixture fixture;WardrobeFlow flow(fixture.backend());flow.clear(0);fixture.finish(true,false);flow.advance(100);check(flow.active()&&fixture.phases.size()==1&&!flow.verified(),"terminal readback is not completion until backend resources are released");fixture.result.resources_released=true;flow.advance(200);check(fixture.phases.size()==2,"next phase waits for cleanup");flow.cancel();fixture.finish();flow.advance(300);check(!flow.active()&&!flow.verified()&&flow.addon_parts()==1&&fixture.cancel_calls==1,"cancel waits for cleanup and retains ownership of actual added parts");
    check(flow.reset(400),"Reset remains available after partial/canceled workflow");fixture.finish();flow.advance(500);fixture.finish();flow.advance(600);check(flow.verified(),"captured baseline supports recovery after partial workflow");
    Fixture unsupported;unsupported.world.supported=false;unsupported.world.subject.body=NativeBodyType::Male;unsupported.world.reason="Actual male recipe is not qualified";WardrobeFlow blocked(unsupported.backend());check(!blocked.clear(0)&&unsupported.phases.empty(),"male metadata cannot bypass missing actual native qualification");
    Fixture wrong;WardrobeFlow bound(wrong.backend());bound.clear(0);wrong.finish();bound.advance(100);wrong.finish();bound.advance(200);wrong.world.subject.entity.lo=999;check(!bound.reset(300)&&!bound.active(),"Reset cannot edit a different actual subject");
}
void retained_ownership_after_scene_reset_test(){
    Fixture fixture;WardrobeFlow flow(fixture.backend());check(flow.clear(0),"scene-reset ownership fixture captures original outfit");
    fixture.finish();flow.advance(100);fixture.finish();flow.advance(200);
    check(flow.verified()&&flow.addon_parts()==1,"addon part is owned after completed Clear");
    const auto operations=fixture.phases.size();fixture.world.identity={{91,92,100}};fixture.world.clothing={other_shirt};
    const WardrobeOwnershipSummary after_leaf{flow.addon_parts(),0,0,flow.has_baseline(),false,false};
    check(after_leaf.claims()==1&&after_leaf.captured(),"a later leaf job with no ownership cannot hide retained targeted ownership");
    check(!flow.reset(300)&&!flow.active()&&fixture.phases.size()==operations,"scene identity replacement refuses Reset before issuing any mutation");
    check(!flow.verified()&&flow.stage()=="reset-refused","latest refused Reset cannot display stale successful Clear verification");
    const bool accepted=flow.reset(400);check(!accepted&&!flow.active(),"request acceptance uses only the new result or actual pending work, never stale verified state");
    check(flow.addon_parts()==1&&flow.has_baseline(),"refused Reset retains original addon ownership and captured baseline");
    check(!flow.remember()&&flow.addon_parts()==1,"metadata refresh cannot relabel addon ownership as a pre-existing part");
    check(WardrobeOwnershipSummary{1,2,3,true,false,true}.claims()==6,"per-controller claims are explicit, independent of selected runtime job");
    fixture.world.identity={identity};check(flow.reset(500)&&flow.active(),"restoring the matching actual identity permits guarded Reset using the retained baseline");
    fixture.finish();flow.advance(600);fixture.finish();flow.advance(700);fixture.finish();flow.advance(800);
    check(flow.verified()&&flow.stage()=="reset"&&flow.addon_parts()==0&&contains(fixture.world.clothing,shirt)&&contains(fixture.world.clothing,shoes)&&fixture.world.native_parts.empty(),"successful later Reset cleans only the original addon part and restores the original clothes");
}
void generic_male_and_validation_tests(){
    Fixture male;male.world.subject.body=NativeBodyType::Male;male.world.subject.profile="synthetic-qualified-male";male.world.subject.model=210;male.world.subject.persona=211;male.world.required_parts={{9,339,900}};male.world.native_parts=male.world.required_parts;WardrobeFlow flow(male.backend());flow.clear(0);male.finish();flow.advance(100);check(flow.verified()&&flow.addon_parts()==0&&male.phases.size()==1,"qualified generic male uses its actual existing non44 native state");flow.reset(200);male.finish();flow.advance(300);check(flow.verified()&&male.world.native_parts[0].state==339,"generic male Reset preserves pre-existing model-specific part");
    Fixture overlap;overlap.world.clothing.push_back(identity);WardrobeFlow invalid(overlap.backend());check(!invalid.clear(0)&&overlap.phases.empty(),"identity cannot be misclassified as clothing");
    Fixture unknown;unknown.world.native_parts={{native_part.key,999,native_part.category}};WardrobeFlow variant(unknown.backend());check(!variant.clear(0)&&unknown.phases.empty(),"unknown body variant is not replaced by a guessed recipe");
    Fixture uncertain;uncertain.begin_throws=true;WardrobeFlow held(uncertain.backend());check(held.clear(0)&&held.active()&&uncertain.cancel_calls==1,"uncertain start retains active ownership and requests cancellation once");uncertain.finish(false,true,false);held.advance(100);check(!held.active()&&!held.verified()&&uncertain.phases.size()==1,"uncertain phase is never reexecuted");
    const auto female=female_body_detail_profile(0x6b13b6b43f959856ull,true);check(female.qualified&&female.provider_model==0x6b13b6b43f959856ull&&female.provider_selector==0x2f6863dd&&female.provider_model_name==0xe472b687&&female.protected_parts.size()==SelectivePreview::kIdentityKits.size(),"female body detail retains Mandy identity while using its actual Lucia source provider");
    const auto male_profile=jason_subject_profile(true);check(male_profile.persona==0x072b3ff4&&male_profile.model==0xfbf1dae41545b75dull&&male_profile.provider_selector==0x2f6863dd&&male_profile.provider_model_name==0xae2449ef&&male_profile.protected_parts.size()==3,"Jason profile binds actual model, default provider and primary male markers");
    check(std::any_of(male_profile.allowed_changes.begin(),male_profile.allowed_changes.end(),[](const auto& part){return part.key==0x7d49e472&&part.state==0x339ebdba;}),"Jason native part uses its exact default state, not generic44");
}
CompositionSubject physical_jason(){
    CompositionSubject subject;subject.ped={44,55};subject.persona=0xd058819f;subject.selector=0;subject.model=0xfbf1dae41545b75dull;subject.process_token=77;
    subject.parts={{0x1ffa54dc,0x44e21c90,0x378ad10c,0,CompositionKind::Identity,true},
        {0xb9bab173,0x44e21c90,0x3817131d,0,CompositionKind::Identity,true},
        {0x25789079,0x44e21c90,0x44925bfd,0,CompositionKind::Identity,true},
        {101,102,103,0,CompositionKind::Unknown,true},{201,202,203,0,CompositionKind::Clothing,true},
        {kJasonBodyDetailKey,kJasonBodyDetailState,kJasonBodyDetailCategory,0,CompositionKind::BodyDetail,true}};
    return subject;
}
void physical_male_profile_tests(){
    auto subject=physical_jason();PhysicalJasonBodyLane lane;
    check(!lane.capture(false,true,&subject),"physical male lane is default off even for actual male markers");
    check(!lane.capture(true,false,&subject),"physical male lane requires fresh native/process qualification");
    auto profile=lane.capture(true,true,&subject);
    check(profile&&profile->persona==subject.persona&&profile->model==subject.model&&profile->protected_parts.size()==4,"physical male retains observed Lucia persona and every nonclothing/unknown core");
    check(profile->allowed_changes.size()==1&&profile->allowed_changes[0].key==kJasonBodyDetailKey&&profile->allowed_changes[0].state==kJasonBodyDetailState&&std::none_of(profile->protected_parts.begin(),profile->protected_parts.end(),[](const auto& p){return p.key==kJasonBodyDetailKey;}),"only exact male native part is mutable; it is not relabelled as protected or clothing");
    check(body_subject_kind(subject.persona,subject.model)==BodySubjectKind::Unsupported,"opt-in helper does not broaden canonical body classifier");
    auto clothing_changed=subject;clothing_changed.parts.erase(clothing_changed.parts.begin()+4);check(lane.capture(true,true,&clothing_changed).has_value(),"actual clothing changes do not invalidate physical subject binding");
    auto added=subject;added.parts.push_back({301,302,303,0,CompositionKind::Unknown,true});const auto expanded=lane.capture(true,true,&added);check(expanded&&expanded->protected_parts.size()==5,"newly selected unknown core remains protected by fresh profile");
    auto absent_body=subject;absent_body.parts.pop_back();check(lane.capture(true,true,&absent_body).has_value(),"addon body add/remove is allowed without losing captured core binding");
    const auto refuses=[&](CompositionSubject invalid,const char* message){PhysicalJasonBodyLane fresh;check(!fresh.capture(true,true,&invalid),message);};
    auto wrong=subject;wrong.model=0x6b13b6b43f959856ull;refuses(wrong,"female model cannot qualify physical Jason lane");
    wrong=subject;wrong.parts[0]={0x144e6ee3,0x44e21c90,0x378ad10c,0,CompositionKind::Identity,true};refuses(wrong,"model-only Jason with female head refuses");
    wrong=subject;wrong.parts.erase(wrong.parts.begin()+1);refuses(wrong,"missing male torso marker refuses");
    wrong=subject;wrong.parts[2].state=0x123;refuses(wrong,"wrong male marker state refuses");
    wrong=subject;wrong.parts[2].kind=CompositionKind::Clothing;refuses(wrong,"male marker misclassified as clothing refuses");
    wrong=subject;wrong.parts[2].registered=false;refuses(wrong,"unregistered current marker refuses");
    wrong=subject;wrong.persona=123;refuses(wrong,"unknown observed persona refuses without inventing Jason identity");
    wrong=subject;wrong.process_token=0;refuses(wrong,"absent process binding refuses");
    wrong=subject;wrong.parts.back().state=0x6e40ccf6;{PhysicalJasonBodyLane preexisting;check(preexisting.capture(true,true,&wrong).has_value(),"actual registered pre-existing native variant is preserved without requesting it");}
    wrong=subject;wrong.parts.back().category=123;refuses(wrong,"wrong native body category refuses");
    wrong=subject;wrong.parts.push_back(wrong.parts[0]);refuses(wrong,"duplicate selected metadata refuses");
    const auto drifts=[&](CompositionSubject changed,const char* message){PhysicalJasonBodyLane bound;check(bound.capture(true,true,&subject).has_value(),"drift fixture binds actual physical subject");check(!bound.capture(true,true,&changed),message);check(!bound.capture(true,true,&subject),"invalidated physical subject requires explicit toggle cycle");bound.capture(false,false,nullptr);check(bound.capture(true,true,&subject).has_value(),"toggle off clears old binding before a newly qualified session");};
    wrong=subject;wrong.selector=999;drifts(wrong,"logical selector drift refuses");
    wrong=subject;wrong.persona=0x072b3ff4;drifts(wrong,"even known logical persona transition refuses old binding");
    wrong=subject;wrong.ped.lo++;drifts(wrong,"actual player handle drift refuses");
    wrong=subject;wrong.process_token++;drifts(wrong,"process creation drift refuses");
    wrong=subject;wrong.parts[3].state++;drifts(wrong,"unknown protected core drift refuses");
}
}
int main(){try{clear_reset_test();masked_and_preexisting_tests();empty_and_repeated_clear_tests();cleanup_failure_and_subject_tests();retained_ownership_after_scene_reset_test();generic_male_and_validation_tests();physical_male_profile_tests();std::cout<<checks<<" wardrobe workflow checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
