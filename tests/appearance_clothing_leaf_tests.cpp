// Original synthetic native-policy/controller tests. No title data or calls.
#include "../src/appearance/clothing_leaf.hpp"
#include "../src/trainer/clothing_leaf_controller.hpp"
#include <iostream>
#include <stdexcept>
namespace l=pm::appearance::leaf;using namespace mandy;
namespace {unsigned checks=0;void check(bool good,const char* why){++checks;if(!good)throw std::runtime_error(why);}
std::uint64_t low(l::Descriptor d){return static_cast<std::uint64_t>(d.state)<<32|d.key;}
struct Fake {
    l::Subject current{},reserved{};bool qualified=true,exclusive=false,recovery_pending=false,ack=false,filter_identity=false,fault_acquire=false,fault_dispose=false;
    unsigned acquires=0,merges=0,disposals=0,reservations=0,finishes=0;int acquire_result=0;l::Definition definition=l::Definition::Exact;
    const std::array<l::Part,7> registry{{{10,1,100,1},{20,1,200,3},{30,1,300,2},{40,2,400,2},{50,3,300,2},{60,1,999,0},{30,2,300,2}}};
    Fake(){current.ped=0x20000;current.model=0x30000;current.handle=0x60000;current.persona=7;current.selector=8;current.owners=5;current.count=3;current.parts[0]=registry[0];current.parts[1]=registry[1];current.parts[2]=registry[2];sources();}
    void sources(){current.source_count=current.count;for(std::uint32_t i=0;i<current.count;++i){const auto& p=current.parts[i];current.sources[i]={p.key,p.state,p.state,p.category,p.kind==2?0u:777u,0};}}
    l::Backend backend(){return {
        [this](){return qualified;},[this](auto key,auto state,l::Part& out){for(auto p:registry)if(p.key==key&&p.state==state){out=p;return true;}return false;},
        [this](auto ped,bool,l::Subject& out){if(ped!=current.ped)return false;out=current;return true;},
        [this](const l::Subject& before){if(exclusive)return std::uint64_t{0};exclusive=true;reserved=before;++reservations;return std::uint64_t{99};},
        [this](auto token,l::Finish kind){if(token!=99||!exclusive)return 5;++finishes;if(kind==l::Finish::Recovery)recovery_pending=true;else exclusive=false;return 0;},
        [this](l::Descriptor d){++acquires;if(fault_acquire)throw std::runtime_error("unknown acquire");check(d.flags==0xff0f0401,"normal leaf descriptor requests measured F stage");return l::Acquisition{acquire_result,acquire_result?0u:0x50000u};},
        [this](auto,auto,l::Part){return definition;},
        [this](auto ped,l::Descriptor d){++merges;if(ped!=current.ped)return 4;l::Part target{};for(auto p:registry)if(p.key==d.key&&p.state==d.state)target=p;
            std::array<l::Part,128> parts{};std::uint32_t count=0;bool replaced=false;
            for(std::uint32_t i=0;i<current.count;++i){const auto p=current.parts[i];if(p.kind==2&&p.category==target.category){replaced=true;continue;}if(filter_identity&&p.kind==1)continue;parts[count++]=p;}
            parts[count++]=target;current.parts=parts;current.count=count;if(!replaced)++current.owners;sources();return 0;},
        [this](auto,auto,auto){return ack?1u:0u;},[this](auto){++disposals;return fault_dispose?6:0;}
    };}
};
GarmentSubmission convert(int code){return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;}
ClothingLeafBackend controller_backend(Fake& f,l::Bridge& b){return {
    [&](){return b.capable();},[&](auto ped,auto key,auto state){l::Descriptor d{};const auto result=b.prepare(ped,key,state,d);return ClothingLeafPreparation{result==8?GarmentSubmission::Accepted:convert(result),{low(d),d.flags},result==8};},
    [&](OutfitDescriptor d){return b.owned(d.low,d.high);},[&](OutfitDescriptor d){return static_cast<std::uint32_t>(b.definitions(d.low,d.high));},
    [&](auto ped,OutfitDescriptor d){return convert(b.merge(ped,d.low,d.high));},[&](OutfitDescriptor d){return b.verified(d.low,d.high);},
    [&](OutfitDescriptor d){return b.attached(d.low,d.high);},[&](OutfitDescriptor d){return convert(b.release(d.low,d.high));},
    [&](OutfitDescriptor d){return convert(b.abandon(d.low,d.high));},[&](){return f.recovery_pending;},[&](){if(!f.recovery_pending)return LeafRecoveryState::Refused;f.current=f.reserved;f.exclusive=f.recovery_pending=false;return LeafRecoveryState::Restored;}
};}
void pump(ClothingLeafController& c,std::uint64_t start=0){for(auto now=start;now<start+7000&&c.active();now+=100)c.advance(now);}
void bridge_tests(){
    Fake f;l::Bridge b(f.backend());l::Descriptor d{};
    check(b.prepare(f.current.ped,10,1,d)==3&&f.acquires==0,"identity targets never receive dynamic clothing permission");
    check(b.prepare(f.current.ped,20,1,d)==3&&b.prepare(f.current.ped,60,1,d)==3,"body detail and unknown categories stay protected");
    check(b.prepare(f.current.ped,40,999,d)==3,"unknown state refuses without acquiring an engine resource");
    f.current.owners=24;check(b.prepare(f.current.ped,40,2,d)==9&&f.acquires==0,"known actor-owner bound is enforced before native acquisition");f.current.owners=5;
    check(b.prepare(f.current.ped,30,1,d)==8&&!b.busy()&&f.acquires==0,"already selected item acquires no owner or lease");
    check(b.prepare(f.current.ped,40,2,d)==0&&b.busy()&&f.exclusive,"a new positive category absent from all templates can reserve a normal leaf transaction");
    check(b.prepare(f.current.ped,50,3,d)==5,"exclusive native transaction cannot overlap another prepare");
    const auto descriptor=l::Descriptor{40,2,0xff0f0401};f.definition=l::Definition::Empty;
    check(b.definitions(low(descriptor),descriptor.flags)==l::Definition::Empty&&b.merge(f.current.ped,low(descriptor),descriptor.flags)==5,"conditional empty request is distinguished and never merged");
    check(b.release(low(descriptor),descriptor.flags)==0&&f.disposals==1&&!f.exclusive&&!b.busy(),"unapplied empty request releases exactly once and unblocks menu");
    f.definition=l::Definition::Exact;check(b.prepare(f.current.ped,40,2,d)==0,"fresh leaf prepares after empty cleanup");
    f.current.model^=1;check(b.merge(f.current.ped,low(d),d.flags)==4,"subject model change refuses enqueue");f.current.model^=1;
    check(b.merge(f.current.ped,low(d),d.flags)==0&&f.merges==1&&b.verified(low(d),d.flags)==1,"one F-ready exact definition merges while preserving all identity/body states");
    check(b.release(low(d),d.flags)==0&&b.verified(low(d),d.flags)==1&&!b.busy(),"target/protected readback remains available for checks after caller release");
    Fake unrelated;l::Bridge keep(unrelated.backend());check(keep.prepare(unrelated.current.ped,40,2,d)==0,"unrelated-clothing fixture prepared");keep.merge(unrelated.current.ped,low(d),d.flags);
    const auto retained=unrelated.current;unrelated.current.parts[2]={50,3,300,2};
    check(keep.verified(low(d),d.flags)==0&&keep.release(low(d),d.flags)==5,"a different garment replacing an unrelated one is not accepted or released");
    unrelated.current=retained;check(keep.verified(low(d),d.flags)==1,"unchanged unrelated categories permit exact target confirmation");
    unrelated.current.parts[2]={30,2,300,2};check(keep.verified(low(d),d.flags)==1,"the title re-stating an unrelated garment it keeps is accepted");
    unrelated.current=retained;unrelated.current.parts[2]=unrelated.current.parts[--unrelated.current.count];
    check(keep.verified(low(d),d.flags)==1,"the title removing a conflicting unrelated garment is accepted");
    unrelated.current.parts[unrelated.current.count++]={50,3,300,2};
    check(keep.verified(low(d),d.flags)==0,"an unexpected extra garment outside the selected category is not silently accepted");
    unrelated.current=retained;check(keep.release(low(d),d.flags)==0,"restored unrelated clothes permit the original single cleanup");
    Fake filtered;l::Bridge q(filtered.backend());check(q.prepare(filtered.current.ped,40,2,d)==0,"filtered fixture prepared");filtered.filter_identity=true;q.merge(filtered.current.ped,low(d),d.flags);
    check(q.verified(low(d),d.flags)==0&&q.release(low(d),d.flags)==5,"visible target alone cannot qualify if protected identity disappeared");
    check(q.abandon(low(d),d.flags)==5&&filtered.disposals==0,"failed readback cannot release without independent actor acknowledgment");filtered.ack=true;
    check(q.abandon(low(d),d.flags)==0&&filtered.recovery_pending&&!q.busy()&&filtered.disposals==1,"ACK permits exact-once caller cleanup and promotes original recovery authority");
    Fake fault;l::Bridge x(fault.backend());x.prepare(fault.current.ped,40,2,d);fault.fault_dispose=true;check(x.release(low(d),d.flags)==6,"uncertain reference decrement latches ownership");
    const auto calls=fault.disposals;check(x.release(low(d),d.flags)==3&&fault.disposals==calls&&x.busy(),"uncertain decrement cannot be repeated or silently erased");
}
void batch_tests(){
    Fake f;auto backend=f.backend();unsigned batches=0,singles=0;const auto single=backend.metadata;
    backend.metadata=[&](auto key,auto state,l::Part& out){++singles;return single(key,state,out);};
    bool fail=false,corrupt=false;backend.metadata_batch=[&](std::span<const l::Part> in,std::span<l::Part> out){++batches;for(std::size_t i=0;i<in.size();++i)if(!single(in[i].key,in[i].state,out[i]))return false;if(corrupt&&!out.empty())out[0].category^=1;return !fail;};
    l::Bridge b(backend);l::Descriptor d{};check(b.prepare(f.current.ped,40,2,d)==0&&batches==1&&singles==1,"leaf prepare validates the whole captured subject in one batch plus target lookup");
    check(b.merge(f.current.ped,low(d),d.flags)==0,"fresh batched subject can submit one normal merge");
    check(b.verified(low(d),d.flags)==1&&batches==2&&singles==1,"leaf verification uses fresh bounded metadata batch without per-part fingerprint loops");
    fail=true;check(b.verified(low(d),d.flags)==UINT32_MAX&&singles==1,"partial batch failure cannot fall back or qualify queued appearance");
    fail=false;corrupt=true;check(b.verified(low(d),d.flags)==UINT32_MAX,"successful batch status cannot hide changed protected metadata");corrupt=false;
    check(b.release(low(d),d.flags)==0&&!b.busy(),"restored exact fresh metadata permits normal exact-once cleanup");
    Fake denied;auto guarded=denied.backend();guarded.metadata_batch=[](std::span<const l::Part>,std::span<l::Part>){return false;};l::Bridge refused(guarded);
    check(refused.prepare(denied.current.ped,40,2,d)==3&&!denied.acquires&&!denied.reservations,"batch refusal happens before reservation or resource acquisition");
}
void cadence_tests(){
    Fake f;f.definition=l::Definition::Pending;l::Bridge bridge(f.backend());auto hooks=controller_backend(f,bridge);unsigned qualifications=0,definitions=0;
    const auto qualified=hooks.qualified;const auto definition=hooks.definitions;
    hooks.qualified=[&](){++qualifications;return qualified();};hooks.definitions=[&](auto d){++definitions;return definition(d);};
    ClothingLeafController controller(hooks);check(controller.begin(f.current.ped,40,2,0),"cadenced direct leaf begins with its original fresh qualification");controller.advance(0);const auto initial=qualifications;
    for(std::uint64_t now=1;now<60;++now)controller.advance(now);
    check(qualifications==initial&&definitions==1&&!f.merges,"59 intervening script callbacks repeat neither profile nor readiness work");
    controller.advance(60);check(qualifications==initial+1&&definitions==2,"60ms boundary polls readiness with a new qualification");
    f.definition=l::Definition::Exact;controller.advance(119);check(!f.merges,"new readiness does not bypass the bounded polling cadence");controller.advance(120);check(f.merges==1&&controller.held(),"next eligible readiness poll retains exact definition and before-mutation guards");
    pump(controller,1100);check(controller.verified()&&!controller.active()&&!controller.held()&&f.disposals==1,"bounded selection polls still verify both before and after exact-once caller cleanup");
    Fake timeout;timeout.definition=l::Definition::Pending;l::Bridge pending(timeout.backend());ClothingLeafController stopped(controller_backend(timeout,pending));stopped.begin(timeout.current.ped,40,2,0);for(std::uint64_t now=0;now<=5000&&stopped.active();now+=100)stopped.advance(now);
    check(!stopped.active()&&!stopped.held()&&!timeout.merges&&timeout.disposals==1,"unready clothing stops at five seconds");
}
void controller_tests(){
    Fake success;l::Bridge a(success.backend());ClothingLeafController c(controller_backend(success,a));
    check(c.begin(success.current.ped,40,2,0),"controller accepts positive new-category native leaf");pump(c);
    check(c.verified()&&!c.held()&&!c.active()&&success.merges==1&&success.disposals==1,"successful merge verifies again after release without leaking a caller owner");
    Fake empty;empty.definition=l::Definition::Empty;l::Bridge e(empty.backend());ClothingLeafController unavailable(controller_backend(empty,e));unavailable.begin(empty.current.ped,40,2,0);pump(unavailable);
    check(!unavailable.active()&&!unavailable.held()&&empty.merges==0&&empty.disposals==1,"empty conditional item fails cleanly without permanent busy state");
    Fake filtered;filtered.filter_identity=true;l::Bridge f(filtered.backend());ClothingLeafController rollback(controller_backend(filtered,f));rollback.begin(filtered.current.ped,40,2,0);pump(rollback);
    check(rollback.active()&&rollback.held()&&filtered.disposals==0,"timeout alone never decrements queued ownership");filtered.ack=true;pump(rollback,7000);
    check(!rollback.active()&&!rollback.held()&&!rollback.verified()&&rollback.stage()=="rolled-back"&&filtered.current.count==3&&filtered.disposals==1,"stable actor ACK restores exact before identity/clothing rather than accepting filtered result");
    Fake pending;pending.definition=l::Definition::Pending;l::Bridge p(pending.backend());ClothingLeafController canceled(controller_backend(pending,p));canceled.begin(pending.current.ped,40,2,0);canceled.cancel();pump(canceled);
    check(!canceled.active()&&!canceled.held()&&pending.merges==0&&pending.disposals==1,"cancel before enqueue safely drops a direct native leaf lease");
    Fake selected;l::Bridge s(selected.backend());ClothingLeafController noop(controller_backend(selected,s));check(noop.begin(selected.current.ped,30,1,0)&&noop.verified()&&!noop.active()&&!selected.acquires,"already selected target completes without adding native owners");
}
void stalled_glove(){
    Fake f;f.filter_identity=true;l::Bridge bridge(f.backend());ClothingLeafController leaf(controller_backend(f,bridge));
    WardrobeWait wait;
    check(leaf.begin(f.current.ped,40,2,0),"queued glove");
    for(std::uint64_t now=0;now<5000;now+=100){
        if(wait.update(now,true,11))throw std::runtime_error("premature timeout");
        leaf.advance(now);
    }
    check(wait.update(5000,true,11)&&wait.expired(),"five second boundary frees controls");
    leaf.cancel();
    for(std::uint64_t now=5000;now<65000;now+=500){
        leaf.advance(now);
        if(wait.update(now,true,12)||!wait.expired())throw std::runtime_error("late progress rearmed timeout");
    }
    check(leaf.held()&&leaf.active()&&!leaf.verified()&&f.merges==1&&!f.disposals,"no blind release, reapply or false success during cleanup");
    f.ack=true;pump(leaf,65000);
    check(!leaf.held()&&!leaf.active()&&!leaf.verified()&&f.disposals==1&&f.merges==1,"late ACK permits exact cleanup once");
    wait.update(72000,false,0);
    check(!wait.expired()&&!wait.update(73000,true,1)&&!wait.update(77999,true,2)&&!wait.update(80000,true,1)&&wait.update(82999,true,2),"fresh steps get five seconds each and regression cannot extend the bound");
}
void pending_child_is_not_idle_retryable(){
    Fake filtered;filtered.filter_identity=filtered.ack=true;l::Bridge bridge(filtered.backend());auto api=controller_backend(filtered,bridge);
    unsigned starts=0;auto child=LeafRecoveryState::Pending;
    api.start_recovery=[&](){++starts;return false;};
    api.recovery=[&](){if(child==LeafRecoveryState::Restored){filtered.current=filtered.reserved;filtered.exclusive=filtered.recovery_pending=false;}return child;};
    ClothingLeafController controller(api);check(controller.begin(filtered.current.ped,40,2,0),"filtered clothing begins under existing bridge authority");pump(controller);
    check(controller.active()&&controller.stage()=="restoring-exact-wardrobe"&&starts==1,"false child return with retained pending work remains supervised rather than false idle recovery-pending");
    check(!controller.recover()&&starts==1&&filtered.disposals==1,"an active uncertain child cannot be reacquired or have its caller decrement repeated");
    child=LeafRecoveryState::Restored;controller.advance(8000);
    check(!controller.active()&&!controller.held()&&!controller.recovery_pending()&&controller.stage()=="rolled-back"&&filtered.current.count==3,"only independent exact restoration lets the outer clothing job complete");
}
}
void hair_tests(){
    Fake f;f.current.persona=0xd058819f;
    auto registry=f.registry;registry[0].category=0x864b03ae;registry[3]={40,2,0x864b03ae,1};
    f.current.parts[0]=registry[0];f.sources();
    auto api=f.backend();api.metadata=[&](auto key,auto state,l::Part& out){for(auto p:registry)if(p.key==key&&p.state==state){out=p;return true;}return false;};
    l::Bridge bridge(api);l::Descriptor d{};
    check(bridge.prepare(f.current.ped,40,2,d)==3,"ordinary clothing cannot change hair");
    check(bridge.prepare(f.current.ped,30,1,d,true)==3,"hair cannot select clothing");
    api.metadata_batch=[](auto,auto){return false;}; // donor face is owned but has streamed out
    l::Bridge streamed(api);
    check(streamed.prepare(f.current.ped,40,2,d,true)==0,"hair uses exact actor sources even when donor face is not globally registered");
    check(streamed.release((2ull<<32)|40,d.flags)==0,"release the first hair fixture before testing another request");
    check(bridge.prepare(f.current.ped,40,2,d,true)==0,"hair-only preparation accepted");
    const auto original=f.current;
    f.current.parts[0]=registry[3];
    check(l::hair_only(original,f.current,registry[3]),"exact hair replacement");
    ++f.current.parts[1].state;check(!l::hair_only(original,f.current,registry[3]),"protect body state");
    f.current.parts[1]=registry[1];--f.current.count;
    check(!l::hair_only(original,f.current,registry[3]),"protect clothes");
}
int main(){try{hair_tests();stalled_glove();pending_child_is_not_idle_retryable();bridge_tests();batch_tests();cadence_tests();controller_tests();std::cout<<checks<<" original dynamic clothing leaf checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
