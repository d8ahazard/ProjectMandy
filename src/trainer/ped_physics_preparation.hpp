// SPDX-License-Identifier: GPL-3.0-or-later
// Original normal knockout request with bounded observation; no raw state edits.
#pragma once
#include "physics_impulse.hpp"
namespace mandy {
enum class PhysicsPreparationState { Ready, Pending, Refused, Unknown };
struct PhysicsPreparationResult { PhysicsPreparationState state{PhysicsPreparationState::Refused};std::string message; };
class NativePedPhysicsPreparationPort {
public:
    NativePedPhysicsPreparationPort(NativePort& native,std::function<PhysicsImpulseQualification()> qualification):native_(native),qualification_(std::move(qualification)){}
    PhysicsPreparationResult prepare(PhysicsImpulseSubject s,std::uint64_t now,std::uint64_t correlation){
        const auto q=qualification_?qualification_():PhysicsImpulseQualification{};
        if(!q.verified||!q.process_token||s.process_token!=q.process_token||!s.entity||!s.model||!correlation)return {PhysicsPreparationState::Refused,"NPC physics task qualification unavailable"};
        if(!native_.checked_calls_available())return {PhysicsPreparationState::Refused,"NPC knockout call-status observation is unavailable; nothing submitted"};
        for(auto name:{"TASK_KNOCKED_OUT","IS_PED_RAGDOLL","IS_ENTITY_A_PED","IS_PED_A_PLAYER","PLAYER_PED_ID","GET_ENTITY_MODEL","DOES_ENTITY_EXIST"})if(!native_.available(name))return {PhysicsPreparationState::Refused,"NPC physics task binding unavailable"};
        if(!native_.call("DOES_ENTITY_EXIST",{s.entity.lo,s.entity.hi})[0]||native_.call("GET_ENTITY_MODEL",{s.entity.lo,s.entity.hi})[0]!=s.model)return {PhysicsPreparationState::Refused,"NPC identity changed before physics preparation"};
        if(!native_.call("IS_ENTITY_A_PED",{s.entity.lo,s.entity.hi})[0])return {PhysicsPreparationState::Ready,"Non-ped needs no temporary NPC task"};
        if(native_.call("IS_PED_A_PLAYER",{s.entity.lo,s.entity.hi})[0]||same(slot_value<Entity>(native_.call("PLAYER_PED_ID",{})),s.entity))return {PhysicsPreparationState::Refused,"Player actors cannot receive the NPC physics task"};
        if(native_.call("IS_PED_RAGDOLL",{s.entity.lo,s.entity.hi})[0])return {PhysicsPreparationState::Ready,"Existing ragdoll observed"};
        if(process_&&process_!=q.process_token)return {PhysicsPreparationState::Refused,"NPC task adapter belongs to an earlier process"};
        if(correlation<correlation_)return {PhysicsPreparationState::Refused,"Stale NPC preparation correlation"};
        if(correlation>correlation_){correlation_=correlation;attempts_.clear();}
        for(const auto& prior:attempts_)if(same(prior.entity,s.entity)){
            if(prior.state==NativeCallState::NotSubmitted||prior.state==NativeCallState::Unavailable)return {PhysicsPreparationState::Refused,"NPC knockout was not submitted; this preparation will not retry it"};
            if(prior.state!=NativeCallState::Returned)return {PhysicsPreparationState::Unknown,prior.state==NativeCallState::Deferred?"NPC knockout was deferred; outcome uncertain, never resend":"NPC knockout invocation failed or is unknown; never resend"};
            return now>=prior.deadline?PhysicsPreparationResult{PhysicsPreparationState::Refused,"NPC did not enter ragdoll within one second; no task clearing or retry was issued"}:PhysicsPreparationResult{PhysicsPreparationState::Pending,"Waiting for observed NPC ragdoll; task will not be resent"};
        }
        if(attempts_.size()>=128)return {PhysicsPreparationState::Refused,"NPC preparation budget exceeded"};
        process_=q.process_token;attempts_.push_back({s.entity,now+1000,NativeCallState::Failed});
        try{
            // Actual wrapper: GUID16,int duration,bool permanent. True sets
            // task bit8 and bypasses the normal completion/timer conditions.
            // False uses the public normal-KO path, including its engine-owned
            // actor state transition. Do not overwrite that state on cleanup:
            // it may legitimately progress while the task runs. The2000ms
            // request is not proof of ragdoll or subsequent physical recovery.
            const auto call=native_.checked_call("TASK_KNOCKED_OUT",{s.entity.lo,s.entity.hi,2000,0});
            attempts_.back().state=call.state;
            if(call.state==NativeCallState::NotSubmitted||call.state==NativeCallState::Unavailable)return {PhysicsPreparationState::Refused,"NPC knockout was not submitted; this preparation will not retry it"};
            if(call.state!=NativeCallState::Returned)return {PhysicsPreparationState::Unknown,call.state==NativeCallState::Deferred?"NPC knockout was deferred; outcome uncertain, never resend":"NPC knockout invocation failed or is unknown; never resend"};
        }catch(...){return {PhysicsPreparationState::Unknown,"NPC task invocation outcome uncertain; never resend"};}
        return {PhysicsPreparationState::Pending,"One normal NPC knockout requested (2000ms, non-permanent); waiting for observed ragdoll"};
    }
private:
    struct Attempt{Entity entity;std::uint64_t deadline;NativeCallState state;};
    NativePort& native_;std::function<PhysicsImpulseQualification()> qualification_;std::uint64_t process_{},correlation_{};std::vector<Attempt> attempts_;
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
};
}
