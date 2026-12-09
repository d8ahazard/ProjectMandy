// SPDX-License-Identifier: GPL-3.0-or-later
// Original adapter for independently qualified installed physics contracts.
#pragma once
#include "host_abi.hpp"
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace mandy {
enum class PhysicsImpulseSubmission { NotSubmitted, Submitted, Unknown };
struct PhysicsImpulseSubject { Entity entity{};std::uint64_t model{},process_token{}; };
struct PhysicsImpulseQualification { std::uint64_t process_token{};bool verified{}; };
struct PhysicsImpulseResult {
    PhysicsImpulseSubmission submission{PhysicsImpulseSubmission::NotSubmitted};
    bool wake_attempted{},impulse_attempted{},motion_verified{};
    std::string message;
};
class NativePhysicsImpulsePort {
public:
    NativePhysicsImpulsePort(NativePort& native,std::function<PhysicsImpulseQualification()> qualification)
        :native_(native),qualification_(std::move(qualification)){}
    std::string blocker()const{
        const auto q=qualification_?qualification_():PhysicsImpulseQualification{};
        if(!q.verified||!q.process_token)return "Fresh process-bound physics impulse qualification is required";
        for(auto name:{"ACTIVATE_PHYSICS","APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS","DOES_ENTITY_HAVE_PHYSICS","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","PLAYER_PED_ID"})
            if(!native_.available(name))return std::string("Required impulse binding unavailable: ")+name;
        return {};
    }
    PhysicsImpulseResult submit(PhysicsImpulseSubject subject,Vec3 delta_velocity,std::uint64_t correlation){
        PhysicsImpulseResult result;
        const auto q=qualification_?qualification_():PhysicsImpulseQualification{};
        if(const auto why=blocker();!why.empty()){result.message=why;return result;}
        const double square=double(delta_velocity.x)*delta_velocity.x+double(delta_velocity.y)*delta_velocity.y+double(delta_velocity.z)*delta_velocity.z;
        if(!correlation||!subject.entity||!subject.model||subject.process_token!=q.process_token||!std::isfinite(square)||square<=0||square>200.0*200.0){result.message="Invalid or out-of-bounds exact impulse request";return result;}
        if(process_&&process_!=q.process_token){result.message="Impulse adapter belongs to an earlier process";return result;}
        if(correlation<correlation_){result.message="Stale impulse correlation refused";return result;}
        if(correlation>correlation_){correlation_=correlation;attempted_.clear();}
        for(const auto& prior:attempted_)if(same(prior,subject.entity)){result.message="Original impulse attempt already recorded; never resend";return result;}
        if(attempted_.size()>=128){result.message="Impulse target budget exceeded";return result;}
        if(!matches(subject)||same(slot_value<Entity>(native_.call("PLAYER_PED_ID",{})),subject.entity)){result.message="Target identity changed or is the current player";return result;}
        if(!native_.call("DOES_ENTITY_HAVE_PHYSICS",{subject.entity.lo,subject.entity.hi})[0]){result.message="Target has no registered physics body; wake cannot create a ragdoll";return result;}
        process_=q.process_token;attempted_.push_back(subject.entity);
        try{
            result.wake_attempted=true;native_.call("ACTIVATE_PHYSICS",{subject.entity.lo,subject.entity.hi});
            const auto fresh=qualification_?qualification_():PhysicsImpulseQualification{};
            if(!fresh.verified||fresh.process_token!=subject.process_token||!matches(subject)){
                result.message="Target/process changed after wake; impulse was not sent";return result;
            }
            // Original 3C2B200 jump table: type1 ->59DBB80 ->196DF30 ->
            // body virtual+F8. World coordinates, mass scaled, no propagation.
            // Cell5 is unused by this exact installed wrapper, kept zero.
            result.impulse_attempted=true;
            native_.call("APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS",{subject.entity.lo,subject.entity.hi,1,xy_slot(delta_velocity),fslot(delta_velocity.z),0,0,1,0});
            result.submission=PhysicsImpulseSubmission::Submitted;
            result.message="One wake and mass-scaled world impulse invoked; physical motion still requires readback";
        }catch(...){result.submission=PhysicsImpulseSubmission::Unknown;result.message="Physics invocation outcome uncertain; do not resend";}
        return result;
    }
private:
    NativePort& native_;std::function<PhysicsImpulseQualification()> qualification_;
    std::uint64_t process_{},correlation_{};std::vector<Entity> attempted_;
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    bool matches(const PhysicsImpulseSubject& s){return native_.call("DOES_ENTITY_EXIST",{s.entity.lo,s.entity.hi})[0]&&native_.call("GET_ENTITY_MODEL",{s.entity.lo,s.entity.hi})[0]==s.model;}
};
}
