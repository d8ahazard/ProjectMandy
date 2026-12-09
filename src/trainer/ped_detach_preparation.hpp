// SPDX-License-Identifier: GPL-3.0-or-later
// Original once-only preparation around the installed engine detach operation.
#pragma once
#include "physics_impulse.hpp"
#include "ped_physics_preparation.hpp"
namespace mandy {
class NativePedDetachPreparationPort {
public:
    NativePedDetachPreparationPort(NativePort& native,std::function<PhysicsImpulseQualification()> qualification)
        :native_(native),qualification_(std::move(qualification)){}
    PhysicsPreparationResult prepare(PhysicsImpulseSubject subject,std::uint64_t now,std::uint64_t correlation){
        const auto q=qualification_?qualification_():PhysicsImpulseQualification{};
        if(!q.verified||!q.process_token||q.process_token!=subject.process_token||!subject.entity||!subject.model||!correlation)
            return {PhysicsPreparationState::Refused,"Fresh NPC detachment qualification is required"};
        for(auto name:{"DETACH_ENTITY","IS_ENTITY_ATTACHED","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","IS_ENTITY_A_PED","IS_PED_A_PLAYER","PLAYER_PED_ID","NETWORK_GET_ENTITY_IS_NETWORKED","GET_VEHICLE_PED_IS_USING"})
            if(!native_.available(name))return {PhysicsPreparationState::Refused,"NPC detachment binding unavailable"};
        if(process_&&process_!=q.process_token)return {PhysicsPreparationState::Refused,"NPC detachment belongs to an earlier process"};
        if(!matches(subject)||!native_.call("IS_ENTITY_A_PED",{subject.entity.lo,subject.entity.hi})[0])return {PhysicsPreparationState::Refused,"Only the same exact NPC can be detached"};
        if(native_.call("IS_PED_A_PLAYER",{subject.entity.lo,subject.entity.hi})[0]||same(slot_value<Entity>(native_.call("PLAYER_PED_ID",{})),subject.entity))return {PhysicsPreparationState::Refused,"Player actors cannot be detached"};
        if(native_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{subject.entity.lo,subject.entity.hi})[0])return {PhysicsPreparationState::Refused,"Networked NPCs cannot be detached"};
        if(slot_value<Entity>(native_.call("GET_VEHICLE_PED_IS_USING",{subject.entity.lo,subject.entity.hi,0})))return {PhysicsPreparationState::Refused,"Vehicle occupants require a separate verified leave-vehicle operation"};
        const bool attached=native_.call("IS_ENTITY_ATTACHED",{subject.entity.lo,subject.entity.hi})[0]!=0;
        Attempt* prior=nullptr;
        for(auto& entry:attempts_)if(same(entry.subject.entity,subject.entity)&&entry.subject.model==subject.model){prior=&entry;break;}
        if(!attached){if(prior)prior->reconciled=true;return {PhysicsPreparationState::Ready,"NPC attachment is observed clear"};}
        if(prior&&(!prior->reconciled||prior->correlation==correlation)){
            if(prior->unknown)return {PhysicsPreparationState::Unknown,"Earlier detach is uncertain; it will not be resent"};
            return now>=prior->deadline?PhysicsPreparationResult{PhysicsPreparationState::Refused,"NPC remains attached after detach deadline; original operation not repeated"}:PhysicsPreparationResult{PhysicsPreparationState::Pending,"Waiting for the original NPC detachment to be observed"};
        }
        if(!prior&&attempts_.size()>=128)return {PhysicsPreparationState::Refused,"NPC detachment observation budget reached"};
        if(now>UINT64_MAX-500)return {PhysicsPreparationState::Refused,"NPC detachment deadline cannot be represented"};
        const auto fresh=qualification_();if(!fresh.verified||fresh.process_token!=subject.process_token||!matches(subject))return {PhysicsPreparationState::Refused,"NPC/process changed before detach submission"};
        process_=q.process_token;
        if(!prior){attempts_.push_back({});prior=&attempts_.back();}
        *prior={subject,correlation,now+500,false,false}; // mark BEFORE host boundary
        try{
            // Actual wrapper maps dynamic=true/collision=true into its normal
            // ped detach flags. The engine retains its own ped-state checks.
            native_.call("DETACH_ENTITY",{subject.entity.lo,subject.entity.hi,1,1});
        }catch(...){prior->unknown=true;return {PhysicsPreparationState::Unknown,"NPC detachment invocation uncertain; never resend"};}
        return {PhysicsPreparationState::Pending,"One NPC detachment requested; waiting for attachment-cleared readback before knockout"};
    }
private:
    struct Attempt{PhysicsImpulseSubject subject{};std::uint64_t correlation{},deadline{};bool unknown{},reconciled{};};
    NativePort& native_;std::function<PhysicsImpulseQualification()> qualification_;std::uint64_t process_{};std::vector<Attempt> attempts_;
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    bool matches(const PhysicsImpulseSubject& s){return native_.call("DOES_ENTITY_EXIST",{s.entity.lo,s.entity.hi})[0]&&native_.call("GET_ENTITY_MODEL",{s.entity.lo,s.entity.hi})[0]==s.model;}
};
}
