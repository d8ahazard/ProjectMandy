#include "../src/trainer/appearance_persistence.hpp"
#include "../src/appearance/appearance_intent.hpp"
#include <iostream>
#include <cstring>
#include <cstdlib>
using namespace mandy;
namespace policy=pm::appearance::intent;
unsigned checks=0;void check(bool value,const char* why){++checks;if(!value){std::cerr<<"FAIL "<<why<<'\n';std::exit(1);}}
CompositionSubject chosen(){CompositionSubject s;s.ped={0x60001,3};s.model=0x6b13b6b43f959856ull;s.persona=0xd058819f;s.process_token=123;s.selector=0xefe7506b;
 for(auto part:pm::appearance::mandy_identity::core){CompositionPart p{part.key,0x44e21c90,part.category,123,CompositionKind::Identity,true};p.requested_state=p.state;p.source_provenance=true;p.source_basis=CompositionSource::ActualActor;s.parts.push_back(p);}
 CompositionPart clothes{0x1234,0x45,0x1d4c528a,888,CompositionKind::Clothing,true};clothes.requested_state=0x44;clothes.source_provenance=true;clothes.source_basis=CompositionSource::ActualActor;clothes.source_extra=0x3f800001;s.parts.push_back(clothes);return s;}
struct Fake;Fake* active;
struct Fake {
 policy::Store store;CompositionSubject current=chosen(),saved=current,before=current;bool ready=true,apply=true,attached=true,qualification=true,capture_ok=true,observation_ready=true;int captures=0,prepares=0,releases=0,replaces=0,abandoned=0;std::uint64_t last_target=0;
 std::uint64_t expected_model{};
 bool provider_ready=true,provider_refused=false,provider_can_release=true,strict_needs_provider=false,evict_after_release=false;unsigned provider_begins{},provider_releases{},strict_without_provider{};
 struct Assets final:CompositionAssets {
    Fake& f;bool lease{};explicit Assets(Fake& owner):f(owner){}
    void resident(){for(auto& p:f.current.parts)p.registered=true;}
    CompositionAssetState begin(const CompositionPlan& plan,std::uint64_t)override{check(plan.appearance_intent&&plan.mandy_identity==!f.expected_model&&plan.replacement_model==f.expected_model,"intent provider selects the saved identity, never observed scene clothing");if(lease)return f.provider_ready?CompositionAssetState::Ready:CompositionAssetState::Refused;++f.provider_begins;lease=true;if(f.provider_refused)return CompositionAssetState::Refused;if(f.provider_ready){resident();return CompositionAssetState::Ready;}return CompositionAssetState::Pending;}
    CompositionAssetState poll(std::uint64_t)override{if(f.provider_refused)return CompositionAssetState::Refused;if(!f.provider_ready)return CompositionAssetState::Pending;resident();return CompositionAssetState::Ready;}
    bool release(std::uint64_t)override{if(!f.provider_can_release||(!f.provider_ready&&!f.provider_refused))return false;if(lease){++f.provider_releases;lease=false;if(f.evict_after_release)for(auto& p:f.current.parts){p.registered=false;p.owned_definition_observed=true;}}return true;}
    bool held()const override{return lease;}
 };
 std::shared_ptr<Assets> assets;
 Fake(){active=this;assets=std::make_shared<Assets>(*this);}
 static policy::Identity identity(){auto&s=active->current;return {0x20000+s.ped.hi*0x1000,s.model,77,0x60001,s.persona,s.selector};}
 static std::uint32_t cap(){return active->qualification?1:0;}
 static int capture(std::uint64_t,std::uint64_t,std::uint64_t expected,std::uint64_t* out){if(!active->capture_ok)return 4;std::vector<pm::appearance::ProvenanceRow> rows;for(auto&p:active->current.parts){auto r=composition_row(p);rows.push_back({r.key,r.state,r.selected_state,r.category,r.context,r.extra});}auto code=active->store.capture(identity(),rows,expected,false,*out);if(!code){++active->captures;active->saved=active->current;}return code;}
 static int original(std::uint64_t session,std::uint64_t rev,void*out,std::uint32_t cap,std::uint32_t*count){auto*p=active->store.find(session,rev);if(!p||cap<p->count)return 4;*count=p->count;std::memcpy(out,p->rows.data(),*count*24);return 0;}
 static int prepare(std::uint64_t ped,std::uint64_t,std::uint64_t,void*out){++active->prepares;active->last_target=ped;active->before=active->current;*static_cast<OutfitDescriptor*>(out)={0x888,0xff0f0002};return 0;}
 static std::uint32_t matches(std::uint64_t,std::uint64_t,std::uint64_t low,std::uint32_t){return low==0x888?1u:0u;}
 static int discard(std::uint64_t,std::uint64_t){return 0;}
 CompositionBackend engine(){CompositionBackend out;
 out.assets=assets;out.qualified=[this]{return qualification;};out.capture=[this]()->std::optional<CompositionSubject>{if(strict_needs_provider&&!assets->held()){++strict_without_provider;return {};}return current;};out.identity=[this]{auto s=current;s.parts.clear();return std::optional{s};};out.prepare=[](const CompositionPlan&){return CompositionPrepared{};};out.owned=[](OutfitDescriptor,const CompositionPlan&){return true;};out.ready=[this](OutfitDescriptor){return ready;};out.definitions=[](OutfitDescriptor,const CompositionPlan&){return true;};
 out.replace=[this](Entity entity,OutfitDescriptor d){check(entity.lo==current.ped.lo&&entity.hi==current.ped.hi,"actual current Entity16 passed to replacement");++replaces;if(apply){auto next=d.low==0xabc?before:saved;next.ped=current.ped;next.selector=current.selector;current=next;}return GarmentSubmission::Accepted;};
 out.release=[this](OutfitDescriptor){++releases;return GarmentSubmission::Accepted;};out.attached=[this](Entity,OutfitDescriptor){return attached;};out.abandon_attached=[this](OutfitDescriptor){++abandoned;return GarmentSubmission::Accepted;};out.restore_before=[](const CompositionPlan&){return CompositionPrepared{GarmentSubmission::Accepted,{0xabc,0xff0f0002}};};return out;}
 AppearancePersistence controller(){return {engine(),{cap,capture,original,prepare,matches,discard},[](Entity e){return 0x20000ull+e.hi*0x1000ull;},77,[this]()->std::optional<CompositionSubject>{return observation_ready?std::optional{current}:std::nullopt;}};}
 void story(){current.parts.back().key=0x9999;current.parts.back().state=0x67;current.ped.hi=4;current.selector=0x123;}
};
void run(AppearancePersistence& c,std::uint64_t first,std::uint64_t last,bool busy=false){for(auto n=first;n<=last;n+=500)c.advance(n,busy);}
void store_tests(){policy::Store store;auto c=chosen();std::vector<pm::appearance::ProvenanceRow>rows;for(auto p:c.parts){auto r=composition_row(p);rows.push_back({r.key,r.state,r.selected_state,r.category,r.context,r.extra});}
 auto i=policy::Identity{0x20000,c.model,77,0x60001,c.persona,c.selector};std::uint64_t rev=0;check(store.capture(i,rows,0,false,rev)==0&&rev,"explicit actual snapshot accepted");const auto old=rev;
 check(store.capture(i,rows,0,false,rev)==4&&store.find(77,old),"stale request cannot overwrite desired authority");check(store.capture(i,rows,old,true,rev)==5&&store.find(77,old),"held native reference prevents recapture");
 auto missing=rows;missing.erase(missing.begin());check(store.capture(i,missing,old,false,rev)==3&&store.find(77,old),"missing Mandy core refuses atomically");auto variant=rows;variant[0].state=variant[0].selected_state=0x123;check(store.capture(i,variant,old,false,rev)==0,"actual registered same-key core variant is not forced to default");
 auto next=i;next.ped+=0x1000;next.handle+=0x400000;check(policy::same_role(i,next),"new genuine actor generation can qualify same logical model/persona");next.model^=1;check(!policy::same_role(i,next),"unqualified custom base model cannot inherit another model's recipe");next=i;next.persona=0x072b3ff4;check(!policy::same_role(i,next),"story persona switch is never spoofed");
 check(!store.discard(77,rev,true)&&store.find(77,rev),"held desired authority cannot be discarded");check(store.discard(77,rev,false),"clean disable may discard readonly authority");}
