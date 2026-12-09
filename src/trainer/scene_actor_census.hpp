// Original passive scene-ped census. Candidates are observations, never authority
// to mutate an actor or to dispose a native lease. No engine calls occur here
// except through the explicitly supplied, callback-only observation adapters.
#pragma once
#include "host_abi.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <utility>

namespace mandy {
struct SceneActorKey {
    std::uint64_t process{};
    Entity entity{};
    std::uint32_t handle{}; // Full engine handle, including its generation.
};
inline bool same_scene_key(const SceneActorKey& a,const SceneActorKey& b) {
    return a.process==b.process&&a.entity.lo==b.entity.lo&&a.entity.hi==b.entity.hi&&a.handle==b.handle;
}
struct SceneActorObservation {
    SceneActorKey key{};
    std::uint64_t ped{},model{},host_ticket{},qualification_epoch{};
    std::uint32_t persona{},selector{}; // Zero selector is legitimate.
    bool markers_verified{};
};
struct SceneActorRequest {Entity entity{};std::uint64_t ped{},process{};};
inline bool same_scene_observation(const SceneActorObservation& a,const SceneActorObservation& b) {
    return same_scene_key(a.key,b.key)&&a.ped==b.ped&&a.model==b.model&&a.host_ticket==b.host_ticket&&
        a.qualification_epoch==b.qualification_epoch&&a.persona==b.persona&&a.selector==b.selector&&a.markers_verified==b.markers_verified;
}
struct SceneCensusCallbacks {
    std::function<int(std::uint32_t,Entity*,int)> world_get_all;
    std::function<void*(const Entity*)> entity_ptr;
    // Required trusted host adapter: double-read actual handle/model/persona/
    // local selector and selected markers. A model key alone cannot issue this
    // proof. Ticket and qualification epoch must remain stable for the same
    // observed identity; neither is a native ownership/lifetime pin.
    std::function<std::optional<SceneActorObservation>(Entity,std::uint64_t,std::uint64_t)> observe;
    std::function<std::uint64_t()> process_current;
    std::function<bool()> callback_allowed;
    // Preferred adapter: at most32 rows per call, permitting a single fresh
    // profile qualification for the entire batch. Zero output refuses a row.
    std::function<bool(std::span<const SceneActorRequest>,std::span<SceneActorObservation>)> observe_batch;
};
// Independently declared SDK ABI adapter, not copied external implementation.
// Frozen SDK ApiWorldGetAll permits (nullptr,0); The target WorldGetAll counts every
// live pool entry at zero capacity and never calls MakeRef in that case. A
// nonzero-capacity enumeration DOES call MakeRef, and must run in a supported
// script/tick callback. Repeating a short buffer is not pagination.
inline SceneCensusCallbacks scene_sdk_census_adapter(const HostApi* api,
    std::function<bool()> in_callback,std::function<std::uint64_t()> process,
    std::function<std::optional<SceneActorObservation>(Entity,std::uint64_t,std::uint64_t)> observe,
    std::function<bool(std::span<const SceneActorRequest>,std::span<SceneActorObservation>)> batch={}) {
    SceneCensusCallbacks out{};
    out.callback_allowed=[api,in_callback]{return api&&api->major==1&&api->minor>=2&&
        api->size>=offsetof(HostApi,entity_ptr)+sizeof(api->entity_ptr)&&api->world_get_all&&api->entity_ptr&&
        in_callback&&in_callback()&&(!api->is_blocked||!api->is_blocked());};
    out.world_get_all=[api](std::uint32_t kind,Entity* entities,int max){return api->world_get_all(kind,entities,max);};
    out.entity_ptr=[api](const Entity* entity){return api->entity_ptr(entity);};
    out.observe=std::move(observe);out.process_current=std::move(process);out.observe_batch=std::move(batch);return out;
}
enum class SceneCensusCoverage { Unavailable,Complete,Truncated,Changed };
struct SceneCensusStatus {
    SceneCensusCoverage coverage{SceneCensusCoverage::Unavailable};
    int total{};
    std::uint32_t observed{},ready{},retained{},refused{},overflow{};
    std::uint64_t sample{};
    const char* reason{"Census has not run"};
    // Complete means a bounded non-truncated pool sample, not global scene
    // coverage, atomic world enumeration, mutation readiness or visual proof.
};
struct SceneActorCandidate {
    SceneActorObservation observation{};
    std::uint64_t first_seen{},last_seen{},last_sample{};
    unsigned stable_observations{};
    bool retained{}; // External native ownership: never evicted here.
};
struct SceneCensusPolicy {
    std::uint32_t persona{0xd058819f};
    std::array<std::uint64_t,2> models{0x6b13b6b43f959856ull,0x95460bfdb3907738ull};
};
class SceneActorCensus {
public:
    static constexpr std::size_t census_cap=256,queue_cap=32;
    static constexpr std::uint64_t cadence_ms=500,max_age_ms=5000;
    explicit SceneActorCensus(SceneCensusCallbacks callbacks,SceneCensusPolicy policy={}):callbacks_(std::move(callbacks)),policy_(policy){}
    std::span<const SceneActorCandidate> candidates()const{return {queue_.data(),size_};}
    const SceneCensusStatus& status()const{return status_;}
    // This reservation only inhibits eviction. It grants no engine authority.
    bool retain(const SceneActorKey& key,bool held){for(std::size_t i=0;i<size_;++i)if(same_scene_key(queue_[i].observation.key,key)){queue_[i].retained=held;totals();return true;}return false;}
    bool ready(const SceneActorCandidate& candidate)const {
        return status_.coverage==SceneCensusCoverage::Complete&&candidate.last_sample==status_.sample&&candidate.stable_observations>=2&&!candidate.retained;
    }
    const SceneCensusStatus& poll(std::uint64_t now,std::uint64_t process) {
        if(sampled_&&process==last_process_&&now>=last_poll_&&now-last_poll_<cadence_ms)return status_;
        sampled_=true;last_poll_=now;last_process_=process;
        status_={};status_.sample=++sample_;
        expire(now,process);
        auto fail=[&](SceneCensusCoverage coverage,const char* reason)->const SceneCensusStatus&{status_.coverage=coverage;status_.reason=reason;totals();return status_;};
        try {
            if(!process||!callbacks_.callback_allowed||!callbacks_.callback_allowed()||!callbacks_.world_get_all||!callbacks_.entity_ptr||(!callbacks_.observe&&!callbacks_.observe_batch)||!callbacks_.process_current||callbacks_.process_current()!=process)
                return fail(SceneCensusCoverage::Unavailable,"Qualified host observation/callback is unavailable");
            const auto before=callbacks_.world_get_all(0,nullptr,0);status_.total=before;
            if(before<0)return fail(SceneCensusCoverage::Unavailable,"Ped pool count is unavailable");
            if(before>static_cast<int>(census_cap))return fail(SceneCensusCoverage::Truncated,"Ped count exceeds complete-census cap; no prefix is promoted");
            std::array<Entity,census_cap> entities{};
            const auto filled=callbacks_.world_get_all(0,entities.data(),static_cast<int>(census_cap));status_.total=filled;
            if(filled<0)return fail(SceneCensusCoverage::Unavailable,"Ped pool enumeration is unavailable");
            if(filled>static_cast<int>(census_cap))return fail(SceneCensusCoverage::Truncated,"Ped pool grew beyond complete-census cap");
            if(filled!=before)return fail(SceneCensusCoverage::Changed,"Ped pool count changed during enumeration");
            std::array<SceneActorRequest,census_cap> requests{};std::size_t requested=0;
            for(int i=0;i<filled;++i){
                const auto entity=entities[static_cast<std::size_t>(i)];
                if(!entity)return fail(SceneCensusCoverage::Changed,"Enumeration contained an invalid reference");
                for(int j=0;j<i;++j)if(entities[static_cast<std::size_t>(j)].lo==entity.lo&&entities[static_cast<std::size_t>(j)].hi==entity.hi)
                    return fail(SceneCensusCoverage::Changed,"Duplicate references prevent a complete census");
                const auto ped=reinterpret_cast<std::uintptr_t>(callbacks_.entity_ptr(&entity));
                if(!ped){++status_.refused;continue;}
                requests[requested++]={entity,ped,process};
            }
            std::array<SceneActorObservation,census_cap> observations{},issued{};std::size_t count=0;
            for(std::size_t offset=0;offset<requested;offset+=32){const auto batch_size=std::min<std::size_t>(32,requested-offset);
                if(callbacks_.observe_batch){if(!callbacks_.observe_batch({requests.data()+offset,batch_size},{issued.data()+offset,batch_size})){
                    status_.refused+=static_cast<std::uint32_t>(batch_size);continue;}}
                else for(std::size_t i=offset;i<offset+batch_size;++i){const auto& request=requests[i];const auto value=callbacks_.observe(request.entity,request.ped,process);if(value)issued[i]=*value;}
                for(std::size_t i=offset;i<offset+batch_size;++i){const auto& request=requests[i];const auto& value=issued[i];
                    if(!eligible(value,request.entity,request.ped,process)||reinterpret_cast<std::uintptr_t>(callbacks_.entity_ptr(&request.entity))!=request.ped){++status_.refused;continue;}
                    observations[count++]=value;
                }
            }
            if(callbacks_.world_get_all(0,nullptr,0)!=filled||callbacks_.process_current()!=process||!callbacks_.callback_allowed())
                return fail(SceneCensusCoverage::Changed,"Pool/process/callback changed before census publication");
            status_.coverage=SceneCensusCoverage::Complete;status_.reason="Complete bounded passive pool sample; scene mutation remains unqualified";
            status_.observed=static_cast<std::uint32_t>(count);
            for(std::size_t i=0;i<count;++i)publish(observations[i],now);
            if(status_.overflow)status_.reason="Complete pool sample; candidate queue is full; scene mutation remains unqualified";
            totals();return status_;
        }catch(...){return fail(SceneCensusCoverage::Unavailable,"Host observation transport refused the sample");}
    }
private:
    SceneCensusCallbacks callbacks_;SceneCensusPolicy policy_;
    std::array<SceneActorCandidate,queue_cap> queue_{};std::size_t size_{};
    SceneCensusStatus status_{};std::uint64_t sample_{},last_poll_{},last_process_{};bool sampled_{};
    bool eligible(const SceneActorObservation& value,Entity entity,std::uint64_t ped,std::uint64_t process)const {
        return value.key.process==process&&value.key.entity.lo==entity.lo&&value.key.entity.hi==entity.hi&&value.key.handle&&
            value.ped==ped&&ped>=0x10000&&value.persona==policy_.persona&&value.host_ticket&&value.qualification_epoch&&value.markers_verified&&
            std::find(policy_.models.begin(),policy_.models.end(),value.model)!=policy_.models.end()&&value.model;
    }
    void erase(std::size_t i){for(std::size_t j=i+1;j<size_;++j)queue_[j-1]=queue_[j];--size_;}
    void expire(std::uint64_t now,std::uint64_t process){for(std::size_t i=0;i<size_;){const auto& c=queue_[i];
        if(!c.retained&&(c.observation.key.process!=process||now<c.last_seen||now-c.last_seen>=max_age_ms))erase(i);else ++i;}}
    void publish(const SceneActorObservation& value,std::uint64_t now){
        for(std::size_t i=0;i<size_;++i)if(same_scene_key(queue_[i].observation.key,value.key)){
            auto& c=queue_[i];
            // A held ticket cannot be replaced even if the same reference or
            // handle now describes a different actor/appearance generation.
            if(c.retained){if(same_scene_observation(c.observation,value)){c.last_seen=now;c.last_sample=sample_;}else ++status_.refused;return;}
            const bool stable=c.last_sample+1==sample_&&same_scene_observation(c.observation,value);
            c.stable_observations=stable?2u:1u;c.observation=value;c.last_seen=now;c.last_sample=sample_;if(!stable)c.first_seen=now;return;
        }
        // Recycled Entity16 with a new full handle starts a new observation;
        // retained old tickets remain untouched and cannot be retargeted.
        for(std::size_t i=0;i<size_;){const auto& c=queue_[i];if(!c.retained&&c.observation.key.process==value.key.process&&
            c.observation.key.entity.lo==value.key.entity.lo&&c.observation.key.entity.hi==value.key.entity.hi)erase(i);else ++i;}
        if(size_==queue_cap){++status_.overflow;return;}
        queue_[size_++]={value,now,now,sample_,1,false};
    }
    void totals(){status_.ready=status_.retained=0;for(std::size_t i=0;i<size_;++i){if(queue_[i].retained)++status_.retained;if(ready(queue_[i]))++status_.ready;}}
};
}
