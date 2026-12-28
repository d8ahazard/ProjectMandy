// Original free flight entered from the air: a quick double press of jump while
// airborne turns gravity off and flies the player along the camera until a
// second double press, a landing, or a changed player.
//
// The game ignores velocity written to an on-foot player, and a position write
// outside the game script's own owner callback can be abandoned by the host
// mid-update (the crash class seen with high jump). Flight therefore steers a
// goal position every step and places the player at it only inside owner
// callbacks; velocity is still written so physics agrees between placements.
#pragma once
#include "super_jump.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace mandy {
struct NeoFlightInput {float forward{},right{};bool rise{},sink{},boost{};};
class NeoFlightPort {
public:
    virtual ~NeoFlightPort()=default;
    virtual std::optional<SuperJumpState> current()=0;
    // Unit camera forward, including pitch.
    virtual std::optional<Vec3> camera_forward()=0;
    virtual std::optional<Vec3> position(Entity)=0;
    virtual std::optional<float> height(Entity)=0;
    virtual SuperJumpSubmission gravity(Entity,bool on)=0;
    virtual SuperJumpSubmission drive(const SuperJumpState&,Vec3 velocity)=0;
    // True only inside the game script's owner callback; asking also requests
    // a later one.
    virtual bool owner_tick(){return false;}
    virtual SuperJumpSubmission place(Entity,Vec3 at){(void)at;return SuperJumpSubmission::NotSubmitted;}
    // Every callback while flying: keeps the game's own walk/sprint/jump from
    // animating the airborne body. Read flight input before calling this.
    virtual void hold_locomotion(){}
    // Once at takeoff: an airborne body pose for the flight, if any.
    virtual void pose(Entity){}
};
class NeoFlightController {
public:
    static constexpr std::uint64_t double_press_ms=350,step_ms=20,report_ms=1000,takeoff_ms=800,clear_ms=2500,lost_ms=2000,gravity_ms=500;
    static constexpr float land_height=1.6f,clear_height=2.5f,max_lag=5.f,level_pitch=.35f;
    explicit NeoFlightController(NeoFlightPort& port):port_(port){}
    bool enabled()const{return enabled_;}
    void set_enabled(bool on){if(on==enabled_)return;enabled_=on;if(!on&&!carry_)stop("flight turned off");message_=on?"Double press jump in the air to fly":"Off";}
    bool flying()const{return actor_.has_value();}
    // Carry: the same owner-placed mover holding a fixed velocity for another
    // power (a held super jump climb, a soft landing). No stick input applies.
    bool carrying()const{return flying()&&carry_.has_value();}
    bool carry(std::uint64_t now,Vec3 velocity){
        if(!super_jump_velocity(velocity)||(flying()&&!carry_))return false;
        if(!flying()&&!start(now))return false;
        carry_=velocity;return true;
    }
    void end_carry(const char* why){if(carry_){carry_.reset();stop(why);}}
    const std::string& message()const{return message_;}
    // Each start, stop and once-a-second report, numbered so a caller logs each once.
    const std::string& note()const{return note_;}
    std::uint64_t notes()const{return notes_;}
    std::uint64_t starts()const{return starts_;}
    std::uint64_t placements()const{return placements_;}
    void set_speed(float value){if(std::isfinite(value))speed_=std::clamp(value,4.f,60.f);}
    void set_boost(float value){if(std::isfinite(value))boost_=std::clamp(value,1.f,5.f);}
    void set_climb(float value){if(std::isfinite(value))climb_=std::clamp(value,2.f,30.f);}
    // A fresh jump press. Returns true when it started or ended flight.
    bool press(std::uint64_t now,bool airborne){
        if(!enabled_)return false;
        const bool second=pressed_at_&&now>=*pressed_at_&&now-*pressed_at_<=double_press_ms;
        if(second)pressed_at_.reset();else pressed_at_=now;
        if(!second)return false;
        if(carry_){carry_.reset();log("Flight taken over from the carried jump");return true;}
        if(flying()){stop("double press");return true;}
        return airborne&&start(now);
    }
    // Start or end flight without the double press (menu and automation).
    bool toggle(std::uint64_t now){if(!enabled_)return false;if(flying()){stop("requested");return true;}return start(now);}
    // Call on every plugin callback: owner callbacks arrive between ordinary
    // ones and must not be lost to the step throttle.
    void advance(std::uint64_t now,bool allowed,NeoFlightInput input){
        if(!actor_)return;
        try{port_.hold_locomotion();}catch(...){}
        bool owner=false;try{owner=port_.owner_tick();}catch(...){}
        if(owner&&goal_){
            SuperJumpSubmission placed=SuperJumpSubmission::Unknown;try{placed=port_.place(actor_->actor,*goal_);}catch(...){}
            if(placed==SuperJumpSubmission::Unknown){stop("placement outcome unknown");return;}
            if(placed==SuperJumpSubmission::Submitted){++placements_;++placed_this_report_;}
        }
        if(stepped_at_&&now>=stepped_at_&&now-stepped_at_<step_ms)return;
        const float seconds=stepped_at_&&now>stepped_at_?std::min(static_cast<float>(now-stepped_at_)/1000.f,.25f):static_cast<float>(step_ms)/1000.f;
        stepped_at_=now;
        try{
            const auto state=port_.current();
            if(state&&!super_jump_same(*state,*actor_)){stop("player changed");return;}
            if(state&&(state->dead||state->vehicle)){stop("player is no longer on foot");return;}
            // A knocked-down body cannot keep flying; hovering it would leave
            // flight on while the player visibly falls.
            if(state&&state->ragdoll){stop("knocked out of the air");return;}
            // Pause and menus can make the player briefly unreadable or
            // frozen; hold position (placements continue) instead of dropping.
            if(state&&state->frozen){lost_at_=0;return;}
            if(!state||!super_jump_eligible(*state)){
                if(!lost_at_)lost_at_=now;
                if(now-lost_at_>=lost_ms)stop("player unavailable");
                return;
            }
            lost_at_=0;
            // The game can turn gravity back on after a bump or state change.
            if(now>=gravity_at_+gravity_ms){gravity_at_=now;if(port_.gravity(state->actor,false)==SuperJumpSubmission::Unknown){stop("gravity outcome unknown");return;}}
            if(!allowed||carry_)input={};
            const auto height=port_.height(state->actor);
            if(height&&*height>=clear_height)cleared_=true;
            if(!cleared_&&now>=started_at_+clear_ms){stop("could not leave the ground");return;}
            const bool slow=std::hypot(velocity_.x,velocity_.y,velocity_.z)<1.f;
            if(cleared_&&height&&*height<land_height&&!input.rise&&(input.sink||velocity_.z< -.5f||slow)){stop("landed");return;}
            Vec3 target{};
            if(carry_)target=*carry_;
            else if(auto forward=port_.camera_forward()){
                const float flat=std::hypot(forward->x,forward->y);
                // The chase camera looks slightly down; small tilts fly level.
                const float pitch=std::atan2(forward->z,flat),dead=level_pitch,rest=1.5707963f-dead;
                const float steer=std::abs(pitch)<=dead?0.f:std::copysign((std::abs(pitch)-dead)/rest*1.5707963f,pitch);
                if(flat>.01f)forward=Vec3{forward->x/flat*std::cos(steer),forward->y/flat*std::cos(steer),std::sin(steer)};
                const Vec3 right=flat>.01f?Vec3{forward->y/flat,-forward->x/flat,0}:Vec3{};
                const float speed=speed_*(input.boost?boost_:1.f);
                const float ahead=std::clamp(input.forward,-1.f,1.f)*speed,side=std::clamp(input.right,-1.f,1.f)*speed*.7f;
                target={forward->x*ahead+right.x*side,forward->y*ahead+right.y*side,forward->z*ahead};
            }
            target.z+=(input.rise?climb_:0.f)-(input.sink?climb_:0.f);
            if(now<takeoff_until_&&!carry_)target.z=std::max(target.z,climb_*1.5f);
            const float blend=std::min(1.f,seconds*response);
            velocity_={velocity_.x+(target.x-velocity_.x)*blend,velocity_.y+(target.y-velocity_.y)*blend,velocity_.z+(target.z-velocity_.z)*blend};
            const auto at=port_.position(state->actor);
            if(at&&goal_){
                goal_=Vec3{goal_->x+velocity_.x*seconds,goal_->y+velocity_.y*seconds,goal_->z+velocity_.z*seconds};
                // Blocked by the world: continue from where the player really is,
                // without the speed that keeps pressing into the obstacle.
                if(std::hypot(goal_->x-at->x,goal_->y-at->y,goal_->z-at->z)>max_lag){goal_=at;velocity_={};++blocked_;}
            }else if(at)goal_=at;
            const auto sent=port_.drive(*state,velocity_);
            if(sent!=SuperJumpSubmission::Submitted){stop(sent==SuperJumpSubmission::Unknown?"flight step outcome unknown":"flight step refused");return;}
            requested_+=std::hypot(velocity_.x,velocity_.y,velocity_.z)*seconds;
            if(now>=reported_at_+report_ms){
                if(at&&report_from_){
                    const float moved=std::hypot(at->x-report_from_->x,at->y-report_from_->y,at->z-report_from_->z);
                    log("Flying: moved "+fixed(moved)+" m of "+fixed(requested_)+" m steered in the last second with "+std::to_string(placed_this_report_)+" owner placements"+(blocked_?", "+std::to_string(blocked_)+" blocked":"")+"; height "+(height?fixed(*height):std::string("unknown"))+" m");
                }
                report_from_=at;reported_at_=now;requested_=0;placed_this_report_=0;blocked_=0;
            }
            message_=carry_?"Carried by a power; double press jump to take over and fly":"Flying: stick moves along the camera, hold jump to rise, crouch to sink, double press jump to drop";
        }catch(...){stop("flight observation failed");}
    }
    void stop(const char* why){
        carry_.reset();if(!actor_)return;const auto actor=actor_->actor;actor_.reset();goal_.reset();
        try{port_.gravity(actor,true);}catch(...){}
        velocity_={};message_=std::string("Flight ended (")+why+"); double press jump in the air to fly again";log(message_);
    }
private:
    static constexpr float response=6.f; // fraction of the speed change applied per second
    NeoFlightPort& port_;bool enabled_{},cleared_{};std::optional<SuperJumpState> actor_;std::optional<Vec3> goal_,report_from_,carry_;
    std::optional<std::uint64_t> pressed_at_;
    std::uint64_t lost_at_{},started_at_{},stepped_at_{},reported_at_{},takeoff_until_{},starts_{},notes_{},placements_{},placed_this_report_{},gravity_at_{};unsigned blocked_{};
    float speed_{18.f},boost_{2.5f},climb_{8.f},requested_{};Vec3 velocity_{};
    std::string message_{"Off"},note_;
    void log(std::string text){note_=std::move(text);++notes_;}
    static std::string fixed(float v){auto s=std::to_string(v);return s.substr(0,s.find('.')+2);}
    bool start(std::uint64_t now){
        try{
            const auto state=port_.current();
            if(!state||!super_jump_eligible(*state)){message_="Flight needs a valid on-foot player";return false;}
            actor_=*state; // an uncertain gravity write is still undone on stop
            if(port_.gravity(state->actor,false)==SuperJumpSubmission::NotSubmitted){actor_.reset();message_="Flight could not turn gravity off; nothing else was sent";return false;}
            started_at_=reported_at_=gravity_at_=now;stepped_at_=lost_at_=0;requested_=0;placed_this_report_=blocked_=0;
            try{port_.pose(state->actor);}catch(...){}
            goal_=report_from_=port_.position(state->actor);
            velocity_={state->velocity.x,state->velocity.y,std::max(state->velocity.z,0.f)};
            const auto height=port_.height(state->actor);
            cleared_=height&&*height>=clear_height;takeoff_until_=0;
            if(!cleared_){takeoff_until_=now+takeoff_ms;velocity_.z=std::max(velocity_.z,climb_*1.5f);}
            ++starts_;log("Flight started");return true;
        }catch(...){actor_.reset();message_="Flight start failed";return false;}
    }
};
class NativeNeoFlightPort final:public NeoFlightPort {
public:
    using Camera=std::function<std::optional<Vec3>()>;
    using OwnerTick=std::function<bool()>;
    NativeNeoFlightPort(NativePort& port,SuperJumpPort& body,Camera camera,OwnerTick owner):port_(port),body_(body),camera_(std::move(camera)),owner_(std::move(owner)){}
    // 0 velocity only; 1 also places the player inside owner callbacks; 2 is 1
    // with the game's skydive body pose, whose fall physics honours velocity.
    void set_mode(int mode){mode_=std::clamp(mode,0,2);}
    void hold_locomotion()override{
        if(!port_.available("DISABLE_CONTROL_ACTION"))return;
        for(const auto* name:{"INPUT_MOVE_UD","INPUT_MOVE_LR","INPUT_SPRINT","INPUT_JUMP","INPUT_DUCK"})
            port_.call("DISABLE_CONTROL_ACTION",{0,static_cast<std::uint32_t>(engine_hash(name)),1});
    }
    void pose(Entity actor)override{if(mode_==2&&port_.available("TASK_SKY_DIVE"))send("TASK_SKY_DIVE",{actor.lo,actor.hi,1});}
    std::string blocked()const{
        const auto why=body_.blocked();if(!why.empty())return why;
        for(const auto* name:{"SET_ENTITY_VELOCITY","GET_ENTITY_COORDS","GET_ENTITY_HEIGHT_ABOVE_GROUND","SET_ENTITY_COORDS_NO_OFFSET"})if(!port_.available(name))return "A flight native is unavailable";
        if(!port_.available("SET_PED_GRAVITY")&&!port_.available("SET_ENTITY_HAS_GRAVITY"))return "No gravity native is available";
        return {};
    }
    std::optional<SuperJumpState> current()override{return body_.current();}
    std::optional<Vec3> camera_forward()override{return camera_?camera_():std::nullopt;}
    std::optional<Vec3> position(Entity actor)override{
        const auto at=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{actor.lo,actor.hi,1}));
        if(!std::isfinite(at.x)||!std::isfinite(at.y)||!std::isfinite(at.z))return {};return at;
    }
    std::optional<float> height(Entity actor)override{
        const auto h=float_value(port_.call("GET_ENTITY_HEIGHT_ABOVE_GROUND",{actor.lo,actor.hi,1})[0]);
        if(!std::isfinite(h)||h>5000.f)return {};return h;
    }
    SuperJumpSubmission gravity(Entity actor,bool on)override{
        if(port_.available("SET_PED_GRAVITY"))return send("SET_PED_GRAVITY",{actor.lo,actor.hi,on?1ull:0ull});
        return send("SET_ENTITY_HAS_GRAVITY",{actor.lo,actor.hi,on?1ull:0ull});
    }
    SuperJumpSubmission drive(const SuperJumpState& expected,Vec3 v)override{
        if(!super_jump_velocity(v))return SuperJumpSubmission::NotSubmitted;
        return send("SET_ENTITY_VELOCITY",{expected.actor.lo,expected.actor.hi,xy_slot(v),fslot(v.z)});
    }
    bool owner_tick()override{return mode_>=1&&owner_&&owner_();}
    SuperJumpSubmission place(Entity actor,Vec3 at)override{
        if(!std::isfinite(at.x)||!std::isfinite(at.y)||!std::isfinite(at.z)||std::abs(at.x)>=100000.f||std::abs(at.y)>=100000.f||std::abs(at.z)>=10000.f)return SuperJumpSubmission::NotSubmitted;
        return send("SET_ENTITY_COORDS_NO_OFFSET",{actor.lo,actor.hi,xy_slot(at),fslot(at.z),1,0,0,fslot(-1.f)});
    }
private:
    NativePort& port_;SuperJumpPort& body_;Camera camera_;OwnerTick owner_;int mode_{1};
    SuperJumpSubmission send(std::string_view name,std::initializer_list<std::uint64_t> args){
        if(!port_.checked_calls_available()){port_.call(name,args);return SuperJumpSubmission::Submitted;}
        switch(port_.checked_call(name,args).state){
            case NativeCallState::Returned:return SuperJumpSubmission::Submitted;
            case NativeCallState::NotSubmitted:return SuperJumpSubmission::NotSubmitted;
            default:return SuperJumpSubmission::Unknown;
        }
    }
};
}