void restore_and_order(){Fake f;auto c=f.controller();auto epoch=c.user_requested();check(c.selected(f.current,epoch,true,0)&&c.enabled(),"successful explicit Mandy selection automatically enables persistence");
 std::reverse(f.current.parts.begin(),f.current.parts.end());run(c,500,4000);check(f.prepares==0&&f.captures==1&&c.verified(),"harmless row order cannot trigger reapply or overwrite desired");f.story();run(c,4500,5500,true);check(!f.prepares,"travel/appearance jobs defer restoration");run(c,6000,11000);check(f.prepares==1&&f.replaces==1&&f.releases==1&&!c.held()&&c.verified(),"debounced drift restores chosen clothing with one clean owner");check(f.current.parts.back().key==0x1234&&f.captures==1,"story clothing is not adopted as desired");check(f.current.selector==0x123&&f.current.ped.hi==4,"current selector/genuine new target preserved, no actor spoof");}
void user_wins(){Fake f;auto c=f.controller();auto old=c.user_requested();c.selected(f.current,old,true,0);f.story();f.ready=false;run(c,500,1500);check(c.held()&&f.prepares==1&&!f.replaces,"old restore holds only a pre-enqueue lease");auto fresh=c.user_requested();check(!c.held()&&f.releases==1&&!f.replaces,"new user choice cancels and drains stale pre-enqueue work");
 check(!c.selected(f.current,old,true,1600)&&f.captures==1,"same-tick old completion cannot update newer user intent");f.current=chosen();f.current.parts.back().key=0x7777;f.ready=true;check(c.selected(f.current,fresh,false,1700),"new successful explicit clothes selection supersedes old intent");f.story();run(c,2200,8000);check(f.current.parts.back().key==0x7777&&c.verified(),"new clothes win after subsequent scene loss");}
