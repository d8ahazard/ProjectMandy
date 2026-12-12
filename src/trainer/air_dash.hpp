// Original bounded horizontal burst. No position/camera/gravity/collision state
// is acquired, and an uncertain one-shot velocity is never automatically retried.
#pragma once
#include "super_jump.hpp"

namespace mandy {
using AirDashSubmission=SuperJumpSubmission;
struct AirDashState {SuperJumpState actor{};Vec3 direction{};};
struct AirDashResult {bool ok{};std::string message;std::optional<AirDashSubmission> submission;};
// Near the top of a jump and on the way down the game can report only the
// jumping flag with no rising speed, so any of the three counts as airborne.
inline bool air_dash_eligible(const SuperJumpState&s){return super_jump_eligible(s)&&(s.airborne||s.jumping||s.falling)&&std::abs(s.velocity.z)<=40.f;}
// Enabling the powers kit enables dash once; manual changes are not polled over.
class AirDashKitActivation {
 bool armed_{},qualified_{};
public:
 std::optional<bool> update(bool armed,bool qualified){
  const bool changed=armed!=armed_||(armed&&qualified!=qualified_);armed_=armed;qualified_=qualified;
  if(!changed)return {};return armed&&qualified;
 }
};
class AirDashPort {
public:
    virtual ~AirDashPort()=default;
    virtual std::string blocked()const=0;
    virtual std::optional<AirDashState> current()=0;
    virtual AirDashSubmission dash(const AirDashState&,float horizontal_speed)=0;
};
// HUD readiness uses the same qualified read port as dispatch, never a new
// guessed native. It neither spends a dash nor changes physics.
inline bool air_dash_hint_ready(AirDashPort& port,bool enabled,bool spent,Entity actor,std::uint64_t model,std::uint64_t process){
    if(!enabled||spent||!actor||!model||!process)return false;
    try{
        if(!port.blocked().empty())return false;
        const auto state=port.current();
        return state&&state->actor.actor.lo==actor.lo&&state->actor.actor.hi==actor.hi&&state->actor.model==model&&state->actor.process==process&&air_dash_eligible(state->actor);
    }catch(...){return false;}
}
class AirDashController {
public:
    explicit AirDashController(AirDashPort& port):port_(port){}
    void set_enabled(bool on){enabled_=on;message_=on?"Air dash enabled; jump, then request one dash":"Air dash off";}
    bool enabled()const{return enabled_;}
    const std::string& message()const{return message_;}
    std::optional<AirDashSubmission> last_submission()const{return last_;}
    bool awaiting_landing()const{return spent_;}
    std::uint64_t dashes()const{return dashes_;}
    // Dashes allowed between landings; each press is its own intent.
    void set_max_dashes(unsigned count){max_dashes_=std::clamp(count,1u,10u);}
    unsigned remaining()const{return spent_?0u:max_dashes_-std::min(used_,max_dashes_);}
    AirDashResult request(std::uint64_t now,bool allowed=true){
        if(!enabled_)return result(false,"Enable air dash first");
        if(!allowed)return result(false,"Air dash waits until gameplay controls are available");
        if(attempted_&&(now<attempt_at_||now-attempt_at_<cooldown_ms))return result(false,"Air dash is cooling down");
        bool entered=false;
        try{
            if(const auto why=port_.blocked();!why.empty())return result(false,why);
            const auto state=port_.current();
            if(!state||!super_jump_eligible(state->actor))return result(false,"A valid on-foot player is required");
            if(actor_&&!super_jump_same(*actor_,state->actor)){actor_=state->actor;spent_=true;grounded_=0;return result(false,"Player changed; land before using air dash");}
            if(!actor_)actor_=state->actor;
            if(!air_dash_eligible(state->actor))return result(false,"Jump first; air dash preserves vertical motion and refuses extreme falling speed");
            if(spent_)return result(false,"No air dashes left; land to get them back");
            // Count the intent before entering any setter. Disable/re-enable,
            // an exception or a changed result cannot replay this airborne burst.
            ++used_;spent_=used_>=max_dashes_;attempted_=true;attempt_at_=now;grounded_=0;last_=AirDashSubmission::Unknown;entered=true;
            last_=port_.dash(*state,20.f);
            if(*last_!=AirDashSubmission::NotSubmitted)++dashes_;
            switch(*last_){
                case AirDashSubmission::NotSubmitted:--used_;spent_=used_>=max_dashes_;return result(false,"Dash changed before dispatch; no velocity request submitted",last_);
                case AirDashSubmission::Submitted:return result(true,"Horizontal dash requested ("+std::to_string(remaining())+" left before landing)",last_);
                case AirDashSubmission::Unknown:spent_=true;return result(false,"Dash outcome unknown; no more dashes before landing",last_);
            }
        }catch(...){if(entered)spent_=true;return result(false,"Dash observation/submission failed; no automatic retry",entered?last_:std::optional{AirDashSubmission::NotSubmitted});}
        return result(false,"Dash unavailable");
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!enabled_||(!spent_&&!used_))return; // disabled and unused states do zero work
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
            if(++grounded_>=2){spent_=false;used_=0;grounded_=0;message_="Landed; ready for the next jump and dash";}
        }catch(...){grounded_=0;}
    }
private:
    static constexpr std::uint64_t cooldown_ms=250;
    AirDashPort& port_;bool enabled_{},spent_{},attempted_{},polled_{};unsigned grounded_{},used_{},max_dashes_{5};
    std::uint64_t attempt_at_{},poll_at_{},dashes_{};std::optional<SuperJumpState> actor_;std::optional<AirDashSubmission> last_;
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
        try{
            const std::initializer_list<std::uint64_t> args{expected.actor.actor.lo,expected.actor.actor.hi,xy_slot(desired),fslot(desired.z)};
            if(!native_.checked_calls_available()){native_.call("SET_ENTITY_VELOCITY",args);return AirDashSubmission::Submitted;}
            switch(native_.checked_call("SET_ENTITY_VELOCITY",args).state){
                case NativeCallState::Returned:return AirDashSubmission::Submitted;
                case NativeCallState::NotSubmitted:return AirDashSubmission::NotSubmitted;
                default:return AirDashSubmission::Unknown; // may have partly run; never re-sent
            }
        }
        catch(...){return AirDashSubmission::Unknown;}
    }
private:
    NativePort& native_;Profile profile_;NativeSuperJumpPort state_;
    AirDashQualification qualified()const{return profile_?profile_():AirDashQualification{};}
};
}
