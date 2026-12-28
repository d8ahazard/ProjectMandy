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
// A normal jump reports the jumping flag and rising speed while the in-air
// flag can still read false, so either counts as leaving the ground.
inline bool super_jump_in_flight(const SuperJumpState&s){return s.airborne||(s.jumping&&s.velocity.z>.5f);}
class SuperJumpPort {
public:
    virtual ~SuperJumpPort()=default;
    virtual std::string blocked()const=0;
    virtual std::optional<SuperJumpState> current()=0;
    virtual SuperJumpSubmission boost(const SuperJumpState&,float vertical_speed)=0;
    // A follow-up lift during the same takeoff; the jump flag may already be gone.
    virtual SuperJumpSubmission lift(const SuperJumpState& expected,float vertical_speed){return boost(expected,vertical_speed);}
    // Hold-to-rise step at `now_ms`.
    virtual SuperJumpSubmission climb(const SuperJumpState& expected,float vertical_speed,std::uint64_t now_ms){(void)now_ms;return lift(expected,vertical_speed);}
    // A launch step the port is still waiting to send; the speed readback
    // alone does not prove the game carries the boost.
    virtual bool lift_pending()const{return false;}
    // Gravity off for the held climb only; `on=false` must always be sent
    // back for an actor that was switched. Returns whether the write was sent.
    virtual bool float_climb(Entity,bool on){(void)on;return false;}
};
class SuperJumpController {
public:
    explicit SuperJumpController(SuperJumpPort& port):port_(port){}
    static constexpr float min_speed=8.f,max_speed=30.f;
    bool enabled()const{return enabled_;}
    const std::string& message()const{return message_;}
    std::optional<SuperJumpSubmission> last_submission()const{return last_;}
    // Counts submitted or uncertain boosts so a caller can follow each launch.
    std::uint64_t boosts()const{return boosts_;}
    // Last takeoff decision, numbered so a caller can log each one once.
    const std::string& last_takeoff()const{return takeoff_;}
    std::uint64_t takeoffs()const{return takeoffs_;}
    float speed()const{return speed_;}
    void set_speed(float value){if(std::isfinite(value))speed_=std::clamp(value,min_speed,max_speed);}
    // Holding jump after a boosted takeoff keeps rising at the launch speed for
    // up to this long; zero turns hold-to-rise off.
    void set_max_rise(float seconds){if(std::isfinite(seconds))max_rise_ms_=static_cast<std::uint64_t>(std::clamp(seconds,0.f,10.f)*1000.f);}
    bool rising()const{return thrusting_;}
    // Hand the player to another mover (flight); the next takeoff starts fresh.
    void stop_rise(){lift_until_=rise_open_until_=0;stop_thrust();ready_=false;}
    void set_float(bool on){float_=on;if(!on)stop_float();}
    bool floating()const{return floating_.has_value();}
    void set_enabled(bool value){
        if(value==enabled_)return;enabled_=value;reset();
        message_=value?"Ready after landing; use the normal jump button":last_==SuperJumpSubmission::Unknown?"Off; previous boost outcome is unknown and will not be retried":"Off";
    }
    void advance(std::uint64_t now,bool allowed=true,bool jump_held=false){
        if(!enabled_)return; // no qualification lookup or native reads when off
        if(!allowed){reset();message_="Waiting until gameplay controls are available";return;}
        if(polled_&&now>=polled_at_&&now-polled_at_<20)return;
        const bool gap=polled_&&(now<polled_at_||now-polled_at_>250);
        polled_=true;polled_at_=now;
        if(gap){actor_.reset();grounded_=0;ready_=false;lift_until_=rise_open_until_=0;stop_thrust();}
        try{
            if(const auto reason=port_.blocked();!reason.empty()){actor_.reset();grounded_=0;ready_=false;lift_until_=rise_open_until_=0;stop_thrust();message_=reason;return;}
            const auto state=port_.current();
            if(!state||!super_jump_eligible(*state)){actor_.reset();grounded_=0;ready_=false;lift_until_=rise_open_until_=0;stop_thrust();message_="Waiting for a valid on-foot player";return;}
            if(!actor_||!super_jump_same(*actor_,*state)){actor_=*state;grounded_=0;ready_=false;lift_until_=rise_open_until_=0;stop_thrust();}
            const bool settled=!state->airborne&&!state->jumping&&!state->falling&&std::abs(state->velocity.z)<.5f;
            // The game's jump overwrites a single velocity write. Each update
            // re-reads the player and re-sends the lift until the game carries
            // it, the player lands, or the window closes.
            if(jump_held)held_at_=now;
            // A hold that registers a few updates after the boost still climbs.
            if(!thrusting_&&jump_held&&now<rise_open_until_&&(!settled||now<boost_at_+climb_grace_ms)){
                rise_open_until_=0;thrusting_=true;thrust_until_=boost_at_+max_rise_ms_;lift_until_=thrust_until_;climb_at_=boost_at_;unknown_climbs_=0;
                if(float_){floating_=state->actor;float_at_=now;try{if(!port_.float_climb(state->actor,true))floating_.reset();}catch(...){}}
            }
            if(lift_until_){
                lift_peak_=std::max(lift_peak_,state->velocity.z);
                // Takeoff frames can still read as grounded, so a landing only
                // ends the climb after a short grace period.
                if(thrusting_){
                    // A single still reading also happens mid-air when the
                    // game changes the body's task; a landing stays still.
                    if(!settled)still_since_=0;else if(!still_since_)still_since_=now;
                    const bool landed=settled&&now>=climb_at_+climb_grace_ms&&now-still_since_>=still_ms;
                    const bool released=now-held_at_>=release_ms;
                    if(released||now>=thrust_until_||landed){
                        stop_thrust();lift_until_=rise_open_until_=0;
                        note("Rise ended "+std::string(released?"when jump was released":landed?"on landing":"at the hold time limit")+", rising at "+std::to_string(state->velocity.z)+" m/s after "+std::to_string(lift_updates_)+" updates");
                    }else{
                        // The game turns gravity back on when the jump hands over
                        // to falling, so a floating climb restates it.
                        if(floating_&&now>=float_at_+gravity_ms){float_at_=now;try{port_.float_climb(*floating_,true);}catch(...){}}
                        ++lift_updates_;SuperJumpSubmission sent=SuperJumpSubmission::Unknown;
                        try{sent=port_.climb(*state,speed_,now);}catch(...){}
                        // Each step re-reads the player and only restates a speed,
                        // so a lone deferred step is safe to follow with the next.
                        unknown_climbs_=sent==SuperJumpSubmission::Unknown?unknown_climbs_+1:0;
                        if(sent==SuperJumpSubmission::NotSubmitted||unknown_climbs_>=max_unknown_climbs){stop_thrust();lift_until_=0;note(sent==SuperJumpSubmission::Unknown?"Rise outcomes stayed unknown; stopped":"Rise refused by a changed player state; stopped");}
                        return;
                    }
                }
                else if(state->velocity.z>=speed_*.7f&&!port_.lift_pending()){lift_until_=0;stop_thrust();note("The game kept the boost: rising at "+std::to_string(state->velocity.z)+" m/s after "+std::to_string(lift_updates_)+" lift updates");}
                else if(settled||now>=lift_until_){lift_until_=0;stop_thrust();note("Lift ended "+std::string(settled?"on landing":"after 1 s")+"; peak rising speed "+std::to_string(lift_peak_)+" m/s after "+std::to_string(lift_updates_)+" lift updates");}
                else{
                    ++lift_updates_;SuperJumpSubmission sent=SuperJumpSubmission::Unknown;
                    try{sent=port_.lift(*state,speed_);}catch(...){}
                    if(sent!=SuperJumpSubmission::Submitted){lift_until_=0;stop_thrust();note(sent==SuperJumpSubmission::Unknown?"Lift outcome unknown; stopped without retry":"Lift refused by a changed player state; stopped");}
                    return;
                }
            }
            if(settled){
                if(now>=boost_at_+climb_grace_ms)rise_open_until_=0;
                air_=false;grounded_=std::min(grounded_+1u,2u);ready_=grounded_==2;
                message_=ready_?"Ready; use the normal jump button":"Confirming grounded player";return;
            }
            grounded_=0;
            if(!super_jump_in_flight(*state))return; // jump anticipation may still be grounded
            const bool first_air=!air_;air_=true;
            const bool fresh=ready_;ready_=false; // spend transition before any call
            // The jump animation reports zero vertical speed; only a descent is refused.
            if(!fresh||!state->jumping||state->falling||state->velocity.z< -.5f||state->velocity.z>=speed_){
                if(!fresh&&first_air)note("Takeoff before the landing was confirmed (two still ground checks); no boost");
                else if(fresh)note("Takeoff skipped: jumping="+std::string(state->jumping?"yes":"no")+", falling="+std::string(state->falling?"yes":"no")+", rising at "+std::to_string(state->velocity.z)+" m/s");
                message_="Waiting for the next grounded jump";return;
            }
            last_=SuperJumpSubmission::Unknown; // no retry if a port throws
            ++boosts_;
            last_=port_.boost(*state,speed_);
            if(*last_==SuperJumpSubmission::NotSubmitted)--boosts_;
            else if(*last_==SuperJumpSubmission::Submitted){
                lift_until_=now+lift_window_ms;lift_updates_=0;lift_peak_=state->velocity.z;boost_at_=now;unknown_climbs_=0;
                thrusting_=jump_held&&max_rise_ms_>0;rise_open_until_=!thrusting_&&max_rise_ms_>0?now+lift_window_ms:0;
                if(thrusting_){
                    thrust_until_=now+max_rise_ms_;lift_until_=thrust_until_;climb_at_=now;
                    // Remember the actor before the call: an uncertain write is still undone.
                    if(float_){floating_=state->actor;float_at_=now;try{if(!port_.float_climb(state->actor,true))floating_.reset();}catch(...){}}
                }
            }
            note(*last_==SuperJumpSubmission::NotSubmitted?"Takeoff changed before the boost; nothing sent":"Boost to "+std::to_string(static_cast<int>(speed_))+" m/s requested at takeoff");
            switch(*last_){
                case SuperJumpSubmission::NotSubmitted:message_="Jump changed before dispatch; no boost submitted";break;
                case SuperJumpSubmission::Submitted:message_="One jump boost requested; physical effect unverified";break;
                case SuperJumpSubmission::Unknown:message_="Jump boost outcome unknown; no retry during this jump";break;
            }
        }catch(...){actor_.reset();grounded_=0;ready_=false;lift_until_=rise_open_until_=0;stop_thrust();message_="Jump observation/submission failed; wait for a fresh landing";}
    }
private:
    // The jump animation can ignore velocity for about half a second before
    // physics takes over, later on uneven ground.
    static constexpr std::uint64_t climb_grace_ms=150,lift_window_ms=1000,release_ms=120,still_ms=100,gravity_ms=500;
    static constexpr unsigned max_unknown_climbs=3;
    std::uint64_t held_at_{},boost_at_{},rise_open_until_{},still_since_{},float_at_{};unsigned unknown_climbs_{};
    SuperJumpPort& port_;bool enabled_{},ready_{},polled_{},air_{};unsigned grounded_{};std::uint64_t polled_at_{},boosts_{},takeoffs_{},lift_until_{},thrust_until_{},climb_at_{},max_rise_ms_{3000};unsigned lift_updates_{};float speed_{20.f},lift_peak_{};bool thrusting_{};std::string takeoff_;
    void note(std::string text){takeoff_=std::move(text);++takeoffs_;}
    bool float_{};std::optional<Entity> floating_;
    void stop_float(){if(floating_){const auto actor=*floating_;floating_.reset();try{port_.float_climb(actor,false);}catch(...){}}}
    void stop_thrust(){thrusting_=false;still_since_=0;stop_float();}
    std::optional<SuperJumpState> actor_;std::optional<SuperJumpSubmission> last_;std::string message_{"Off"};
    void reset(){actor_.reset();grounded_=0;ready_=false;polled_=false;air_=false;lift_until_=rise_open_until_=0;stop_thrust();}
};
// Owns player invincibility from a powered launch until the same player has
// stood still on the ground for a moment. There is no invincibility getter in
// this build, so an already protected player (trainer Invincible) is never
// switched off here.
class LandingProtection {
public:
    using Setter=std::function<bool(Entity,bool)>;
    static constexpr std::uint64_t settle_ms=400,limit_ms=30000;
    // `steady(actor,true)` keeps the player out of ragdoll for the flight and
    // applies even when the trainer already makes the player invincible.
    explicit LandingProtection(Setter set,Setter steady={}):set_(std::move(set)),steady_(std::move(steady)){}
    bool active()const{return actor_.has_value();}
    const std::string& message()const{return message_;}
    void begin(const SuperJumpState& actor,std::uint64_t now,bool already_protected){
        if(actor_&&super_jump_same(*actor_,actor)){until_=now+limit_ms;settled_at_=0;return;}
        release(already_protected);
        bool invincible=false,steady=false;
        if(!already_protected)try{invincible=set_(actor.actor,true);}catch(...){}
        if(steady_)try{steady=steady_(actor.actor,true);}catch(...){}
        if(!invincible&&!steady){message_=already_protected?"Already invincible; landing left to the trainer setting":"Landing protection was refused";return;}
        actor_=actor;owns_invincible_=invincible;owns_steady_=steady;until_=now+limit_ms;settled_at_=0;
        message_=invincible?"Protected until landing":"Kept out of ragdoll until landing; invincibility left to the trainer setting";
    }
    void advance(const std::optional<SuperJumpState>& state,std::uint64_t now,bool already_protected){
        if(!actor_)return;
        if(now>=until_){release(already_protected);message_="Landing protection reached its 30 s limit";return;}
        if(!state)return;
        if(!super_jump_same(*state,*actor_)){actor_.reset();message_="Player changed during the jump; protection dropped with that body";return;}
        const bool still=!state->airborne&&!state->jumping&&!state->falling&&!state->ragdoll&&std::abs(state->velocity.z)<.5f;
        if(!still){settled_at_=0;return;}
        if(!settled_at_)settled_at_=now;
        if(now-settled_at_>=settle_ms){release(already_protected);message_="Landed; protection released";}
    }
    void release(bool already_protected){
        if(!actor_)return;const auto actor=actor_->actor;actor_.reset();
        if(owns_invincible_&&!already_protected)try{set_(actor,false);}catch(...){}
        if(owns_steady_)try{steady_(actor,false);}catch(...){}
        owns_invincible_=owns_steady_=false;
    }
private:
    Setter set_,steady_;std::optional<SuperJumpState> actor_;std::uint64_t until_{},settled_at_{};bool owns_invincible_{},owns_steady_{};std::string message_{"Idle"};
};
struct SuperJumpQualification {std::uint64_t process_token{};bool qualified{},host_ready{},nudge{};};
class NativeSuperJumpPort final:public SuperJumpPort {
public:
    using Profile=std::function<SuperJumpQualification()>;
    // True when this callback is the game script's own update, when entity
    // update jobs are not running; asking also requests a later one.
    using OwnerTick=std::function<bool()>;
    static constexpr float nudge_metres=.5f;
    NativeSuperJumpPort(NativePort& port,Profile profile,OwnerTick owner_tick={}):port_(port),profile_(std::move(profile)),owner_tick_(std::move(owner_tick)){}
    // Owner ticks seen and coordinate moves sent since the last takeoff.
    unsigned owner_ticks()const{return owner_ticks_;}
    unsigned moves()const{return moves_;}
    bool lift_pending()const override{return lift_pending_;}
    // Horizontal speed the last takeoff launched with.
    Vec3 launch_carry()const{return carry_;}
    // High jump: also move off owner ticks, where the host can abandon a
    // move mid-update. Each abandoned move ends that jump's climb.
    void set_off_owner_moves(bool on){off_owner_=on;}
    void set_forward(float metres_per_second){if(std::isfinite(metres_per_second))forward_=std::clamp(metres_per_second,0.f,15.f);}
    // How a takeoff leaves the animated jump before the boost: a small lift
    // (Lift), the game's own jump task (Task), the speed write alone, or
    // clearing the jump task so falling physics carries the speed (Clear).
    // Impulse pushes the physics body upward (mass scaled) instead of writing
    // the speed, the path force blast uses.
    enum class Launch:int {Lift=0,Task=1,Speed=2,Clear=3,Impulse=4};
    void set_launch(Launch mode){launch_=mode;}
    Launch launch()const{return launch_;}
    bool float_climb(Entity actor,bool on)override{
        if(!port_.available("SET_PED_GRAVITY"))return false;
        return send("SET_PED_GRAVITY",{actor.lo,actor.hi,on?0ull:1ull})!=SuperJumpSubmission::NotSubmitted;
    }
    std::string blocked()const override {
        const auto q=profile();
        if(!q.process_token||!q.qualified||!q.host_ready)return "Super jump requires current-process jump/velocity qualification and an unblocked host";
        if(q.nudge&&(!port_.available("GET_ENTITY_COORDS")||!port_.available("SET_ENTITY_COORDS_NO_OFFSET")))return "The qualified takeoff lift native is unavailable";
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
            if(!std::isfinite(vertical_speed)||vertical_speed<SuperJumpController::min_speed||vertical_speed>SuperJumpController::max_speed)return SuperJumpSubmission::NotSubmitted;
            const auto now=current();
            if(!now||!super_jump_same(*now,expected)||!super_jump_eligible(*now)||!super_jump_in_flight(*now)||!now->jumping||now->falling||now->velocity.z< -.5f||now->velocity.z>=vertical_speed)return SuperJumpSubmission::NotSubmitted;
            desired={now->velocity.x,now->velocity.y,vertical_speed}; // fresh XY, never stale sampled movement
            // A running jump carries extra speed the way the player is already
            // moving; a standing jump stays vertical.
            if(const float moving=std::hypot(desired.x,desired.y);forward_>0&&moving>1.f){
                const float scale=std::min(moving+forward_,30.f)/moving;desired.x*=scale;desired.y*=scale;
            }
            carry_={desired.x,desired.y,0};
        }catch(...){return SuperJumpSubmission::NotSubmitted;}
        try{
            // The animated jump ignores velocity. One small lift, only at
            // takeoff, hands the player to fall physics, which keeps the
            // velocity below. Nothing follows a lift whose outcome is unknown.
            if(launch_==Launch::Task&&port_.available("TASK_JUMP")){
                if(const auto jumped=send("TASK_JUMP",{expected.actor.lo,expected.actor.hi,1});jumped!=SuperJumpSubmission::Submitted)return jumped;
            }
            else if(launch_==Launch::Clear&&port_.available("CLEAR_PED_TASKS_IMMEDIATELY")){
                if(const auto cleared=send("CLEAR_PED_TASKS_IMMEDIATELY",{expected.actor.lo,expected.actor.hi,0,0});cleared!=SuperJumpSubmission::Submitted)return cleared;
            }
            else if(launch_==Launch::Impulse&&port_.available("APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS")){
                // Type 1: world-space, mass-scaled change of velocity.
                const Vec3 push{desired.x-expected.velocity.x,desired.y-expected.velocity.y,desired.z-std::max(expected.velocity.z,0.f)};
                return send("APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS",{expected.actor.lo,expected.actor.hi,1,xy_slot(push),fslot(push.z),0,0,1,0});
            }
            else if(launch_==Launch::Lift&&profile().nudge){
                // Off an owner tick the lift waits for one during the lift window.
                lift_pending_=true;stepped_at_.reset();owner_ticks_=moves_=0;
                if(may_move()){
                    if(const auto lifted=move_up(expected,nudge_metres);lifted!=SuperJumpSubmission::Submitted)return lifted;
                    lift_pending_=false;
                }
            }
            return send("SET_ENTITY_VELOCITY",{expected.actor.lo,expected.actor.hi,xy_slot(desired),fslot(desired.z)});
        }
        catch(...){return SuperJumpSubmission::Unknown;}
    }
    // The animation ignores upward velocity, so with the lift launch the climb
    // also moves the player up by the distance owed since its last move, on
    // owner ticks only. It may fight a fall, unlike the takeoff lift.
    SuperJumpSubmission climb(const SuperJumpState& expected,float vertical_speed,std::uint64_t now_ms)override {
        Vec3 desired{};
        try{
            if(!std::isfinite(vertical_speed)||vertical_speed<SuperJumpController::min_speed||vertical_speed>SuperJumpController::max_speed)return SuperJumpSubmission::NotSubmitted;
            const auto now=current();
            if(!now||!super_jump_same(*now,expected)||!super_jump_eligible(*now))return SuperJumpSubmission::NotSubmitted;
            desired={now->velocity.x,now->velocity.y,vertical_speed};
            // Air drag would bleed off the launch's run; hold it for the climb.
            if(std::hypot(carry_.x,carry_.y)>std::hypot(desired.x,desired.y)){desired.x=carry_.x;desired.y=carry_.y;}
        }catch(...){return SuperJumpSubmission::NotSubmitted;}
        try{
            if(launch_==Launch::Lift&&profile().nudge&&may_move()){
                const float seconds=stepped_at_&&now_ms>*stepped_at_?std::min(static_cast<float>(now_ms-*stepped_at_)/1000.f,max_step_s):.05f;
                const float metres=lift_pending_?std::max(nudge_metres,vertical_speed*seconds):vertical_speed*seconds;
                stepped_at_=now_ms;lift_pending_=false;
                if(const auto moved=move_up(expected,metres);moved!=SuperJumpSubmission::Submitted)return moved;
            }
            return send("SET_ENTITY_VELOCITY",{expected.actor.lo,expected.actor.hi,xy_slot(desired),fslot(desired.z)});
        }
        catch(...){return SuperJumpSubmission::Unknown;}
    }
    SuperJumpSubmission lift(const SuperJumpState& expected,float vertical_speed)override {
        Vec3 desired{};
        try{
            if(!std::isfinite(vertical_speed)||vertical_speed<SuperJumpController::min_speed||vertical_speed>SuperJumpController::max_speed)return SuperJumpSubmission::NotSubmitted;
            const auto now=current();
            if(!now||!super_jump_same(*now,expected)||!super_jump_eligible(*now)||(now->falling&&now->velocity.z<0))return SuperJumpSubmission::NotSubmitted;
            desired={now->velocity.x,now->velocity.y,vertical_speed};
        }catch(...){return SuperJumpSubmission::NotSubmitted;}
        try{
            if(launch_==Launch::Lift&&lift_pending_&&profile().nudge&&may_move()){
                lift_pending_=false;
                if(const auto lifted=move_up(expected,nudge_metres);lifted!=SuperJumpSubmission::Submitted)return lifted;
            }
            return send("SET_ENTITY_VELOCITY",{expected.actor.lo,expected.actor.hi,xy_slot(desired),fslot(desired.z)});
        }
        catch(...){return SuperJumpSubmission::Unknown;}
    }