void failure_scope(){Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);auto wanted=c.desired();f.story();f.capture_ok=false;e=c.user_requested();check(!c.selected(f.current,e,false,500)&&c.suspended()&&same_parts(c.desired().parts,wanted.parts),"failed explicit capture retains old data but cannot replay stale selection");run(c,1000,5000);check(!f.prepares,"suspended old intent does not undo a user selection");f.capture_ok=true;f.current=chosen();e=c.user_requested();c.selected(f.current,e,true,6000);f.current.persona=0x072b3ff4;run(c,6500,9500);check(!f.prepares&&c.stage()=="unsupported-context","other persona/scene clone is honestly unsupported");}
void replaced_while_held(){Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.story();f.apply=false;run(c,500,2000);check(f.replaces==1&&c.held(),"submitted unresolved transaction remains held");f.current.ped.hi=99;run(c,2500,9000);check(c.held()&&!f.releases&&!f.abandoned,"replaced actor has no blind release, redirect or fake acknowledgement");c.disable();run(c,9500,11000);check(c.held()&&!f.releases,"disable retains unresolved old-target ownership for honest recovery");}
void travel_gate(){Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.story();f.ready=false;run(c,500,1500);check(c.held(),"travel fixture begins with pending automatic owner");c.yield_to_travel(1600);check(!c.held()&&f.releases==1&&!f.replaces,"travel cannot relocate until pre-enqueue owner is drained");run(c,2000,5000,true);check(f.prepares==1,"no appearance enqueue while travel remains busy");}

