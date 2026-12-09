// Original bounded airborne velocity control. No gravity, collision, camera,
// freeze or input state is acquired. Neutral input submits no velocity.
#pragma once
#include "super_jump.hpp"

namespace mandy {
using AirSteeringSubmission=SuperJumpSubmission;
struct AirSteeringInput {float forward{},right{},up{};};
struct AirSteeringState {SuperJumpState actor{};Vec3 forward{},right{};};
inline bool air_steering_eligible(const SuperJumpState& s){return super_jump_eligible(s)&&s.airborne&&std::abs(s.velocity.z)<=25.f;}
class AirSteeringPort {
public:
    virtual ~AirSteeringPort()=default;
    virtual std::string blocked()const=0;
    virtual std::optional<AirSteeringState> current()=0;
    virtual AirSteeringSubmission steer(const AirSteeringState&,Vec3)=0;
};
class AirSteeringController {
public:
    explicit AirSteeringController(AirSteeringPort& port):port_(port){}
    void set_enabled(bool on){
        if(enabled_==on)return;
        enabled_=on;active_=polled_=false;actor_.reset();
        message_=on?"Air steering enabled; jump and hold a direction (15-second limit)":"Air steering off";
    }
    bool enabled()const{return enabled_;}
    bool active()const{return active_;}
    const std::string& message()const{return message_;}
    std::optional<AirSteeringSubmission> last_submission()const{return last_;}
    void advance(std::uint64_t now,AirSteeringInput input={},bool allowed=true){
        if(!enabled_)return;
        if(!allowed){if(active_)finish("Air steering stopped after control handoff");return;}
        if(active_&&(now<started_||now-started_>=15000)){finish("Air steering reached its 15-second limit");return;}
        const auto forward=axis(input.forward),right=axis(input.right),up=axis(input.up);
        const bool neutral=forward==0&&right==0&&up==0;
        if(!active_&&neutral)return;
        if(polled_&&now>=polled_at_&&now-polled_at_<50)return;
        if(active_&&polled_&&(now<polled_at_||now-polled_at_>250)){finish("Air steering stopped after a missing gameplay interval");return;}
        polled_=true;polled_at_=now;
        try{
            if(const auto why=port_.blocked();!why.empty()){finish(why);return;}
            const auto state=port_.current();
            if(!state||!air_steering_eligible(state->actor)){finish("Air steering requires an airborne, uninjured on-foot player");return;}
            if(actor_&&!super_jump_same(*actor_,state->actor)){finish("Player changed; air steering stopped");return;}
            if(!active_){actor_=state->actor;active_=true;started_=now;}
            if(neutral){message_="Air steering: neutral input; natural falling continues";return;}
            if(!basis(*state)){finish("Displayed camera direction is unavailable; air steering stopped");return;}
            Vec3 velocity{state->forward.x*forward+state->right.x*right,state->forward.y*forward+state->right.y*right,state->forward.z*forward+up};
            const auto length=std::sqrt(velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z);
            if(!std::isfinite(length)||length<.0001f)return;
            const auto scale=20.f/std::max(1.f,length);velocity={velocity.x*scale,velocity.y*scale,velocity.z*scale};
            // This update is a distinct held-input request. Spend before the
            // setter; an uncertain result disables the entire mode, no retry.
            last_=AirSteeringSubmission::Unknown;
            last_=port_.steer(*state,velocity);
            if(*last_==AirSteeringSubmission::Unknown){finish("Air steering outcome unknown; mode stopped without retry");return;}
            if(*last_==AirSteeringSubmission::NotSubmitted){finish("Air steering changed before dispatch; mode stopped");return;}
            message_="Air steering active; collision and gravity are unchanged";
        }catch(...){finish("Air steering observation/submission failed; mode stopped without retry");}
    }
private:
    AirSteeringPort& port_;bool enabled_{},active_{},polled_{};
    std::uint64_t started_{},polled_at_{};std::optional<SuperJumpState> actor_;
    std::optional<AirSteeringSubmission> last_;std::string message_{"Air steering off"};
    static float axis(float x){return std::isfinite(x)?std::clamp(x,-1.f,1.f):0.f;}
    static float length2(Vec3 v){return v.x*v.x+v.y*v.y+v.z*v.z;}
    static bool basis(const AirSteeringState& s){return super_jump_velocity(s.forward)&&super_jump_velocity(s.right)&&std::abs(length2(s.forward)-1.f)<.001f&&std::abs(length2(s.right)-1.f)<.001f&&std::abs(s.forward.x*s.right.x+s.forward.y*s.right.y+s.forward.z*s.right.z)<.001f;}
    void finish(std::string why){enabled_=active_=polled_=false;actor_.reset();message_=std::move(why);}
};
struct AirSteeringQualification {std::uint64_t process_token{};bool jump_velocity{},rendered_view{},host_ready{};};
class NativeAirSteeringPort final:public AirSteeringPort {
public:
    using Profile=std::function<AirSteeringQualification()>;
    NativeAirSteeringPort(NativePort& native,Profile profile):native_(native),profile_(std::move(profile)),state_(native,[this]{const auto q=qualified();return SuperJumpQualification{q.process_token,q.jump_velocity,q.host_ready};}){}
    std::string blocked()const override{
        if(!qualified().rendered_view||!native_.available("GET_FINAL_RENDERED_CAM_ROT"))return "Air steering requires the qualified displayed-camera rotation";
        return state_.blocked();
    }
    std::optional<AirSteeringState> current()override{
        if(!blocked().empty())return {};
        const auto actor=state_.current();if(!actor)return {};
        const auto rot=slot_value<Vec3>(native_.call("GET_FINAL_RENDERED_CAM_ROT",{2}));
        if(!std::isfinite(rot.x)||!std::isfinite(rot.z))return {};
        return AirSteeringState{*actor,{-std::sin(rot.z)*std::cos(rot.x),std::cos(rot.z)*std::cos(rot.x),std::sin(rot.x)},{std::cos(rot.z),std::sin(rot.z),0}};
    }
    AirSteeringSubmission steer(const AirSteeringState& expected,Vec3 velocity)override{
        try{
            if(!super_jump_velocity(velocity)||velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z>400.01f||!blocked().empty())return AirSteeringSubmission::NotSubmitted;
            const auto actor=state_.current();if(!actor||!super_jump_same(*actor,expected.actor)||!air_steering_eligible(*actor))return AirSteeringSubmission::NotSubmitted;
        }catch(...){return AirSteeringSubmission::NotSubmitted;}
        try{native_.call("SET_ENTITY_VELOCITY",{expected.actor.actor.lo,expected.actor.actor.hi,xy_slot(velocity),fslot(velocity.z)});}
        catch(...){return AirSteeringSubmission::Unknown;}
        return AirSteeringSubmission::Submitted;
    }
private:
    NativePort& native_;Profile profile_;NativeSuperJumpPort state_;
    AirSteeringQualification qualified()const{return profile_?profile_():AirSteeringQualification{};}
};
}
