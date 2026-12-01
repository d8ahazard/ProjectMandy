#include "../src/trainer/scene_actor_census.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

namespace {
int checks{};
void check(bool pass,const char* message){++checks;if(!pass)throw std::runtime_error(message);}
using namespace mandy;
struct Fake {
    std::uint64_t process{7};bool allowed{true},throw_observe{},drift{},pointer_drift{},batch_fail{};
    int count_override{-1},filled_override{-1};unsigned calls{},observes{},pointer_calls{},batches{};
    std::vector<int> capacities;std::vector<Entity> entities;
    std::map<std::uint64_t,SceneActorObservation> values;
    void add(std::uint64_t ref){const Entity entity{ref,1};entities.push_back(entity);
        values[ref]={{process,entity,static_cast<std::uint32_t>(0x60000+ref)},0x100000+ref*0x100,0x6b13b6b43f959856ull,ref+100,19,0xd058819f,0,true};}
    SceneCensusCallbacks callbacks(bool batch=false){SceneCensusCallbacks cb;
        cb.world_get_all=[this](std::uint32_t kind,Entity* out,int max){
            check(kind==0,"enumeration only requests the ped pool");++calls;capacities.push_back(max);
            check(max==0?out==nullptr:(out!=nullptr&&max==256),"zero count query or single full fixed buffer; no fake pagination");
            if(!max)return count_override>=0?count_override:static_cast<int>(entities.size());
            std::copy_n(entities.begin(),std::min<std::size_t>(entities.size(),static_cast<std::size_t>(max)),out);
            return filled_override>=0?filled_override:static_cast<int>(entities.size());};
        cb.entity_ptr=[this](const Entity* ref)->void*{++pointer_calls;const auto it=values.find(ref->lo);
            return it==values.end()?nullptr:reinterpret_cast<void*>(static_cast<std::uintptr_t>(it->second.ped+(pointer_drift&&pointer_calls%2==0?16:0)));};
        cb.observe=[this](Entity ref,std::uint64_t,std::uint64_t)->std::optional<SceneActorObservation>{
            ++observes;if(throw_observe)throw std::runtime_error("read refused");if(drift)++process;
            const auto it=values.find(ref.lo);return it==values.end()?std::nullopt:std::optional{it->second};};
        cb.process_current=[this]{return process;};cb.callback_allowed=[this]{return allowed;};
        if(batch)cb.observe_batch=[this](std::span<const SceneActorRequest> in,std::span<SceneActorObservation> out){
            ++batches;check(!in.empty()&&in.size()<=32&&in.size()==out.size(),"batched host proof is bounded32 with matching output");
            if(batch_fail)return false;for(std::size_t i=0;i<in.size();++i)out[i]=values.at(in[i].entity.lo);return true;};
        return cb;
    }
};
int sdk_world_calls{};bool sdk_blocked{};
int sdk_world(std::uint32_t,Entity*,int max){++sdk_world_calls;return max?0:0;}
void* sdk_ptr(const Entity*){return nullptr;}
int sdk_block(){return sdk_blocked?1:0;}
void stable_and_truncation(){
    Fake fake;fake.add(1);SceneActorCensus census(fake.callbacks());
    check(census.poll(0,7).coverage==SceneCensusCoverage::Complete&&census.status().ready==0,"first complete proof is observation only");
    check(census.poll(500,7).ready==1&&census.candidates()[0].stable_observations==2,"two stable host-issued identities produce one passive candidate");
    const auto calls=fake.calls;census.poll(501,7);check(fake.calls==calls,"census cadence prevents per-frame world walks");
    fake.values[1].selector=4;census.poll(1000,7);check(census.status().ready==0,"local selector change resets stable observation");
    census.poll(1500,7);check(census.status().ready==1,"new exact selector needs its own second observation");
    fake.count_override=257;fake.capacities.clear();census.poll(2000,7);
    check(census.status().coverage==SceneCensusCoverage::Truncated&&census.status().ready==0&&fake.capacities==std::vector<int>{0},"over-cap count never enumerates or promotes a prefix");
    fake.count_override=-1;census.poll(2500,7);check(census.status().ready==0,"incomplete sample breaks two-observation streak");
    census.poll(3000,7);check(census.status().ready==1,"stable streak resumes only on second complete sample");
    fake.filled_override=300;census.poll(3500,7);check(census.status().coverage==SceneCensusCoverage::Truncated,"growth past cap during fill is explicitly truncated");
}
void churn_and_reuse(){
    Fake fake;fake.add(1);SceneActorCensus census(fake.callbacks());census.poll(0,7);census.poll(500,7);
    fake.filled_override=2;census.poll(1000,7);check(census.status().coverage==SceneCensusCoverage::Changed&&census.status().ready==0,"pool count churn does not publish identities");
    fake.filled_override=-1;fake.entities.push_back(fake.entities[0]);const auto observed=fake.observes;census.poll(1500,7);
    check(census.status().coverage==SceneCensusCoverage::Changed&&fake.observes==observed,"duplicate Entity16 cannot count as two observations or complete coverage");
    fake.entities.pop_back();fake.values[1].key.handle+=0x1000000;fake.values[1].ped+=0x1000;fake.values[1].host_ticket+=1000;census.poll(2000,7);
    check(census.candidates().size()==1&&census.status().ready==0&&census.candidates()[0].observation.key.handle==fake.values[1].key.handle,"reused ref with new generation replaces only unowned stale identity");
    census.poll(2500,7);check(census.status().ready==1,"reused ref needs two new proofs");
    fake.pointer_drift=true;fake.pointer_calls=0;census.poll(3000,7);check(census.status().refused==1&&census.status().ready==0,"Entity resolver drift refuses issued ticket");
}
void identity_guards(){
    Fake fake;for(std::uint64_t i=1;i<=7;++i)fake.add(i);
    fake.values[1].persona=0x072b3ff4;fake.values[2].model=0xfbf1dae41545b75dull;
    fake.values[3].markers_verified=false;fake.values[4].host_ticket=0;fake.values[5].qualification_epoch=0;
    fake.values[6].key.entity.hi=99;
    SceneActorCensus census(fake.callbacks());census.poll(0,7);census.poll(500,7);
    check(census.status().refused==6&&census.status().ready==1&&census.candidates().size()==1,"persona/model/markers/ticket/epoch/Entity mismatches never promote");
    fake.drift=true;census.poll(1000,7);check(census.status().coverage==SceneCensusCoverage::Changed&&census.status().ready==0,"process drift prevents sample publication");
    Fake unconfigured;unconfigured.add(1);auto cb=unconfigured.callbacks();cb.observe={};SceneActorCensus absent(cb);absent.poll(0,7);
    check(absent.status().coverage==SceneCensusCoverage::Unavailable&&unconfigured.calls==0,"no qualified host issuer means no pointer/model promotion");
}
void retention_and_age(){
    Fake fake;fake.add(1);fake.add(2);SceneActorCensus census(fake.callbacks());census.poll(0,7);census.poll(500,7);
    const auto original=census.candidates()[0].observation;check(census.retain(original.key,true),"external native ownership reserves exact ticket");
    check(census.status().retained==1&&census.status().ready==1,"retained ticket is not offered as new ready work");
    fake.values[1].ped+=16;fake.values[1].host_ticket+=1;census.poll(1000,7);
    check(same_scene_observation(census.candidates()[0].observation,original)&&census.status().refused==1,"held key cannot silently adopt changed CPed or host ticket");
    fake.values[1].key.handle+=0x1000000;census.poll(1500,7);
    check(census.candidates().size()==3&&same_scene_observation(census.candidates()[0].observation,original)&&census.status().retained==1,"recycled Entity16 with new full handle cannot replace retained old-generation ticket");
    fake.entities.clear();census.poll(6500,7);
    check(census.candidates().size()==1&&census.status().retained==1&&same_scene_observation(census.candidates()[0].observation,original),"age evicts only expired unowned observations; missing owned actor remains bound");
    fake.process=8;census.poll(6501,8);check(census.candidates().size()==1&&census.status().ready==0,"new process bypasses cadence but cannot evict externally held old ticket");
    check(census.retain(original.key,false),"only owner acknowledgement clears reservation");census.poll(7001,8);
    check(census.candidates().empty(),"released stale metadata can then be evicted");
}
void queue_and_batch(){
    Fake fake;for(std::uint64_t i=1;i<=40;++i)fake.add(i);SceneActorCensus census(fake.callbacks(true));census.poll(0,7);
    check(fake.batches==2&&fake.observes==0&&census.status().observed==40&&census.status().overflow==8,"host batch proofs replace scalar hashes; bounded queue reports dropped candidates");
    census.poll(500,7);check(census.status().ready==32&&census.candidates().size()==32,"queue remains bounded with complete enumeration");
    std::vector<SceneActorObservation> held;for(const auto& c:census.candidates())held.push_back(c.observation);
    for(const auto& v:held)census.retain(v.key,true);
    fake.entities.clear();for(std::uint64_t i=100;i<140;++i)fake.add(i);census.poll(6000,7);
    check(census.status().retained==32&&census.status().overflow==40&&census.candidates().size()==32,"full held queue cannot evict native owners for new actors");
    for(std::size_t i=0;i<held.size();++i)check(same_scene_observation(held[i],census.candidates()[i].observation),"retained ticket bytes remain unchanged");
    Fake rejected;rejected.add(1);rejected.batch_fail=true;SceneActorCensus refuse(rejected.callbacks(true));refuse.poll(0,7);
    check(refuse.status().refused==1&&refuse.candidates().empty(),"refused host batch publishes no guessed identities");
    Fake boundary;for(std::uint64_t i=1;i<=256;++i)boundary.add(i);SceneActorCensus limit(boundary.callbacks(true));limit.poll(0,7);
    check(limit.status().coverage==SceneCensusCoverage::Complete&&limit.status().observed==256&&boundary.batches==8&&limit.status().overflow==224,"exact cap is fully enumerated in bounded32 proof chunks, with honest queue overflow");
}
void transport_and_adapter(){
    Fake fake;fake.add(1);SceneActorCensus census(fake.callbacks());census.poll(0,7);const auto key=census.candidates()[0].observation.key;census.retain(key,true);
    fake.throw_observe=true;census.poll(500,7);check(census.status().coverage==SceneCensusCoverage::Unavailable&&census.status().retained==1,"transport exception preserves external ownership");
    HostApi api{};api.size=sizeof(api);api.major=1;api.minor=2;api.world_get_all=sdk_world;api.entity_ptr=sdk_ptr;api.is_blocked=sdk_block;
    bool in_callback=false;std::uint64_t process=7;auto adapter=scene_sdk_census_adapter(&api,[&]{return in_callback;},[&]{return process;},{},
        [](std::span<const SceneActorRequest>,std::span<SceneActorObservation>){return true;});
    SceneActorCensus sdk(adapter);sdk.poll(0,7);check(sdk_world_calls==0,"SDK adapter cannot enumerate outside supported callback");
    in_callback=true;sdk.poll(500,7);check(sdk_world_calls==3&&sdk.status().coverage==SceneCensusCoverage::Complete,"empty pool uses two zero-cap counts plus one bounded enumeration");
    sdk_blocked=true;sdk.poll(1000,7);check(sdk_world_calls==3,"blocked host refuses before enumeration");sdk_blocked=false;
    api.size=static_cast<std::uint32_t>(offsetof(HostApi,entity_ptr));sdk.poll(1500,7);check(sdk_world_calls==3,"short host ABI never dereferences missing function tail");
    auto null_adapter=scene_sdk_census_adapter(nullptr,[]{return true;},[]{return 7ull;},{},
        [](std::span<const SceneActorRequest>,std::span<SceneActorObservation>){return true;});SceneActorCensus no_host(null_adapter);no_host.poll(0,7);
    check(no_host.status().coverage==SceneCensusCoverage::Unavailable,"null SDK host is safely unavailable");
}
}
int main(){try{stable_and_truncation();churn_and_reuse();identity_guards();retention_and_age();queue_and_batch();transport_and_adapter();
    std::cout<<checks<<" passive scene census checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
