#include "../src/trainer/mandy_keep_clothes_watch.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
MandyWatchSample sample(){return {{{11,12},0x30000,0x6b13b6b43f959856ull,99,0xd058819f,0},true,true,MandyCoreObservation::Missing,100};}
MandyWatchDecision trigger(MandyKeepClothesWatch& watch,const MandyWatchSample& observed,std::uint64_t now){
    check(watch.poll(observed,now,false).action==MandyWatchAction::None,"first missing sample cannot submit an appearance");
    check(watch.poll(observed,now+500,false).action==MandyWatchAction::None,"loss requires a full stable second before starting");
    return watch.poll(observed,now+1000,false);
}
void qualification_and_debounce(){
    MandyKeepClothesWatch watch;auto actual=sample();
    check(!watch.enabled()&&!watch.pending()&&watch.poll(actual,0,false).action==MandyWatchAction::None,"watch is default off and cannot issue idle requests");
    auto bad=actual;bad.retained_route_qualified=false;check(!watch.arm(bad,0),"unqualified retained-clothes route cannot arm");
    bad=actual;bad.actual_qualified=false;check(!watch.arm(bad,0),"a UI toggle cannot replace actual target qualification");
    bad=actual;bad.subject.persona=0x03a885e6;check(!watch.arm(bad,0),"logical Mandy NPC is never substituted for the active Lucia target");
    bad=actual;bad.subject.model=0xfbf1dae41545b75dull;check(!watch.arm(bad,0),"male actor cannot use the Mandy female appearance policy");
    check(watch.arm(actual,0),"explicit qualified actual Lucia actor arms");
    check(watch.poll(actual,0,true).action==MandyWatchAction::None,"another pending job suppresses appearance requests");
    actual.core=MandyCoreObservation::Complete;
    for(auto now:{500ull,1000ull,1500ull})check(watch.poll(actual,now,false).action==MandyWatchAction::None,"healthy Mandy core never triggers periodic full-outfit application");
    actual.core=MandyCoreObservation::Missing;watch.poll(actual,2000,false);
    actual.appearance_revision++;check(watch.poll(actual,2500,false).action==MandyWatchAction::None,"new scene clothes restart appearance stability debounce");
    check(watch.poll(actual,3000,false).action==MandyWatchAction::None,"changing clothes cannot reuse an earlier stable recipe");
    const auto action=watch.poll(actual,3500,false);
    check(action.action==MandyWatchAction::StartFreshRetainedClothes&&action.subject.selector==actual.subject.selector&&watch.pending(),"only the current stable actual subject is passed to a new fresh-capture transaction");
    check(watch.poll(actual,4000,false).action==MandyWatchAction::None,"one pending attempt cannot submit a duplicate");
    check(!watch.completed(action.attempt,true,false,4100)&&watch.pending(),"selected states alone cannot discard unresolved native ownership");
    check(!watch.completed(action.attempt+1,true,true,4100)&&watch.pending(),"a stale or foreign completion cannot release the active attempt");
    check(watch.completed(action.attempt,true,true,4200)&&!watch.pending(),"independent clean-resource confirmation terminates the attempt");
}
void cancellation_and_drift(){
    auto actual=sample();MandyKeepClothesWatch watch;check(watch.arm(actual,0),"cancel fixture arms");auto action=trigger(watch,actual,0);
    watch.disable(1100);check(watch.pending()&&!watch.enabled(),"disabling never forgets an outstanding native transaction");
    const auto cancel=watch.poll(actual,1100,false);check(cancel.action==MandyWatchAction::CancelPending&&cancel.attempt==action.attempt,"disable emits one cancellation for the exact outstanding attempt");
    check(watch.poll(actual,1600,false).action==MandyWatchAction::None&&!watch.arm(actual,1700),"pending drain cannot repeat cancellation or rearm another operation");
    check(watch.completed(action.attempt,false,true,1800)&&!watch.pending()&&!watch.enabled(),"disabled controller becomes idle only after confirmed cleanup");
    for(unsigned field=0;field<6;++field){
        MandyKeepClothesWatch changed;check(changed.arm(actual,0),"drift fixture arms");action=trigger(changed,actual,0);auto drift=actual;
        if(field==0)drift.subject.entity.hi++;if(field==1)drift.subject.ped_pointer++;if(field==2)drift.subject.process_token++;
        if(field==3)drift.subject.model=0x95460bfdb3907738ull;if(field==4)drift.subject.persona=0x072b3ff4;if(field==5)drift.retained_route_qualified=false;
        check(changed.poll(drift,1500,false).action==MandyWatchAction::CancelPending&&changed.pending()&&!changed.enabled(),"actual actor generation pointer process model persona or qualification drift cancels without target redirection");
        check(changed.completed(action.attempt,false,true,1600)&&!changed.enabled(),"drift requires explicit fresh rearm after cleanup");
    }
    MandyKeepClothesWatch selector;check(selector.arm(actual,0),"selector fixture arms");action=trigger(selector,actual,0);auto new_scene=actual;new_scene.subject.selector=123;
    check(selector.poll(new_scene,1500,false).action==MandyWatchAction::CancelPending&&selector.enabled(),"scene selector drift cancels the bound request but does not invent an actor change");
    check(selector.completed(action.attempt,false,true,1600),"scene drift is cleaned before any new plan");
    action=trigger(selector,new_scene,6600);check(action.action==MandyWatchAction::StartFreshRetainedClothes&&action.subject.selector==123,"new stable scene is captured as a fresh attempt with its current selector");
}
void bounded_retries(){
    auto actual=sample();MandyKeepClothesWatch watch;check(watch.arm(actual,0),"retry fixture arms");
    auto action=trigger(watch,actual,0);check(action.action==MandyWatchAction::StartFreshRetainedClothes,"first bounded attempt starts");
    check(watch.completed(action.attempt,false,true,1100),"refused start can finish cleanly without pretending success");
    check(watch.poll(actual,1600,false).action==MandyWatchAction::None&&watch.poll(actual,2100,false).action==MandyWatchAction::None&&watch.poll(actual,2600,false).action==MandyWatchAction::None,"stable missing core cannot bypass retry backoff");
    action=watch.poll(actual,6100,false);check(action.action==MandyWatchAction::StartFreshRetainedClothes&&watch.attempts()==2,"second attempt begins only after five-second backoff");
    watch.completed(action.attempt,false,true,6200);watch.poll(actual,6700,false);watch.poll(actual,7200,false);
    action=watch.poll(actual,16200,false);check(action.action==MandyWatchAction::StartFreshRetainedClothes&&watch.attempts()==3,"third attempt obeys ten-second backoff");
    watch.completed(action.attempt,true,true,16300);watch.poll(actual,16800,false);watch.poll(actual,17300,false);
    check(watch.poll(actual,40000,false).action==MandyWatchAction::None&&watch.stage()=="exhausted"&&watch.attempts()==3,"even repeated successful-looking replacements cannot cause unlimited scene fights");
    check(watch.arm(actual,41000)&&watch.attempts()==0,"only an explicit qualified rearm renews the retry budget");
    auto drift=actual;drift.subject.entity.lo++;check(watch.poll(drift,41000,false).action==MandyWatchAction::None&&!watch.enabled(),"idle actor generation changes do not silently redirect the retained-clothes watcher");
}
}
int main(){try{qualification_and_debounce();cancellation_and_drift();bounded_retries();std::cout<<checks<<" retained-clothes watcher checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