void many_episodes(){Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);std::uint64_t now=500;
 for(unsigned episode=0;episode<5;++episode){f.story();f.current.ped.hi+=episode;run(c,now,now+5000);check(c.verified()&&!c.held(),"independent scene/teleport episode restores cleanly");run(c,now+5500,now+11500);now+=12000;}
 check(f.prepares==5&&f.releases==5,"five separate episodes do not exhaust lifetime persistence");}
void writer_storm(){Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);
 for(std::uint64_t now=500;now<59000;now+=500){if(!c.held())f.current.parts.back().key=0x9999;c.advance(now,false);}
 check(f.prepares<=3&&c.stage()=="attempt-limit","repeated story writer is limited to three attempts per retry window");check(f.captures==1,"a writer storm never becomes desired intent");}
void refused_request_resumes(){Fake f;auto c=f.controller();auto first=c.user_requested();c.user_result(first,true,0);c.selected(f.current,first,true,0);
 auto second=c.user_requested();c.user_result(second,false,1000);check(!c.suspended()&&c.enabled(),"refused click has explicit completion and does not silently stick persistence");
 check(c.selected(f.current,first,false,1500),"prior already-accepted completion may still commit after a newer request was refused");
 auto third=c.user_requested();c.user_result(third,true,2000);check(!c.selected(f.current,first,false,2100),"newer accepted action prevents stale completion capture");c.user_failed(third,2500);check(!c.suspended(),"asynchronous explicit failure completes suspension honestly");}
void cleanup_not_scheduling(){Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.story();run(c,500,2000);check(f.replaces==1&&c.held(),"busy cleanup fixture begins after enqueue");
 run(c,2500,5000,true);check(f.releases==1&&!c.held(),"menu/status/scheduling pause cannot invalidate ACK or caller release");}
void unavailable_observation(){Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.observation_ready=false;run(c,500,1500);check(c.stage()=="observation-unavailable"&&!c.verified()&&!c.held()&&f.captures==1&&!f.prepares,"null observation is not falsely labelled a persona/model switch or adopted as intent");f.observation_ready=true;run(c,2000,2500);check(c.verified()&&c.stage()=="watching","transient observer unavailability recovers without widening role guards");f.current.parts.clear();run(c,3000,3500);check(c.stage()=="observation-unavailable"&&!f.prepares,"empty primary-player selection is reported as unavailable without pretending a model switch");}
void owned_residency_and_provider(){
 Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);
 for(auto& part:f.current.parts){part.registered=false;part.owned_definition_observed=true;}
 run(c,500,1000);check(c.verified()&&!c.held()&&!f.prepares,"actual owned definition proves unchanged chosen selection without false registration");
 f.current.parts.back().key=0x9999;f.strict_needs_provider=true;f.provider_ready=false;run(c,1500,2500);
 check(c.provider_pending()&&c.held()&&f.provider_begins==1&&!f.prepares&&!f.strict_without_provider,"catalogue provider precedes every strict capture/prepare when metadata is absent");
 f.provider_ready=true;f.evict_after_release=true;run(c,3000,8000);
 check(c.verified()&&!c.held()&&f.prepares==1&&f.replaces==1&&f.releases==1&&f.provider_releases==1,"provider holds through strict recipe readiness/application/release then drains once");
 check(!f.current.parts[0].registered&&f.current.parts[0].owned_definition_observed&&c.verified(),"post-provider catalogue eviction cannot fake drift or keep job busy");
 auto fresh=c.user_requested();f.current.parts.back().key=0x7777;check(c.selected(f.current,fresh,false,8500)&&c.desired().parts.back().key==0x7777,"successful explicit choice can capture actual owned selection without relabelling absent metadata as registered");
}
void provider_priority_and_drift(){
 {Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.story();f.provider_ready=false;run(c,500,1500);check(c.provider_pending()&&!f.prepares,"pending source has no recipe owner");
 auto newer=c.user_requested();c.user_result(newer,false,1600);check(c.held(),"cancelled pending Task must drain before any other appearance/travel job");f.provider_ready=true;run(c,2000,2500,true);check(!c.held()&&f.provider_releases==1&&!f.prepares&&!f.replaces,"menu/user-priority pause does not block off-actor provider cleanup");}
 {Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.story();f.provider_ready=false;run(c,500,1500);f.current.ped.hi++;f.provider_ready=true;run(c,2000,2500);check(!c.held()&&f.provider_releases==1&&!f.prepares&&!f.replaces,"actor generation replacement during provider wait drains without retargeting");}
 {Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.story();f.provider_ready=false;run(c,500,1500);f.current.parts.back().context++;f.provider_ready=true;run(c,2000,2500);check(!c.held()&&f.provider_releases==1&&!f.prepares,"same selected keys/states cannot hide changed raw source context during provider wait");}
 {Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);f.story();f.provider_ready=false;run(c,500,1500);c.yield_to_travel(1600);f.provider_ready=true;run(c,2000,2500,true);check(!c.held()&&!f.prepares&&f.provider_releases==1,"queued travel waits for source Task/lease drain without a recipe enqueue");}
}