private:
    // A deferred or failed host call may have partly run; it reads as unknown
    // so the controller stops instead of writing again.
    SuperJumpSubmission send(std::string_view name,std::initializer_list<std::uint64_t> args){
        if(!port_.checked_calls_available()){port_.call(name,args);return SuperJumpSubmission::Submitted;}
        switch(port_.checked_call(name,args).state){
            case NativeCallState::Returned:return SuperJumpSubmission::Submitted;
            case NativeCallState::NotSubmitted:return SuperJumpSubmission::NotSubmitted;
            default:return SuperJumpSubmission::Unknown;
        }
    }
    static constexpr float max_step_s=.25f;
    bool may_move(){
        bool owner=false;
        try{owner=owner_tick_&&owner_tick_();}catch(...){}
        if(owner)++owner_ticks_;
        return owner||off_owner_;
    }
    SuperJumpSubmission move_up(const SuperJumpState& expected,float metres){
        const auto at=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{expected.actor.lo,expected.actor.hi,1}));
        if(!std::isfinite(metres)||metres<=0||metres>10.f||!std::isfinite(at.x)||!std::isfinite(at.y)||!std::isfinite(at.z)||std::abs(at.x)>=100000.f||std::abs(at.y)>=100000.f||std::abs(at.z+metres)>=10000.f)return SuperJumpSubmission::NotSubmitted;
        ++moves_;
        return send("SET_ENTITY_COORDS_NO_OFFSET",{expected.actor.lo,expected.actor.hi,xy_slot(at),fslot(at.z+metres),1,0,0,fslot(-1.f)});
    }
    NativePort& port_;Profile profile_;OwnerTick owner_tick_;float forward_{};Launch launch_{Launch::Lift};Vec3 carry_{};
    bool lift_pending_{},off_owner_{};std::optional<std::uint64_t> stepped_at_;unsigned owner_ticks_{},moves_{};
    SuperJumpQualification profile()const{return profile_?profile_():SuperJumpQualification{};}
};
}
