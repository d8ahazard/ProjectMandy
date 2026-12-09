// SPDX-License-Identifier: GPL-3.0-or-later
// Original bounded controller around the licensed ScriptHook spawning contracts.
// No model table, task-memory mutation or game data is included.
#pragma once
#include "../trainer/host_abi.hpp"
#include <cmath>
#include <functional>
#include <optional>
#include <string>

namespace mandy {
enum class SpawnKind { Ped, Object };
struct SpawnOwner { Entity player{};std::uint64_t model{},process{}; };
inline bool same_spawn_owner(const SpawnOwner& a,const SpawnOwner& b){return a.player.lo==b.player.lo&&a.player.hi==b.player.hi&&a.model==b.model&&a.process==b.process;}
struct SpawnRequest { SpawnKind kind{};std::uint64_t model{},correlation{};Vec3 position{};float heading{}; };
enum class SpawnSubmission { NotSubmitted, Refused, Submitted, Uncertain };
enum class SpawnTaskState { Pending, Success, Failed, Unavailable };
struct SpawnTaskResult {SpawnTaskState state{SpawnTaskState::Pending};Entity entity{};};
struct SpawnResult {bool ok{},pending{},resources_released{true};std::uint64_t correlation{};Entity entity{};std::string phase{"idle"},message;bool entity_quarantined{};};
struct SpawnHooks {
    std::function<std::string(SpawnKind)> blocker;
    std::function<std::optional<SpawnOwner>()> owner;
    std::function<bool(std::uint64_t)> request_model,loaded,release_model;
    std::function<bool()> owner_tick;
    std::function<SpawnSubmission(const SpawnRequest&,std::uint64_t&)> submit;
    std::function<bool(std::uint64_t,std::uint64_t&)> pin;
    std::function<SpawnTaskResult(std::uint64_t)> observe;
    std::function<bool(Entity,std::uint64_t)> matches;
    std::function<bool(Entity)> exists,destroy_owned;
    std::function<bool(std::uint64_t)> unpin;
};
class SpawnController {
public:
    explicit SpawnController(SpawnHooks hooks):hooks_(std::move(hooks)){}
    bool begin(const SpawnRequest& request,std::uint64_t now){
        if(busy_)return false;
        result_={};result_.correlation=request.correlation;
        auto fail=[&](const char* why){result_.phase="unavailable";result_.message=why;return false;};
        if((request.kind!=SpawnKind::Ped&&request.kind!=SpawnKind::Object)||std::abs(request.position.x)>100000||std::abs(request.position.y)>100000||std::abs(request.position.z)>100000||!request.model||!request.correlation||request.correlation==last_correlation_||
            !std::isfinite(request.position.x)||!std::isfinite(request.position.y)||!std::isfinite(request.position.z)||!std::isfinite(request.heading))return fail("A new request identity, model and finite placement are required");
        if(!hooks_.blocker||!hooks_.owner||!hooks_.request_model||!hooks_.loaded||!hooks_.release_model||!hooks_.owner_tick||!hooks_.submit||!hooks_.pin||!hooks_.observe||!hooks_.matches||!hooks_.exists||!hooks_.destroy_owned||!hooks_.unpin)return fail("Spawning and cleanup adapters are incomplete");
        if(auto why=hooks_.blocker(request.kind);!why.empty()){result_.phase="unavailable";result_.message=std::move(why);return false;}
        const auto owner=hooks_.owner();if(!owner||!owner->player||!owner->model||!owner->process)return fail("Current process and player are not qualified");
        if(now>UINT64_MAX-30000)return fail("Clock cannot represent the bounded request deadline");
        request_=request;owner_=*owner;finishing_=false;task_=pin_=0;submitted_=cancelled_=delete_submitted_=false;stable_=mismatch_reads_=absent_reads_=0;next_=now;deadline_=now+30000;
        if(!hooks_.request_model(request.model))return fail("Model request was refused before submission");
        busy_=model_owned_=true;result_.resources_released=false;result_.phase="loading-model";last_correlation_=request.correlation;return true;
    }
    void cancel(){if(busy_&&!cancelled_){cancelled_=true;stable_=0;}}
    bool busy()const{return busy_;}
    bool submitted()const{return submitted_;}
    bool cancel_requested()const{return cancelled_;}
    const SpawnResult& result()const{return result_;}
    void advance(std::uint64_t now,bool allow_submit=true){
        if(!busy_)return;
        bool eligible_owner_tick=false;
        if(now<next_){
            // The host consumes its requested extra owner callback ONCE. Do
            // not discard that callback under our ordinary100ms read throttle.
            // This API is only an eligibility observation; all model, actor,
            // process and permission checks below still precede submission.
            if(submitted_||cancelled_||finishing_||!allow_submit||result_.phase!="waiting-owner-tick")return;
            if(!hooks_.owner_tick())return;
            eligible_owner_tick=true;
        }
        next_=now+100;
        if(finishing_){finish(finish_ok_,finish_message_);return;}
        const auto owner=hooks_.owner();if(!owner||!same_spawn_owner(*owner,owner_))cancel();
        if(!submitted_){
            if(cancelled_||now>=deadline_){finish(false,"Spawning stopped before submission");return;}
            // Existing task observation/cleanup continues without permission
            // to start a new task; focus or a UI lease is not task completion.
            if(!allow_submit)return;
            if(!hooks_.loaded(request_.model))return;
            if(!eligible_owner_tick&&!hooks_.owner_tick()){result_.phase="waiting-owner-tick";return;}
            const auto submitted=hooks_.submit(request_,task_);
            if(submitted==SpawnSubmission::NotSubmitted){result_.phase="waiting-owner-tick";return;}
            if(submitted==SpawnSubmission::Refused&&!task_){finish(false,"Creation refused without submission");return;}
            submitted_=true;result_.pending=true;result_.phase="pending-task";
            if(!task_||!hooks_.pin(task_,pin_)||!pin_){result_.message="Creation may have submitted but its task cannot be pinned; do not resend";return;}
        }
        if(!pin_){result_.pending=true;return;}
        if(now>=deadline_){result_.pending=true;result_.message="Creation deadline passed; the original task remains pending, never resubmitted";}
        if(!result_.entity){
            const auto observed=hooks_.observe(task_);
            if(observed.state==SpawnTaskState::Pending)return;
            if(observed.state==SpawnTaskState::Unavailable){result_.message="Pinned task result cannot be reconciled; original request remains pending";return;}
            if(observed.state==SpawnTaskState::Failed){finish(false,"The original creation task failed");return;}
            if(!observed.entity){finish(false,"Creation completed without an entity");return;}
            result_.entity=observed.entity;result_.phase="confirming-entity";stable_=mismatch_reads_=0;
        }
        if(cancelled_){
            if(!hooks_.exists(result_.entity)){if(++stable_>=3)finish(false,"Created entity is already absent; owned resources released");return;}
            if(!delete_submitted_){
                if(!hooks_.matches(result_.entity,request_.model)){confirm_mismatch();return;}
                mismatch_reads_=0;
                if(!hooks_.owner_tick()||!hooks_.destroy_owned(result_.entity))return;
                delete_submitted_=true;stable_=0;result_.phase="confirming-cleanup";
            }
            stable_=0;
            return;
        }
        if(!hooks_.matches(result_.entity,request_.model)){stable_=0;if(hooks_.exists(result_.entity)){absent_reads_=0;confirm_mismatch();}else {mismatch_reads_=0;if(++absent_reads_>=3)finish(false,"Creation task completed but its returned entity is absent; only owned task/model references released");}return;}
        mismatch_reads_=absent_reads_=0;
        if(++stable_>=3)finish(true,"Created entity and model confirmed by three reads");
    }
private:
    SpawnHooks hooks_;SpawnRequest request_{};SpawnOwner owner_{};SpawnResult result_{};
    bool busy_{},model_owned_{},submitted_{},cancelled_{},delete_submitted_{},finishing_{},finish_ok_{};std::string finish_message_;unsigned stable_{},mismatch_reads_{},absent_reads_{};
    std::uint64_t task_{},pin_{},next_{},deadline_{},last_correlation_{};
    void confirm_mismatch(){
        result_.message="Confirming completed creation returned a different entity/model";
        if(++mismatch_reads_<3)return;
        result_.entity_quarantined=true;
        finish(false,"Creation task completed with a mismatched entity/model; returned entity left untouched, only owned task/model references released");
    }
    void finish(bool okay,std::string message){
        if(!finishing_){finishing_=true;finish_ok_=okay;finish_message_=message;}
        if(pin_&&!hooks_.unpin(pin_)){result_.pending=true;result_.phase="pending-pin-release";result_.message="Pin release not confirmed; retry cleanup, never creation";return;}
        pin_=0;
        if(model_owned_&&!hooks_.release_model(request_.model)){result_.pending=true;result_.phase="pending-model-release";result_.message="Model release not confirmed; creation will not be repeated";return;}
        model_owned_=false;busy_=false;result_.ok=okay;result_.pending=false;result_.resources_released=true;result_.phase=okay?"complete":"stopped";result_.message=std::move(message);
    }
};
}