void styled_core(){
    auto profile=chosen();std::vector<CompositionRow> provider;
    for(auto& p:profile.parts)if(p.kind==CompositionKind::Identity)provider.push_back(composition_row(p));
    auto actor=provider;
    auto matches=[&](){return pm::appearance::replacement_identity::styled_core_matches(
        std::span<const CompositionRow>(actor),std::span<const CompositionRow>(provider),[](auto){return 1;});};
    auto hair=std::find_if(actor.begin(),actor.end(),[](const auto& row){return row.category==0x864b03ae;});
    check(hair!=actor.end(),"Mandy provider has hair");
    hair->key=12345;
    check(matches(),"chosen salon cut retains donor head and body");
    Fake f;auto controller=f.controller();
    controller.replacement_profile(0x95460bfdb3907738ull,0xd7c0cdffefe7506bull,profile.parts);
    auto worn=profile;
    for(auto& p:worn.parts)if(p.category==0x864b03ae)p.key=12345;
    check(!controller.matches_selected_core(worn)&&controller.matches_selected_core(worn,true),
          "salon preview does not authorize an unrelated wardrobe change");
    auto changed=actor;actor.push_back(*hair);
    check(!matches(),"duplicate hair refused");
    actor=changed;std::erase_if(actor,[](const auto& row){return row.category==0x378ad10c;});
    check(!matches(),"missing head cannot pass as a hair change");
}
void bed_loss(){
 for(int scenario=0;scenario<8;++scenario){
    Fake f;f.current.parts.back().category=0xd7c6badd;
    auto c=f.controller();auto e=c.user_requested();
    check(c.selected(f.current,e,true,0),"record outfit before bed");
    auto original=f.current;
    f.expected_model=scenario==4?123ull:0x95460bfdb3907738ull;
    c.replacement_profile(f.expected_model,0xefe7506b,original.parts);
    std::erase_if(f.current.parts,[&](const auto& p){
        return p.key==0xda41b1ae||p.key==0x9342c964||(scenario==1&&p.key==0x4ede6da6)||
            (scenario!=1&&p.category==0xd7c6badd);
    });
    if(scenario==2)++f.current.parts.front().state;
    if(scenario==3)++f.current.ped.hi;
    if(scenario==5)f.current.parts.front().key=0x1133;
    if(scenario==6)c.user_requested();
    int calls=0;bool seated=true;
    auto tick=[&](int t,bool busy=false){
        c.advance(t,busy,[&](const auto& subject){
            check(same_subject(f.current,subject)&&same_parts(f.current.parts,subject.parts),"repair uses observed rows");
            ++calls;return scenario!=7;
        },[&](Entity){return seated;});
    };
    tick(500,true);tick(1000);tick(1500);
    check(!calls,"busy and debouncing do not issue repairs");
    tick(2000);
    if(scenario>=2&&scenario<=6){check(!calls,"unrelated drift or user priority excludes narrow repair");continue;}
    check(calls==1&&!f.provider_begins&&!c.held(),"single external repair without a second provider");
    if(scenario==7){
        for(int t=2500;t<59000;t+=500)tick(t);
        check(calls==3&&c.stage()=="attempt-limit","refused repair obeys bounded retry policy");continue;
    }
    f.current=original;
    if(!scenario)f.current.parts.pop_back();
    for(int t=2500;t<14500;t+=500)tick(t);
    check(calls==1&&!f.prepares&&f.captures==1&&same_parts(c.desired().parts,original.parts),"preserve intent through seated recovery");
    if(!scenario){
        check(!c.verified()&&c.stage()=="bed-footwear","seated footwear is not an exact match");
        seated=false;tick(14500);tick(15000);tick(15500);
        check(f.provider_begins==1,"normal outfit reconciliation resumes after standing");
    }else check(c.verified(),"exact identity restored");
 }
}
void bed_face_timeout(){
 Fake f;auto c=f.controller();auto e=c.user_requested();
 check(c.selected(f.current,e,true,0),"Mandy selection recorded before bed interaction");
 auto original=f.current;
 std::erase_if(f.current.parts,[](const auto& part){
     return part.key==0xda41b1ae||part.key==0x9342c964||part.key==0x4ede6da6;
 });
 check(f.current.parts.size()+3==original.parts.size(),"bed fixture removes the three observed identity components");
 f.provider_ready=false;run(c,500,1500);
 check(c.held()&&!c.due(1599)&&c.due(1600),"owned provider runs at 100 ms");
 f.provider_can_release=false;c.timeout(6500);
 check(c.held()&&!c.verified(),"watchdog keeps the outstanding source until released");
 run(c,7000,8000);check(f.provider_begins==1&&!f.replaces,"no reentry while cleanup is pending");
 f.provider_can_release=true;f.provider_ready=true;run(c,8500,8500);
 check(!c.held()&&!c.suspended()&&c.stage()=="backoff","clean timeout preserves automatic repair");
 run(c,9000,13000);
 check(f.provider_begins==1,"cooldown starts on release");
 run(c,13500,18500);
 check(f.provider_begins==2&&f.replaces==1&&c.verified()&&!c.held(),"same player recovers after timeout without another click");
 check(same_parts(f.current.parts,original.parts)&&f.captures==1,"original clothes and Mandy core restored without learning the broken face");
}
void timeout_live_profile(){
 Fake f;auto c=f.controller();auto e=c.user_requested();
 check(c.selected(f.current,e,true,0),"initial Mandy capture");
 f.story();f.provider_ready=false;run(c,500,1500);
 check(c.held(),"recovery source lease held");
 c.replacement_profile(0x95460bfdb3907738ull,0xefe7506b,f.saved.parts);
 c.timeout(6500);
 check(!c.suspended(),"live Mandy profile with a nonzero model retains recovery");
}
void timeout_user_priority(){
 Fake f;auto c=f.controller();auto e=c.user_requested();c.selected(f.current,e,true,0);
 f.story();f.provider_ready=false;run(c,500,1500);f.provider_can_release=false;
 auto next=c.user_requested();c.user_result(next,true,1700);c.timeout(6500);
 f.provider_can_release=true;f.provider_ready=true;run(c,7000,17000);
 check(c.suspended()&&!c.held()&&f.provider_begins==1&&!f.replaces,"timeout cannot resume over a pending user selection");
}
int main(){styled_core();bed_loss();timeout_live_profile();bed_face_timeout();timeout_user_priority();owned_residency_and_provider();provider_priority_and_drift();store_tests();restore_and_order();user_wins();failure_scope();replaced_while_held();travel_gate();many_episodes();writer_storm();refused_request_resumes();cleanup_not_scheduling();unavailable_observation();std::cout<<checks<<" appearance persistence checks passed\n";}
