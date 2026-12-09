// Original one-shot augmentation of a real, observed on-foot jump. It owns no
// freeze, collision, camera, gravity, input or persistent engine setting.
#pragma once
#include "host_abi.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string>

namespace mandy {
enum class SuperJumpSubmission {NotSubmitted,Submitted,Unknown};
struct SuperJumpState {
    Entity actor{};std::uint64_t model{},process{};Vec3 velocity{};
    bool airborne{},jumping{},falling{},vehicle{},frozen{},dead{},ragdoll{};
};
inline bool super_jump_same(const SuperJumpState&a,const SuperJumpState&b){return a.process==b.process&&a.model==b.model&&a.actor.lo==b.actor.lo&&a.actor.hi==b.actor.hi;}
inline bool super_jump_velocity(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::abs(v.x)<=80&&std::abs(v.y)<=80&&std::abs(v.z)<=80;}
inline bool super_jump_eligible(const SuperJumpState&s){return s.actor&&s.model&&s.process&&super_jump_velocity(s.velocity)&&!s.vehicle&&!s.frozen&&!s.dead&&!s.ragdoll;}
class SuperJumpPort {
public:
    virtual ~SuperJumpPort()=default;
    virtual std::string blocked()const=0;
    virtual std::optional<SuperJumpState> current()=0;
    virtual SuperJumpSubmission boost(const SuperJumpState&,float vertical_speed)=0;
};
class SuperJumpController {
public:
    explicit SuperJumpController(SuperJumpPort& port):port_(port){}
    bool enabled()const{return enabled_;}
    const std::string& message()const{return message_;}
    std::optional<SuperJumpSubmission> last_submission()const{return last_;}
    void set_enabled(bool value){
        if(value==enabled_)return;enabled_=value;reset();
        message_=value?"Ready after landing; use the normal jump button":last_==SuperJumpSubmission::Unknown?"Off; previous boost outcome is unknown and will not be retried":"Off";
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!enabled_)return; // no qualification lookup or native reads when off
        if(!allowed){reset();message_="Waiting until gameplay controls are available";return;}
        if(polled_&&now>=polled_at_&&now-polled_at_<20)return;
        const bool gap=polled_&&(now<polled_at_||now-polled_at_>250);
        polled_=true;polled_at_=now;
        if(gap){actor_.reset();grounded_=0;ready_=false;}
        try{
            if(const auto reason=port_.blocked();!reason.empty()){actor_.reset();grounded_=0;ready_=false;message_=reason;return;}
            const auto state=port_.current();
            if(!state||!super_jump_eligible(*state)){actor_.reset();grounded_=0;ready_=false;message_="Waiting for a valid on-foot player";return;}
            if(!actor_||!super_jump_same(*actor_,*state)){actor_=*state;grounded_=0;ready_=false;}
            const bool settled=!state->airborne&&!state->jumping&&!state->falling&&std::abs(state->velocity.z)<.5f;
            if(settled){
                grounded_=std::min(grounded_+1u,2u);ready_=grounded_==2;
                message_=ready_?"Ready; use the normal jump button":"Confirming grounded player";return;
            }
            grounded_=0;
            if(!state->airborne){return;} // jump anticipation may still be grounded
            const bool fresh=ready_;ready_=false; // spend transition before any call
            if(!fresh||!state->jumping||state->falling||state->velocity.z<=0||state->velocity.z>=12.f){message_="Waiting for the next grounded jump";return;}
            last_=SuperJumpSubmission::Unknown; // no retry if a port throws
            last_=port_.boost(*state,12.f);
            switch(*last_){
                case SuperJumpSubmission::NotSubmitted:message_="Jump changed before dispatch; no boost submitted";break;
                case SuperJumpSubmission::Submitted:message_="One jump boost requested; physical effect unverified";break;
                case SuperJumpSubmission::Unknown:message_="Jump boost outcome unknown; no retry during this jump";break;
            }
        }catch(...){actor_.reset();grounded_=0;ready_=false;message_="Jump observation/submission failed; wait for a fresh landing";}
    }
private:
    SuperJumpPort& port_;bool enabled_{},ready_{},polled_{};unsigned grounded_{};std::uint64_t polled_at_{};
    std::optional<SuperJumpState> actor_;std::optional<SuperJumpSubmission> last_;std::string message_{"Off"};
    void reset(){actor_.reset();grounded_=0;ready_=false;polled_=false;}
};
struct SuperJumpQualification {std::uint64_t process_token{};bool qualified{},host_ready{};};
class NativeSuperJumpPort final:public SuperJumpPort {
public:
    using Profile=std::function<SuperJumpQualification()>;
    NativeSuperJumpPort(NativePort& port,Profile profile):port_(port),profile_(std::move(profile)){}
    std::string blocked()const override {
        const auto q=profile();
        if(!q.process_token||!q.qualified||!q.host_ready)return "Super jump requires current-process jump/velocity qualification and an unblocked host";
        for(const auto* name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_VEHICLE_PED_IS_USING","_IS_ENTITY_FROZEN","IS_ENTITY_DEAD","IS_PED_RAGDOLL","IS_ENTITY_IN_AIR","IS_PED_JUMPING","IS_PED_FALLING","GET_ENTITY_SPEED_VECTOR","SET_ENTITY_VELOCITY"})
            if(!port_.available(name))return "A qualified jump native is unavailable";
        return {};
    }
    std::optional<SuperJumpState> current()override {
        if(!blocked().empty())return {};
        const auto q=profile();SuperJumpState s;s.process=q.process_token;
        s.actor=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));const auto e=s.actor;
        if(!e||!(port_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255))return {};
        s.model=port_.call("GET_ENTITY_MODEL",{e.lo,e.hi})[0];
        s.vehicle=static_cast<bool>(slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{e.lo,e.hi,0})));
        s.frozen=(port_.call("_IS_ENTITY_FROZEN",{e.lo,e.hi})[0]&255)!=0;
        s.dead=(port_.call("IS_ENTITY_DEAD",{e.lo,e.hi})[0]&255)!=0;
        s.ragdoll=(port_.call("IS_PED_RAGDOLL",{e.lo,e.hi})[0]&255)!=0;
        s.airborne=(port_.call("IS_ENTITY_IN_AIR",{e.lo,e.hi})[0]&255)!=0;
        s.jumping=(port_.call("IS_PED_JUMPING",{e.lo,e.hi})[0]&255)!=0;
        s.falling=(port_.call("IS_PED_FALLING",{e.lo,e.hi})[0]&255)!=0;
        // false returns world velocity; true rotates into the actor's axes.
        s.velocity=slot_value<Vec3>(port_.call("GET_ENTITY_SPEED_VECTOR",{e.lo,e.hi,0}));
        const auto actor=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(actor.lo!=e.lo||actor.hi!=e.hi||profile().process_token!=s.process||port_.call("GET_ENTITY_MODEL",{e.lo,e.hi})[0]!=s.model)return {};
        return s;
    }
    SuperJumpSubmission boost(const SuperJumpState& expected,float vertical_speed)override {
        Vec3 desired{};
        try{
            if(!std::isfinite(vertical_speed)||vertical_speed<8||vertical_speed>18)return SuperJumpSubmission::NotSubmitted;
            const auto now=current();
            if(!now||!super_jump_same(*now,expected)||!super_jump_eligible(*now)||!now->airborne||!now->jumping||now->falling||now->velocity.z<=0||now->velocity.z>=vertical_speed)return SuperJumpSubmission::NotSubmitted;
            desired={now->velocity.x,now->velocity.y,vertical_speed}; // fresh XY, never stale sampled movement
        }catch(...){return SuperJumpSubmission::NotSubmitted;}
        try{port_.call("SET_ENTITY_VELOCITY",{expected.actor.lo,expected.actor.hi,xy_slot(desired),fslot(desired.z)});}
        catch(...){return SuperJumpSubmission::Unknown;}
        return SuperJumpSubmission::Submitted;
    }
private:
    NativePort& port_;Profile profile_;
    SuperJumpQualification profile()const{return profile_?profile_():SuperJumpQualification{};}
};
}
