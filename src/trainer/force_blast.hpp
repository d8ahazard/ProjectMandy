// Original bounded ability controller. Velocity is a request, never effect proof.
#pragma once
#include "sandbox_motion.hpp"
#include "ped_physics_preparation.hpp"
#include <set>
#include <chrono>
#include <functional>
#include <vector>
#include <deque>
#include <atomic>
namespace mandy {
// All ability scanners sharing one preparation port need one monotonic domain.
// Saturate rather than wrap into a stale correlation after exhaustion.
inline std::atomic<std::uint64_t> force_blast_correlation_sequence{};
inline std::uint64_t next_force_blast_correlation(){
    auto value=force_blast_correlation_sequence.load(std::memory_order_relaxed);
    while(value!=UINT64_MAX)if(force_blast_correlation_sequence.compare_exchange_weak(value,value+1,std::memory_order_relaxed))return value+1;
    return 0;
}
inline constexpr std::array<unsigned,3> force_blast_sample_capacities{512,512,256};
struct ForceBlastConfig {float radius{60.f},half_angle{85.f},speed{45.f},lift{10.f};unsigned maximum_targets{24};bool spherical{};};
struct ForceBlastSample {std::vector<Entity> entities;std::size_t population{};bool available{},truncated{};std::string reason;};
// A coarse point rejects work only; it never supplies mutation authority.
struct ForceBlastPosition {bool supported{};std::optional<Vec3> position;float extent{};};
struct ForceBlastOutcome {Entity entity{};std::uint64_t model{};std::string state,reason;Vec3 position_before{};bool position_before_observed{};};
struct ForceBlastResult {
    std::size_t population{},sampled{},discovered{},considered{},eligible{},attempted{},submitted{},not_submitted{},unknown{},skipped{},unattempted{};
    std::size_t coarse_observed{},coarse_rejected{},fully_inspected{},budget_yields{};
    bool truncated{},target_limit{},complete{},cancelled{};std::vector<ForceBlastOutcome> outcomes;
    std::string message{"No force blast requested"};
};
class ForceBlastPort {
public:
    virtual ~ForceBlastPort()=default;
    virtual std::string blocked()const=0;
    virtual std::optional<SandboxSubject> current()=0;
    virtual std::optional<SandboxView> view()=0;
    // Optional freshly observed visible target; never a global pool expansion.
    virtual std::optional<SandboxSubject> priority_target(){return {};}
    virtual bool priority_pending()const{return false;}
    virtual void cancel_priority(){}
    // Global pool sample only; not an engine nearby-entity broadphase.
    virtual ForceBlastSample sample(unsigned kind,unsigned capacity)=0;
    virtual ForceBlastPosition coarse_position(Entity){return {};}
    virtual std::optional<SandboxSubject> inspect(Entity)=0;
    // Bounding radius of a model, so large hulls are reached by their bounds
    // rather than their origin; 0 when unknown.
    virtual float extent(std::uint64_t){return 0;}
    virtual bool permitted(const SandboxSubject&)=0;
    virtual PhysicsPreparationResult prepare(const SandboxSubject&,std::uint64_t,std::uint64_t){return {PhysicsPreparationState::Ready,{}};}
    virtual SandboxSubmission submit(const SandboxSubject&,Vec3)=0;
    virtual SandboxSubmission submit_slam(const SandboxSubject& subject,Vec3 value){return submit(subject,value);}
    virtual std::string reason()const{return {};}
};
class ForceBlastController {
public:
    using WorkClock=std::function<std::uint64_t()>;
    explicit ForceBlastController(ForceBlastPort& port,WorkClock work_clock={}):port_(port),work_clock_(std::move(work_clock)){
        if(!work_clock_)work_clock_=[](){return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());};
    }
    bool active()const{return active_;}
    // The weather simulation can choose a different ground height. Bind
    // physical contact to the exact ray identity, with no area or retargeting.
    bool lightning_contact()const{return single_;}
    bool begin_lightning(Entity hit,std::uint64_t now){
        if(active_||!hit)return false;
        try{
            if(!port_.blocked().empty())return false;
            const auto a=port_.current();
            if(!a||!a->entity||!a->process||!a->model||a->collision_disabled||
               sandbox_same(a->entity,hit)||!sandbox_position(a->position))return false;
            const auto target=port_.inspect(hit);
            if(!target||!sandbox_same(target->entity,hit)||!target->model||target->process!=a->process||
               target->frozen||target->collision_disabled||!sandbox_position(target->position)||
               !port_.permitted(*target))return false;
            const auto id=next_force_blast_correlation();if(!id)return false;
            candidates_.assign(1,hit);priority_=*target;actor_=*a;waiting_for_aim_=false;
            pending_.clear();next_=0;observing_={};correlation_=id;deadline_=now+1200;
            config_={};config_.maximum_targets=1;config_.speed=3.f;config_.lift=2.f;
            direction_={};result_={};result_.discovered=1;
            result_.message="Lightning contact on the aimed body";
            active_=single_=true;return true;
        }catch(...){return false;}
    }
    const ForceBlastResult& result()const{return result_;}
    SandboxResult begin(std::uint64_t now,ForceBlastConfig config={}){
        try{return begin_impl(now,config);}
        catch(...){result_.message="Force blast preparation failed; no automatic retry";return {false,result_.message};}
    }
private:
    SandboxResult begin_impl(std::uint64_t now,ForceBlastConfig config){
        if(active_)return {false,"A force blast is already being processed"};
        if(now<cooldown_until_)return {false,"Force blast is cooling down"};
        if(!valid(config))return {false,"Force blast settings are outside supported bounds"};
        if(const auto why=port_.blocked();!why.empty())return {false,why};
        const auto actor=port_.current();const auto view=port_.view();
        if(!actor||!actor->entity||!actor->model||!actor->process||actor->frozen||actor->collision_disabled||!sandbox_position(actor->position)||!view||!sandbox_position(view->position)||!sandbox_finite(view->rotation)||!std::isfinite(view->fov)||view->fov<1||view->fov>179)return {false,"Player must be on foot with a qualified current camera"};
        single_=false;actor_=*actor;config_=config;direction_=sandbox_forward(view->rotation);cooldown_until_=now+1500;deadline_=now+3000;
        const auto correlation=next_force_blast_correlation();if(!correlation)return {false,"Force blast preparation correlation exhausted"};
        correlation_=correlation;result_={};candidates_.clear();next_=0;pending_.clear();priority_.reset();
        try{priority_=port_.priority_target();}catch(...){result_.truncated=true;port_.cancel_priority();}
        waiting_for_aim_=!priority_&&port_.priority_pending();aim_deadline_=now+650;
        std::array<ForceBlastSample,3> samples;
        for(unsigned kind=0;kind<3;++kind){
            const auto capacity=force_blast_sample_capacities[kind];
            try{samples[kind]=port_.sample(kind,capacity);}catch(...){samples[kind].reason="World sample failed";}
            if(samples[kind].entities.size()>capacity){samples[kind].entities.clear();samples[kind].available=false;}
            const auto& sample=samples[kind];
            if(!sample.available){result_.truncated=true;continue;}
            result_.population+=sample.population;result_.sampled+=sample.entities.size();result_.truncated|=sample.truncated;
        }
        std::set<std::pair<std::uint64_t,std::uint64_t>> seen;
        if(priority_&&priority_->entity){candidates_.push_back(priority_->entity);seen.emplace(priority_->entity.lo,priority_->entity.hi);}
        for(unsigned index=0;index<force_blast_sample_capacities[0];++index)for(unsigned kind=0;kind<3;++kind){
            const auto& sample=samples[kind];if(!sample.available||index>=sample.entities.size())continue;
            const auto e=sample.entities[index];if(!e||!seen.emplace(e.lo,e.hi).second){++result_.skipped;continue;}candidates_.push_back(e);
        }
        result_.discovered=candidates_.size();active_=true;result_.message="Force blast scanning a bounded forward sample";
        if(waiting_for_aim_)result_.message="Checking the reticle before the local shockwave";
        else if(candidates_.empty())finish("No referenced candidates in the bounded sample");
        return {true,result_.message};
    }
public:
    void cancel(){if(active_){result_.cancelled=true;finish("Force blast cancelled; submitted requests were not repeated");}}
    void advance(std::uint64_t now,std::optional<std::uint64_t> shared_work_started={}){
        try{advance_impl(now,shared_work_started);}
        catch(...){
            // Native observation failure must not escape the owning tick and
            // silently resume at the next pool entry. Previously submitted
            // velocities remain accounted for; no candidate is resent.
            if(active_){if(observing_)skip(observing_,0,"Observation failed before velocity submission");result_.cancelled=true;finish("Force blast observation failed; remaining requests were cancelled without retry");}
        }
    }
private:
    void advance_impl(std::uint64_t now,std::optional<std::uint64_t> shared_work_started){
        observing_={};
        if(!active_)return;
        if(now>=deadline_){result_.truncated=true;finish("Force blast scan deadline reached; remaining candidates were not attempted");return;}
        if(const auto why=port_.blocked();!why.empty()){result_.cancelled=true;finish(why+"; remaining candidates were not attempted");return;}
        const auto actor=port_.current();if(!actor||!same(*actor,actor_)){result_.cancelled=true;finish("Player changed; remaining blast requests were cancelled");return;}
        // A cold reticle starts an asynchronous physics request. Wait for
        // that exact press, then put its single confirmed target first. Never
        // widen the local cone to the horizon or apply a duplicate impulse.
        if(waiting_for_aim_){
            if(now<aim_deadline_){
                priority_=port_.priority_target();
                if(!priority_&&port_.priority_pending())return;
            }
            if(!priority_)port_.cancel_priority();
            waiting_for_aim_=false;
            if(priority_&&priority_->entity){
                std::erase_if(candidates_,[&](Entity candidate){return sandbox_same(candidate,priority_->entity);});
                candidates_.insert(candidates_.begin(),priority_->entity);
                result_.discovered=candidates_.size();
            }
        }
        const auto work_started=shared_work_started.value_or(work_clock_());unsigned scanned=0,inspected=0,writes=0,new_preparations=0;
        std::size_t pending_polls=pending_.size();bool pending_turn=true;
        // Calls cannot be preempted: yield BETWEEN candidates after 4 ms, while
        // retaining hard limits of 64 coarse reads, 16 full checks and 3 impulses.
        // At most 3 new preparation calls may request normal NPC knockout per tick;
        // queued polls retain their original deadline and never block discovery.
        while(scanned<64&&inspected<16&&writes<3){
            const bool can_discover=next_<candidates_.size()&&pending_.size()<24&&new_preparations<3;
            if(!pending_polls&&!can_discover)break;
            if((scanned||shared_work_started)&&work_clock_()-work_started>=4000){++result_.budget_yields;break;}
            ++scanned;
            const bool resumed=pending_polls&&(pending_turn||!can_discover);pending_turn=!resumed;
            std::optional<PendingPreparation> pending;
            if(resumed){pending=pending_.front();pending_.pop_front();--pending_polls;}
            const auto e=resumed?pending->subject.entity:candidates_[next_++];if(!resumed)++result_.considered;
            const bool priority=priority_&&sandbox_same(e,priority_->entity);
            if(resumed&&now>=pending->deadline){skip(e,pending->subject.model,"NPC physics preparation timed out; no task clearing or retry was issued");continue;}
            if(sandbox_same(e,actor_.entity)){skip(e,0,"player");continue;}
            observing_=e;
            if(!resumed&&!priority){
                const auto coarse=port_.coarse_position(e);
                if(coarse.supported){
                    ++result_.coarse_observed;
                    if(!coarse.position||!in_cone(*coarse.position,coarse.extent)){++result_.coarse_rejected;skip(e,0,"outside cone or unavailable (position-only prefilter)");continue;}
                }
            }
            ++inspected;++result_.fully_inspected;
            // Fresh full inspection and all final eligibility checks remain
            // mandatory even when the earlier coarse point was inside.
            const auto subject=port_.inspect(e);
            if(resumed&&(!subject||!same(*subject,pending->subject))){skip(e,subject?subject->model:0,"prepared NPC identity changed; no impulse sent");continue;}
            if(!subject||subject->process!=actor_.process||!subject->model||
               (priority?(!same(*subject,*priority_)||!sandbox_position(subject->position)):!in_cone(subject->position,port_.extent(subject->model)))){skip(e,subject?subject->model:0,priority?"priority target identity changed or unavailable":"outside cone or unavailable");continue;}
            if(subject->frozen){skip(e,subject->model,"entity is frozen");continue;}
            if(subject->collision_disabled){skip(e,subject->model,"entity collision is disabled");continue;}
            if(!port_.permitted(*subject)){auto why=port_.reason();skip(e,subject->model,why.empty()?"not eligible dynamic local physics":std::move(why));continue;}
            if(!resumed)++new_preparations;
            const auto preparation=port_.prepare(*subject,now,correlation_);
            if(preparation.state==PhysicsPreparationState::Pending){
                pending_.push_back(resumed?*pending:PendingPreparation{*subject,now+1000});
                observing_={};result_.message="Force blast preparing bounded NPC targets while scanning other candidates";continue;
            }
            if(preparation.state==PhysicsPreparationState::Refused){skip(e,subject->model,preparation.message);continue;}
            if(preparation.state==PhysicsPreparationState::Unknown){++result_.unknown;result_.outcomes.push_back({e,subject->model,"preparation-unknown",preparation.message});finish("NPC task outcome uncertain; blast stopped without retry");return;}
            const auto at_submission=port_.current();
            if(!at_submission||!same(*at_submission,actor_)){result_.cancelled=true;finish("Player changed before submission; remaining requests were cancelled");return;}
            observing_={};++result_.eligible;++result_.attempted;++writes;
            auto outcome=SandboxSubmission::Unknown;try{outcome=port_.submit(*subject,velocity(subject->position));}catch(...){}
            switch(outcome){
            case SandboxSubmission::NotSubmitted:++result_.not_submitted;result_.outcomes.push_back({e,subject->model,"not-submitted","Last preflight refused; no impulse submitted"});break;
            case SandboxSubmission::Submitted:++result_.submitted;result_.outcomes.push_back({e,subject->model,"submitted","One impulse requested; physical effect unverified",subject->position,true});break;
            case SandboxSubmission::Unknown:++result_.unknown;result_.outcomes.push_back({e,subject->model,"unknown","One request outcome uncertain; no retry"});finish("Force blast stopped after an uncertain request; no retry");return;
            }
            if(result_.attempted>=config_.maximum_targets){result_.target_limit=next_<candidates_.size()||!pending_.empty();result_.truncated|=result_.target_limit;finish("Force blast finished at its target limit");return;}
        }
        if(next_>=candidates_.size()&&pending_.empty())finish("Force blast sample finished; submitted impulses are not effect proof");
    }
private:
    ForceBlastPort& port_;WorkClock work_clock_;ForceBlastConfig config_;ForceBlastResult result_;SandboxSubject actor_{};std::optional<SandboxSubject> priority_;Vec3 direction_{};Entity observing_{};
    bool single_{},waiting_for_aim_{};std::uint64_t aim_deadline_{};
    struct PendingPreparation {SandboxSubject subject;std::uint64_t deadline;};
    std::deque<PendingPreparation> pending_;
    std::vector<Entity> candidates_;std::size_t next_{};bool active_{};std::uint64_t deadline_{},cooldown_until_{},correlation_{};
    static bool same(const SandboxSubject&a,const SandboxSubject&b){return sandbox_same(a.entity,b.entity)&&a.model==b.model&&a.process==b.process;}
    static bool valid(const ForceBlastConfig&c){return std::isfinite(c.radius)&&c.radius>=2&&c.radius<=60&&std::isfinite(c.half_angle)&&c.half_angle>=10&&c.half_angle<=90&&std::isfinite(c.speed)&&c.speed>=1&&c.speed<=50&&std::isfinite(c.lift)&&c.lift>=0&&c.lift<=12&&c.maximum_targets>=1&&c.maximum_targets<=24;}
    bool in_cone(Vec3 p,float extent=0)const{
        if(!sandbox_position(p))return false;const Vec3 delta{p.x-actor_.position.x,p.y-actor_.position.y,p.z-actor_.position.z};
        extent=std::isfinite(extent)?std::clamp(extent,0.f,40.f):0.f;
        const float distance=std::sqrt(sandbox_distance(p,actor_.position));if((distance<1.5f&&extent<1.5f)||distance-extent>config_.radius)return false;
        if(config_.spherical||distance<=extent)return true;
        // The bounding sphere reaches into the cone when its angular radius
        // closes the gap to the cone edge.
        const float angle=std::acos(std::clamp((delta.x*direction_.x+delta.y*direction_.y+delta.z*direction_.z)/distance,-1.f,1.f));
        return angle<=config_.half_angle*.0174532925199433f+std::asin(extent/distance);
    }
    Vec3 velocity(Vec3 position)const{
        // Shockwave travels outward from the player for EACH target, instead
        // of moving every body in parallel. Mass scaling remains in the
        // existing qualified impulse adapter; no mass/force flags change.
        float dx=position.x-actor_.position.x,dy=position.y-actor_.position.y;
        float horizontal=std::sqrt(dx*dx+dy*dy);
        if(horizontal<.001f){dx=direction_.x;dy=direction_.y;horizontal=std::sqrt(dx*dx+dy*dy);}
        if(horizontal<.001f){dx=0;dy=1;horizontal=1;}
        Vec3 value{dx/horizontal*config_.speed,dy/horizontal*config_.speed,config_.lift};
        const auto magnitude=std::sqrt(value.x*value.x+value.y*value.y+value.z*value.z);
        if(magnitude>50){const auto scale=50/magnitude;value={value.x*scale,value.y*scale,value.z*scale};}return value;
    }
    void skip(Entity e,std::uint64_t model,std::string why){observing_={};++result_.skipped;result_.outcomes.push_back({e,model,"skipped",std::move(why)});}
    void finish(std::string message){
        if(waiting_for_aim_){port_.cancel_priority();waiting_for_aim_=false;}
        result_.unattempted=candidates_.size()-next_+pending_.size();
        for(const auto& pending:pending_)result_.outcomes.push_back({pending.subject.entity,pending.subject.model,"preparation-stopped","No impulse sent; normal knockout requested; engine recovery not yet observed"});
        pending_.clear();active_=false;result_.complete=result_.unattempted==0&&!result_.unknown&&!result_.cancelled&&!result_.truncated;result_.message=std::move(message);
    }
};
}
