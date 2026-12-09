// Original bounded horizontal burst. No position/camera/gravity/collision state
// is acquired, and an uncertain one-shot velocity is never automatically retried.
#pragma once
#include "super_jump.hpp"

namespace mandy {
using AirDashSubmission=SuperJumpSubmission;
struct AirDashState {SuperJumpState actor{};Vec3 direction{};};
struct AirDashResult {bool ok{};std::string message;std::optional<AirDashSubmission> submission;};
inline bool air_dash_eligible(const SuperJumpState&s){return super_jump_eligible(s)&&s.airborne&&std::abs(s.velocity.z)<=25.f;}
class AirDashPort {
public:
    virtual ~AirDashPort()=default;
    virtual std::string blocked()const=0;
    virtual std::optional<AirDashState> current()=0;
    virtual AirDashSubmission dash(const AirDashState&,float horizontal_speed)=0;
};
class AirDashController {
public:
    explicit AirDashController(AirDashPort& port):port_(port){}
    void set_enabled(bool on){enabled_=on;message_=on?"Air dash enabled; jump, then request one dash":"Air dash off";}
    bool enabled()const{return enabled_;}
    const std::string& message()const{return message_;}
    std::optional<AirDashSubmission> last_submission()const{return last_;}
    bool awaiting_landing()const{return spent_;}
    AirDashResult request(std::uint64_t now,bool allowed=true){
        if(!enabled_)return result(false,"Enable air dash first");
        if(!allowed)return result(false,"Air dash waits until gameplay controls are available");
        if(attempted_&&(now<attempt_at_||now-attempt_at_<750))return result(false,"Air dash is cooling down");
        bool entered=false;
        try{
            if(const auto why=port_.blocked();!why.empty())return result(false,why);
            const auto state=port_.current();
            if(!state||!super_jump_eligible(state->actor))return result(false,"A valid on-foot player is required");
            if(actor_&&!super_jump_same(*actor_,state->actor)){actor_=state->actor;spent_=true;grounded_=0;return result(false,"Player changed; land before using air dash");}
            if(!actor_)actor_=state->actor;
            if(!air_dash_eligible(state->actor))return result(false,"Jump first; air dash preserves vertical motion and refuses extreme falling speed");
            if(spent_)return result(false,"One air dash per jump; land before using it again");
            // Spend the intent before entering any setter. Disable/re-enable,
            // an exception or a changed result cannot replay this airborne burst.
            spent_=attempted_=true;attempt_at_=now;grounded_=0;last_=AirDashSubmission::Unknown;entered=true;
            last_=port_.dash(*state,20.f);
            switch(*last_){
                case AirDashSubmission::NotSubmitted:return result(false,"Dash changed before dispatch; no velocity request submitted",last_);
                case AirDashSubmission::Submitted:return result(true,"One horizontal dash requested; physical effect unverified",last_);
                case AirDashSubmission::Unknown:return result(false,"Dash outcome unknown; no retry before landing",last_);
            }
        }catch(...){return result(false,"Dash observation/submission failed; no automatic retry",entered?last_:std::optional{AirDashSubmission::NotSubmitted});}
        return result(false,"Dash unavailable");
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!enabled_||!spent_)return; // disabled and ready idle states do zero work
        if(!allowed){grounded_=0;return;}
        if(polled_&&now>=poll_at_&&now-poll_at_<50)return;
        if(polled_&&(now<poll_at_||now-poll_at_>250))grounded_=0;
        polled_=true;poll_at_=now;
        try{
            if(!port_.blocked().empty()){grounded_=0;return;}
            const auto state=port_.current();
            if(!state||!super_jump_eligible(state->actor)){grounded_=0;return;}
            if(!actor_||!super_jump_same(*actor_,state->actor)){actor_=state->actor;grounded_=0;return;}
            const auto&s=state->actor;
            if(s.airborne||s.jumping||s.falling||std::abs(s.velocity.z)>=.5f){grounded_=0;return;}
            if(++grounded_>=2){spent_=false;grounded_=0;message_="Landed; ready for the next jump and dash";}
        }catch(...){grounded_=0;}
    }
private:
    AirDashPort& port_;bool enabled_{},spent_{},attempted_{},polled_{};unsigned grounded_{};
    std::uint64_t attempt_at_{},poll_at_{};std::optional<SuperJumpState> actor_;std::optional<AirDashSubmission> last_;
    std::string message_{"Air dash off"};
    AirDashResult result(bool ok,std::string text,std::optional<AirDashSubmission> submission={}){message_=std::move(text);return {ok,message_,submission};}
};
struct AirDashQualification {std::uint64_t process_token{};bool jump_velocity{},rendered_view{},host_ready{};};
class NativeAirDashPort final:public AirDashPort {
public:
    using Profile=std::function<AirDashQualification()>;
    NativeAirDashPort(NativePort& native,Profile profile):native_(native),profile_(std::move(profile)),state_(native,[this]{const auto q=qualified();return SuperJumpQualification{q.process_token,q.jump_velocity,q.host_ready};}){}
    std::string blocked()const override {
        const auto q=qualified();
        if(!q.rendered_view||!native_.available("GET_FINAL_RENDERED_CAM_ROT"))return "Air dash requires the qualified displayed-camera rotation";
        return state_.blocked();
    }
    std::optional<AirDashState> current()override {
        if(!blocked().empty())return {};
        const auto actor=state_.current();if(!actor)return {};
        const auto rotation=slot_value<Vec3>(native_.call("GET_FINAL_RENDERED_CAM_ROT",{2}));
        if(!std::isfinite(rotation.z))return {};
        // Native yaw is radians. Pitch never injects vertical thrust.
        return AirDashState{*actor,{-std::sin(rotation.z),std::cos(rotation.z),0}};
    }
    AirDashSubmission dash(const AirDashState& expected,float speed)override {
        Vec3 desired{};
        try{
            if(!std::isfinite(speed)||speed<1||speed>25||!std::isfinite(expected.direction.x)||!std::isfinite(expected.direction.y)||
               expected.direction.z!=0||std::abs(expected.direction.x*expected.direction.x+expected.direction.y*expected.direction.y-1.f)>.001f||!blocked().empty())return AirDashSubmission::NotSubmitted;
            const auto actor=state_.current();
            if(!actor||!super_jump_same(*actor,expected.actor)||!air_dash_eligible(*actor))return AirDashSubmission::NotSubmitted;
            desired={expected.direction.x*speed,expected.direction.y*speed,actor->velocity.z};
        }catch(...){return AirDashSubmission::NotSubmitted;}
        try{native_.call("SET_ENTITY_VELOCITY",{expected.actor.actor.lo,expected.actor.actor.hi,xy_slot(desired),fslot(desired.z)});}
        catch(...){return AirDashSubmission::Unknown;}
        return AirDashSubmission::Submitted;
    }
private:
    NativePort& native_;Profile profile_;NativeSuperJumpPort state_;
    AirDashQualification qualified()const{return profile_?profile_():AirDashQualification{};}
};
}
