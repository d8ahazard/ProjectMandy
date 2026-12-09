// SPDX-License-Identifier: GPL-3.0-or-later
// Original explicit prop activation. Activation persists by user intent; it is
// not a temporary freeze/collision lease and does not create physics geometry.
#pragma once
#include "ped_physics_preparation.hpp"
namespace mandy {
class NativePropActivationPort {
public:
    NativePropActivationPort(NativePort& native,std::function<PhysicsImpulseQualification()> qualification):native_(native),qualification_(std::move(qualification)){}
    PhysicsPreparationResult prepare(PhysicsImpulseSubject s,std::uint64_t now,std::uint64_t correlation){
        try{return prepare_impl(s,now,correlation);}catch(...){
            for(auto& a:attempts_)if(same(a.subject,s)){a.unknown=true;return {PhysicsPreparationState::Unknown,"Prop activation outcome or readback uncertain; no setter retry"};}
            return {PhysicsPreparationState::Refused,"Prop observation failed before activation"};
        }
    }
private:
    struct Attempt {PhysicsImpulseSubject subject;std::uint64_t correlation,deadline;bool unknown{};};
    NativePort& native_;std::function<PhysicsImpulseQualification()> qualification_;std::vector<Attempt> attempts_;std::uint64_t process_{};
    static bool same(PhysicsImpulseSubject a,PhysicsImpulseSubject b){return a.entity.lo==b.entity.lo&&a.entity.hi==b.entity.hi&&a.model==b.model&&a.process_token==b.process_token;}
    PhysicsPreparationResult prepare_impl(PhysicsImpulseSubject s,std::uint64_t now,std::uint64_t correlation){
        const auto q=qualification_?qualification_():PhysicsImpulseQualification{};
        if(!q.verified||!q.process_token||s.process_token!=q.process_token||!s.entity||!s.model||!correlation||(process_&&process_!=q.process_token))return {PhysicsPreparationState::Refused,"Fresh process-bound prop activation qualification is required"};
        for(auto n:{"SET_ENTITY_DYNAMIC","SET_ENTITY_COLLISION","IS_ENTITY_STATIC","GET_ENTITY_COLLISION_DISABLED","DOES_ENTITY_HAVE_PHYSICS","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","PLAYER_PED_ID","IS_ENTITY_AN_OBJECT","IS_ENTITY_A_PED","IS_ENTITY_A_VEHICLE","NETWORK_GET_ENTITY_IS_NETWORKED","IS_ENTITY_ATTACHED","IS_ENTITY_WAITING_FOR_WORLD_COLLISION","_IS_ENTITY_FROZEN"})if(!native_.available(n))return {PhysicsPreparationState::Refused,"A qualified prop activation binding is unavailable"};
        if(!native_.call("DOES_ENTITY_EXIST",{s.entity.lo,s.entity.hi})[0]||native_.call("GET_ENTITY_MODEL",{s.entity.lo,s.entity.hi})[0]!=s.model)return {PhysicsPreparationState::Refused,"Prop identity changed before activation"};
        const auto player=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if((player.lo==s.entity.lo&&player.hi==s.entity.hi)||!native_.call("IS_ENTITY_AN_OBJECT",{s.entity.lo,s.entity.hi})[0]||native_.call("IS_ENTITY_A_PED",{s.entity.lo,s.entity.hi})[0]||native_.call("IS_ENTITY_A_VEHICLE",{s.entity.lo,s.entity.hi})[0])return {PhysicsPreparationState::Refused,"Explicit prop activation supports objects only"};
        for(auto n:{"NETWORK_GET_ENTITY_IS_NETWORKED","IS_ENTITY_ATTACHED","IS_ENTITY_WAITING_FOR_WORLD_COLLISION","_IS_ENTITY_FROZEN"})if(native_.call(n,{s.entity.lo,s.entity.hi})[0])return {PhysicsPreparationState::Refused,"Prop is networked, attached, streaming or frozen"};
        if(!native_.call("DOES_ENTITY_HAVE_PHYSICS",{s.entity.lo,s.entity.hi})[0])return {PhysicsPreparationState::Refused,"Decorative or unloaded object has no existing physics body; activation cannot manufacture one"};
        Attempt* prior=nullptr;
        for(auto& a:attempts_)if(same(a.subject,s)){prior=&a;break;}
        if(prior&&prior->unknown)return {PhysicsPreparationState::Unknown,"Prop activation outcome uncertain; no setter retry"};
        const bool stat=native_.call("IS_ENTITY_STATIC",{s.entity.lo,s.entity.hi})[0]!=0;
        const bool disabled=native_.call("GET_ENTITY_COLLISION_DISABLED",{s.entity.lo,s.entity.hi})[0]!=0;
        if(!stat&&!disabled)return {PhysicsPreparationState::Ready,"Existing prop body is dynamic and collision-enabled"};
        if(prior)return now>=prior->deadline?PhysicsPreparationResult{PhysicsPreparationState::Refused,"Existing prop body did not become dynamic and collision-enabled within one second"}:PhysicsPreparationResult{PhysicsPreparationState::Pending,"Waiting for dynamic collision-enabled prop readback; setters are not repeated"};
        if(attempts_.size()>=128)return {PhysicsPreparationState::Refused,"Prop activation attempt budget exhausted"};
        process_=q.process_token;attempts_.push_back({s,correlation,now+1000,false});
        native_.call("SET_ENTITY_DYNAMIC",{s.entity.lo,s.entity.hi,1});
        // Recheck exact identity/body before the second intentional setter.
        if(!native_.call("DOES_ENTITY_EXIST",{s.entity.lo,s.entity.hi})[0]||native_.call("GET_ENTITY_MODEL",{s.entity.lo,s.entity.hi})[0]!=s.model||!native_.call("DOES_ENTITY_HAVE_PHYSICS",{s.entity.lo,s.entity.hi})[0])return {PhysicsPreparationState::Refused,"Prop identity/body changed after activation; no collision setter"};
        for(auto n:{"NETWORK_GET_ENTITY_IS_NETWORKED","IS_ENTITY_ATTACHED","IS_ENTITY_WAITING_FOR_WORLD_COLLISION","_IS_ENTITY_FROZEN"})if(native_.call(n,{s.entity.lo,s.entity.hi})[0])return {PhysicsPreparationState::Refused,"Prop eligibility changed after activation; no collision setter"};
        if(disabled)native_.call("SET_ENTITY_COLLISION",{s.entity.lo,s.entity.hi,1,1,0});
        return {PhysicsPreparationState::Pending,"Explicit prop activation requested once; awaiting fresh readback (activation persists)"};
    }
};
}
