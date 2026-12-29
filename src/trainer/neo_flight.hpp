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
// Space / pad A is shared by normal takeoff, a held climb, dash and flight.
// Wait out the second-tap window only for an airborne single tap. Never
// replay a press across a menu, a switch of character or a lost focus.
class FlightGesture {
public:
    enum class Event {None,Dash,Toggle,Rise};
    static constexpr std::uint64_t pair_ms=365,hold_ms=200;
    Event update(std::uint64_t now,bool held,bool allowed,bool flying,bool can_fly,bool can_dash,
                 const std::optional<SuperJumpState>& state){
        const bool pressed=held&&!held_;held_=held;
        if(!allowed||(!can_fly&&!can_dash)||!state||!super_jump_eligible(*state)){
            clear();return Event::None;
        }
        if(subject_&&(!super_jump_same(*subject_,*state)||now<down_))clear();
        const bool air=flying||state->airborne||state->jumping||state->falling;
        if(pressed){
            if(can_fly&&air&&subject_&&released_&&now-down_<=pair_ms){
                clear();return Event::Toggle;
            }
            subject_=state;down_=now;from_air_=air;released_=false;
        }
        if(!subject_)return Event::None;
        if(held){
            if(now-down_>=hold_ms){
                released_=false;
                return from_air_&&air&&can_fly?Event::Rise:Event::None;
            }
            return Event::None;
        }
        if(!released_&&now-down_>=hold_ms){clear();return Event::None;}
        released_=true;
        if(!can_fly||now-down_>pair_ms){
            const bool dash=can_dash&&air&&from_air_;clear();return dash?Event::Dash:Event::None;
        }
        return Event::None;
    }
    bool pending()const{return subject_.has_value();}
    void cancel(bool held){held_=held;clear();}
private:
    std::optional<SuperJumpState> subject_;
    std::uint64_t down_{};
    bool held_{},from_air_{},released_{};
    void clear(){subject_.reset();released_=false;}
};

// Set a single orientation for the airborne rig. Pitch, bank and yaw are
// radians in the installed game. Heading crosses ±pi by the shortest arc.
struct FlightPose {
    Vec3 angles{};
    float reach{},phase{},turn_rate{},spread{};
    bool moving{},relaxed{};
    float lean_limit{.38f};
    // Some locomotion states forcibly level the root every frame. Learn a
    // smaller envelope once per flight instead of toggling lean on and off.
    unsigned upright_samples{};
    void observe_pitch(float actual){
        if(!relaxed||angles.x>-.075f)return;
        if(std::abs(actual)<.035f){
            if(++upright_samples>=3)lean_limit=.085f;
        }else upright_samples=0;
    }
    static float wrap(float x){return std::remainder(x,6.283185307f);}
    void step(Vec3 velocity,Vec3 forward,float seconds,float airborne=1.f,bool soft=false){
        relaxed=soft;
        const float dt=std::clamp(seconds,0.f,.08f);
        const auto approach=[&](float a,float b,float rate){return a+(b-a)*(1.f-std::exp(-rate*dt));};
        const float speed=std::hypot(velocity.x,velocity.y);
        moving=speed>(moving?.7f:1.5f);
        const float target=moving?std::atan2(-velocity.x,velocity.y):
            (std::hypot(forward.x,forward.y)>.05f?std::atan2(-forward.x,forward.y):angles.z);
        float turn=wrap(target-angles.z);
        // A near reversal can alternate between +pi and -pi as the camera
        // jitters. Keep the turn direction until the shorter arc is clear.
        if(std::abs(turn)>3.f&&std::abs(turn_rate)>.15f)turn=std::copysign(std::abs(turn),turn_rate);
        turn_rate=approach(turn_rate,std::clamp(turn*8.f,-5.f,5.f),16.f);
        angles.z=wrap(angles.z+turn_rate*dt);
        const float lean=moving?std::clamp(speed/16.f,0.f,1.f):0.f;
        const float pitch=std::atan2(velocity.z,std::max(speed,1.f));
        // Suspended shoulders, arms swept back and a small breathing cycle.
        // Use the same rig and blend through zero speed instead of changing tasks.
        phase=wrap(phase+dt*2.1f);
        const float idle=-.25f+.035f*std::sin(phase);
        const float cruise=std::clamp(-1.2f+pitch,-1.38f,-.16f);
        // Blend shoulders into forward travel without asking for a prone
        // root. Keep a little weight forward and let the arms settle in hover.
        const float hanging=-.105f+.014f*std::sin(phase);
        const float flying=std::clamp(-.36f+.12f*pitch,-.38f,-.18f);
        const float target_pitch=airborne*(soft?std::max(-lean_limit,hanging+(flying-hanging)*lean):
            idle+(cruise-idle)*lean);
        const float target_bank=airborne*(soft?.014f*std::cos(phase)*(1.f-lean)-.019f*turn_rate*lean:
            (1.f-lean)*(.02f+.049f*std::cos(phase))-turn_rate*.048f);
        const float rate=airborne<.5f?13.f:soft?5.f:8.f;
        angles.x+=std::clamp(approach(angles.x,target_pitch,rate)-angles.x,-3.5f*dt,3.5f*dt);
        angles.y=approach(angles.y,target_bank,rate);
        reach=approach(reach,airborne*(.58f+.42f*lean),9.f);
        spread=approach(spread,airborne*(1.f-lean),9.f);
    }
    Vec3 hand(Vec3 at,float side)const{
        // Elbows relax toward the hips when suspended. Do not snap the
        // hands into a symmetric wide stance at the end of a turn.
        const float sway=.024f*std::sin(phase+.65f*side);
        if(relaxed){
            const float back=-.44f*reach+spread*(.22f+sway);
            const float out=side*(.34f-.075f*spread)+sway*.65f;
            const float drop=-.18f-.22f*spread+side*.025f*std::cos(phase);
            return {at.x-std::sin(angles.z)*back+std::cos(angles.z)*out,
                    at.y+std::cos(angles.z)*back+std::sin(angles.z)*out,at.z+drop};
        }
        const float forward=-.40f*reach+spread*(.16f+sway);
        const float across=side*(.30f+.1f*reach-.07f*spread)+sway*spread;
        return {at.x-std::sin(angles.z)*forward+std::cos(angles.z)*across,
                at.y+std::cos(angles.z)*forward+std::sin(angles.z)*across,
                at.z-.18f+.12f*reach+spread*(-.18f+side*.03f*std::cos(phase))};
    }
};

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
    virtual void sample_before_place(const SuperJumpState&){}
    virtual void refresh_pose(const SuperJumpState&,std::uint64_t){}
    virtual void orient(const SuperJumpState&,Vec3,Vec3,std::uint64_t,float,bool){}
    virtual void release_pose(){}
    virtual void cleanup_pose(){}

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
        if(velocity.z<0){
            // Never bootstrap a landing through the near-ground takeoff path.
            try{
                const auto body=port_.current();if(!body)return false;
                const auto h=port_.height(body->actor);
                if(!h||!std::isfinite(*h)||*h<=clear_height)return false;
            }catch(...){return false;}
        }
        if(!flying()&&!start(now,false))return false;
        if(velocity.z<0){
            velocity_=velocity;takeoff_until_=0;
        }
        coast_=false;carry_=velocity;return true;
    }
    // The engine discards on-foot upward velocity when the mover gives up
    // ownership. Integrate the remaining ascent and just past the apex using
    // the same placements. Gravity takes over once descent is established.
    bool coasting()const{return carrying()&&coast_;}
    bool hovering()const{return flying()&&braked_&&cleared_&&!aiming_;}
    float approach_weight()const{return airborne_weight_;}
    static float max_descent(float height){
        // A measured stopping distance rather than a fixed downward speed
        // into the final metre. Retain the original placement floor margin.
        return std::sqrt(.36f+12.f*std::max(0.f,height-land_height));
    }
    static float brake_height(float down){
        return clear_height+std::min(24.f,down*down/36.f)+down*.12f;
    }
    void coast(){
        if(!carrying()||coast_||carry_->z<=0)return;
        coast_=true;takeoff_until_=0;
        carry_=velocity_;
        log("Jump released, coasting through the apex");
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
        if(carry_){coast_=false;carry_.reset();port_.pose(actor_->actor);log("Flight taken over from the carried jump");return true;}
        if(flying()){stop("double press");return true;}
        return airborne&&start(now);
    }
    bool gesture_toggle(std::uint64_t now){
        if(!enabled_)return false;
        if(carry_){coast_=false;carry_.reset();velocity_={};takeoff_until_=0;port_.pose(actor_->actor);log("Flight took over");return true;}
        if(flying()){
            // Drop near a roof or road without inheriting a full dash.
            // At altitude keep the normal fall and its momentum.
            try{
                const auto body=port_.current();
                if(body&&super_jump_same(*actor_,*body)&&super_jump_eligible(*body)){
                    const auto h=port_.height(body->actor);
                    if(h&&std::isfinite(*h)&&*h<=clear_height+.5f){
                        handoff(*body,"low flight exit",*h);return true;
                    }
                }
            }catch(...){}
        }
        return toggle(now);
    }
    bool dash(std::uint64_t now){
        if(!actor_||aiming_||now<dash_until_)return false;
        try{
            const auto state=port_.current();
            const auto f=port_.camera_forward();
            if(!state||!super_jump_same(*actor_,*state)||!super_jump_eligible(*state)||!f)return false;
            const auto flat=std::hypot(f->x,f->y);if(flat<.01f)return false;
            const float speed=std::clamp(speed_*2.3f,26.f,60.f);
            if(carry_&&!coast_){
                if(carry_->z<0)return false;
                coast();
            }
            takeoff_until_=0;
            dash_velocity_={f->x/flat*speed,f->y/flat*speed,0};
            dash_until_=now+220;++dashes_;
            log("Flight dash along camera");return true;
        }catch(...){return false;}
    }
    std::uint64_t dashes()const{return dashes_;}
    // Start or end flight without the double press (menu and automation).
    bool toggle(std::uint64_t now){if(!enabled_)return false;if(flying()){stop("requested");return true;}return start(now);}
    // Call on every plugin callback: owner callbacks arrive between ordinary
    // ones and must not be lost to the step throttle.
    void advance(std::uint64_t now,bool allowed,NeoFlightInput input,bool aiming=false){
        if(!actor_)return;
        try{port_.hold_locomotion();}catch(...){}
        bool owner=false;try{owner=port_.owner_tick();}catch(...){}
        if(aiming||!allowed)dash_until_=0;
        const bool steering=allowed&&!aiming&&!carry_&&last_height_>6.f&&
            (std::abs(input.forward)>=.12f||std::abs(input.right)>=.12f);
        if(!steering)cruise_at_.reset();
        // Brake at the observed position before any owner placement. No
        // interpolation tail can carry a released stick into a wall.
        if(!carry_&&(!allowed||aiming||(now>=takeoff_until_&&now>=dash_until_&&
           std::abs(input.forward)<.12f&&std::abs(input.right)<.12f&&!input.rise&&!input.sink))){
            if(!braked_){
                hover_start_=now;
                try{goal_=port_.position(actor_->actor);}catch(...){goal_.reset();}
            }
            velocity_={};braked_=true;input={};
        }else braked_=false;
        if(aiming&&!carry_){
            input={};velocity_={};takeoff_until_=0;
            if(!aiming_)try{goal_=port_.position(actor_->actor);}catch(...){goal_.reset();}
        }
        aiming_=aiming;
        // Repeated coordinate writes can keep the ped transiently frozen.
        // Brake with zero velocity and leave placement to reticle travel.
        // Ordinary game-script ticks may occur between the extra callbacks
        // requested for ownership. Never move an entity on this path.
        if(!owner&&allowed&&!carry_&&cleared_&&!aiming){
            try{port_.refresh_pose(*actor_,now);}catch(...){}
        }
        if(owner&&aiming&&!carry_&&cleared_){
            // Reticle aim suspends movement writes. Keep the rig on the same
            // owner cadence, without moving the player or restarting tasks.
            try{
                const auto body=port_.current();
                if(body&&super_jump_same(*actor_,*body)&&super_jump_eligible(*body)){
                    const auto at=port_.position(body->actor);
                    if(at)port_.orient(*body,{},*at,now,airborne_weight_,true);
                }
            }catch(...){}
        }
        if(owner&&goal_&&(!aiming||carry_)){
            Vec3 placement=*goal_;
            // Small vertical suspension around an immutable anchor. Never
            // feed the oscillation back into the goal or reticle queries.
            if(hovering()&&allowed&&last_height_>clear_height+.3f){
                const auto t=static_cast<float>((now-hover_start_)%3000)/3000.f;
                placement.z+=.06f*std::sin(t*6.283185307f);
            }
            // Check at placement time, including the callbacks between steps.
            // An old descending goal can be below a newly streamed roof/floor.
            try{
                const auto body=port_.current();
                if(!body||!super_jump_same(*body,*actor_)||body->dead||body->vehicle||body->ragdoll){
                    stop("flight placement lost the player");return;
                }
                const auto at=port_.position(body->actor);
                if(!at){stop("position unavailable");return;}
                if(!carry_&&!braked_&&last_place_&&last_from_){
                    const float dx=last_place_->x-last_from_->x,dy=last_place_->y-last_from_->y;
                    // Two consecutive steps that made little forward progress
                    // mean the game blocked the body. Don't build up distance.
                    const float intended=dx*dx+dy*dy;
                    const float travel=(at->x-last_from_->x)*dx+(at->y-last_from_->y)*dy;
                    if(intended>.01f&&travel<intended*.25f){
                        if(++resisted_>=2){
                            goal_=at;placement=*at;velocity_={};dash_until_=0;blocked_until_=now+160;
                            ++blocked_;resisted_=0;
                        }
                    }else if(intended>.01f)resisted_=0;
                }
                last_from_=at;
                if(placement.z<at->z||velocity_.z<0||(carry_&&carry_->z<0)){
                    const auto h=port_.height(body->actor);
                    if(!h||!std::isfinite(*h)||*h<=land_height||placement.z-at->z<=land_height-*h){
                        handoff(*body,"ground clearance reached",h.value_or(0.f));return;
                    }
                }
            }catch(...){stop("placement check unavailable");return;}
            if(!carry_&&cleared_)port_.sample_before_place(*actor_);
            SuperJumpSubmission placed=SuperJumpSubmission::Unknown;try{placed=port_.place(actor_->actor,placement);}catch(...){}
            if(placed==SuperJumpSubmission::Unknown){stop("placement outcome unknown");return;}
            if(placed==SuperJumpSubmission::Submitted){
                last_place_=placement;++placements_;++placed_this_report_;
                if(!carry_&&cleared_){
                    // Placement recovery zeros physical speed. At altitude,
                    // bridge that brief gap visually only while still steering.
                    Vec3 visual=velocity_;
                    if(steering&&std::hypot(velocity_.x,velocity_.y)>1.5f){
                        cruise_at_=now;cruise_visual_=velocity_;
                    }else if(steering&&cruise_at_&&now>=*cruise_at_&&now-*cruise_at_<=180&&
                             std::hypot(velocity_.x,velocity_.y)<.7f){
                        visual=cruise_visual_;
                    }
                    try{port_.orient(*actor_,visual,placement,now,airborne_weight_,false);}catch(...){port_.release_pose();}
                }
            }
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
            if(std::abs(input.forward)<.12f)input.forward=0;
            if(std::abs(input.right)<.12f)input.right=0;
            const auto height=port_.height(state->actor);
            last_height_=height&&std::isfinite(*height)?*height:0.f;
            if(carry_&&carry_->z<0&&(!height||!std::isfinite(*height)||*height<=land_height)){
                handoff(*state,"landing handoff",last_height_);return;
            }
            if(height&&*height>=clear_height)cleared_=true;
            if(!cleared_&&now>=started_at_+clear_ms){stop("could not leave the ground");return;}
            const bool slow=std::hypot(velocity_.x,velocity_.y,velocity_.z)<1.f;
            if(cleared_&&height&&*height<land_height&&!input.rise&&(input.sink||velocity_.z< -.5f||slow)){handoff(*state,"landed",last_height_);return;}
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
            bool finish_coast=false;
            if(coast_&&carry_){
                const float previous=carry_->z;
                carry_->z-=9.81f*seconds;
                target=*carry_;
                target.z=(previous+carry_->z)*.5f;
                finish_coast=carry_->z<=-4.f&&now>=dash_until_;
            }
            if(now<dash_until_){
                target.x=dash_velocity_.x;target.y=dash_velocity_.y;
                if(!coast_)target.z=0;
            }
            if(now<blocked_until_){target.x=target.y=0;}
            const float blend=(coast_||now<dash_until_)?1.f:std::min(1.f,seconds*response);
            velocity_={velocity_.x+(target.x-velocity_.x)*blend,velocity_.y+(target.y-velocity_.y)*blend,velocity_.z+(target.z-velocity_.z)*blend};
            airborne_weight_=1.f;
            if(cleared_&&last_height_>0&&velocity_.z<0&&!coast_){
                velocity_.z=std::max(velocity_.z,-max_descent(last_height_));
                // Level shoulders and bring the feet beneath them in the
                // last few metres. Limit lateral slide only while descending.
                const float u=std::clamp((last_height_-land_height)/3.8f,0.f,1.f);
                airborne_weight_=u*u*(3.f-2.f*u);
                const float horizontal=std::hypot(velocity_.x,velocity_.y);
                const float limit=.4f+airborne_weight_*60.f;
                if(horizontal>limit){
                    velocity_.x*=limit/horizontal;velocity_.y*=limit/horizontal;
                }
            }
            const auto at=port_.position(state->actor);
            if(at&&goal_){
                // Recover standing clearance if the map crests under us.
                // Explicit descent still uses the guarded landing path.
                if(!carry_&&cleared_&&height&&*height>0&&*height<2.f&&velocity_.z>=0&&!input.sink&&!aiming)
                    goal_->z=std::max(goal_->z,at->z+std::min(.3f,2.f-*height));
                goal_=Vec3{goal_->x+velocity_.x*seconds,goal_->y+velocity_.y*seconds,goal_->z+velocity_.z*seconds};
                // Blocked by the world: continue from where the player really is,
                // without the speed that keeps pressing into the obstacle.
                if(std::hypot(goal_->x-at->x,goal_->y-at->y,goal_->z-at->z)>max_lag){goal_=at;velocity_={};++blocked_;}
            }else if(at)goal_=at;
            if(coast_&&carry_)velocity_.z=carry_->z;
            const auto sent=port_.drive(*state,velocity_);
            if(sent!=SuperJumpSubmission::Submitted){stop(sent==SuperJumpSubmission::Unknown?"flight step outcome unknown":"flight step refused");return;}
            if(finish_coast){stop("jump apex passed");return;}
            requested_+=std::hypot(velocity_.x,velocity_.y,velocity_.z)*seconds;
            if(now>=reported_at_+report_ms){
                if(at&&report_from_){
                    const float moved=std::hypot(at->x-report_from_->x,at->y-report_from_->y,at->z-report_from_->z);
                    log("Flying: moved "+fixed(moved)+" m of "+fixed(requested_)+" m steered in the last second with "+std::to_string(placed_this_report_)+" owner placements"+(blocked_?", "+std::to_string(blocked_)+" blocked":"")+"; height "+(height?fixed(*height):std::string("unknown"))+" m");
                }
                report_from_=at;reported_at_=now;requested_=0;placed_this_report_=0;blocked_=0;
            }
            message_=coast_?"Coasting after a super jump":carry_?"Carried by a power; double press jump to take over and fly":"Flying: stick moves along the camera, hold jump to rise, crouch to sink, double press jump to drop";
        }catch(...){stop("flight observation failed");}
    }
    void stop(const char* why){
        cruise_at_.reset();last_height_=0;airborne_weight_=1;aiming_=braked_=coast_=false;carry_.reset();pressed_at_.reset();dash_until_=blocked_until_=0;
        last_place_.reset();last_from_.reset();resisted_=0;
        if(!actor_)return;port_.release_pose();const auto actor=actor_->actor;actor_.reset();goal_.reset();
        try{port_.gravity(actor,true);}catch(...){}
        velocity_={};message_=std::string("Flight ended (")+why+"); double press jump in the air to fly again";log(message_);
    }
private:
    void handoff(const SuperJumpState& body,const char* why,float height){
        // A late terrain change can invalidate a queued step. Revoke it
        // before handing back normal gravity with a small downward speed.
        if(actor_&&super_jump_same(*actor_,body)&&super_jump_eligible(body)){
            try{port_.drive(body,{0,0,height>land_height?-.6f:0.f});}catch(...){}
        }
        stop(why);
        try{port_.cleanup_pose();}catch(...){}
    }
    std::optional<std::uint64_t> cruise_at_;
    Vec3 cruise_visual_{};
    float last_height_{},airborne_weight_{1.f};
    std::uint64_t hover_start_{};
    bool braked_{},coast_{};unsigned resisted_{};
    std::optional<Vec3> last_from_,last_place_;
    std::uint64_t dash_until_{},blocked_until_{},dashes_{};Vec3 dash_velocity_{};
    static constexpr float response=6.f; // fraction of the speed change applied per second
    NeoFlightPort& port_;bool enabled_{},cleared_{},aiming_{};std::optional<SuperJumpState> actor_;std::optional<Vec3> goal_,report_from_,carry_;
    std::optional<std::uint64_t> pressed_at_;
    std::uint64_t lost_at_{},started_at_{},stepped_at_{},reported_at_{},takeoff_until_{},starts_{},notes_{},placements_{},placed_this_report_{},gravity_at_{};unsigned blocked_{};
    float speed_{18.f},boost_{2.5f},climb_{8.f},requested_{};Vec3 velocity_{};
    std::string message_{"Off"},note_;
    void log(std::string text){note_=std::move(text);++notes_;}
    static std::string fixed(float v){auto s=std::to_string(v);return s.substr(0,s.find('.')+2);}
    bool start(std::uint64_t now,bool pose=true){
        try{
            const auto state=port_.current();
            if(!state||!super_jump_eligible(*state)){message_="Flight needs a valid on-foot player";return false;}
            actor_=*state; // an uncertain gravity write is still undone on stop
            if(port_.gravity(state->actor,false)==SuperJumpSubmission::NotSubmitted){actor_.reset();message_="Flight could not turn gravity off; nothing else was sent";return false;}
            started_at_=reported_at_=gravity_at_=now;stepped_at_=lost_at_=0;requested_=0;placed_this_report_=blocked_=0;
            if(pose)try{port_.pose(state->actor);}catch(...){}
            goal_=report_from_=port_.position(state->actor);
            velocity_={state->velocity.x,state->velocity.y,std::max(state->velocity.z,0.f)};
            const auto height=port_.height(state->actor);
            cleared_=height&&*height>=clear_height;takeoff_until_=0;
            if(!cleared_){takeoff_until_=now+takeoff_ms;velocity_.z=std::max(velocity_.z,climb_*1.5f);}
            ++starts_;log("Flight started");return true;
        }catch(...){stop("flight start failed");message_="Flight start failed";return false;}
    }
};
class NativeNeoFlightPort final:public NeoFlightPort {
public:
    using Camera=std::function<std::optional<Vec3>()>;
    using OwnerTick=std::function<bool()>;
    NativeNeoFlightPort(NativePort& port,SuperJumpPort& body,Camera camera,OwnerTick owner):port_(port),body_(body),camera_(std::move(camera)),owner_(std::move(owner)){}
    // 0 velocity only; 1 also places the player inside owner callbacks; 2 is 1
    // with the game's skydive body pose, whose fall physics honours velocity.
    // 3 applies a procedural lean and arm IK while retaining the normal rig.
    // 4 blends a soft lean with relaxed hover and backs off if the motor resists.
    void set_mode(int mode){mode_=std::clamp(mode,0,4);}
    void configure_pose(bool qualified,bool arms,bool frame_qualified=false){
        frame_qualified_=frame_qualified;
        pose_qualified_=qualified;
        arms_=arms;
        if(mode_<3&&posed_)release_pose();
    }
    const char* pose_status()const{
        if(mode_<3)return "Alternate flight mode";
        if(!pose_qualified_)return "Lean unavailable";
        if(pose_failed_)return "Lean not confirmed";
        if(cleanup_)return "Restoring upright posture";
        if(!posed_)return "Waiting for free flight";
        return readback_?"Rotation read back":"Checking rotation";
    }
    std::uint64_t rotations()const{return rotations_;}
    std::uint64_t arm_requests()const{return arm_requests_;}
    struct PoseCounts {
        std::uint64_t samples{},between_resets{},placement_resets{},write_misses{},reapplied{},aim_writes{},max_gap_ms{};
        std::uint64_t script_samples{},script_resets{},script_repairs{},script_misses{};
    };
    const PoseCounts& pose_counts()const{return counters_;}
    // Only full lean repairs rotation between placements. In relaxed mode
    // world-space hand targets must follow the moving player even if the
    // placement owner only runs a few times per second.
    // Repair a measured reset once per actual game frame. A normal script
    // callback may refresh the existing actor's qualified rotation and IK.
    // Acquiring the pose, integrating motion, placement and releasing it
    // remain on the owner callback. Never restart a task to bridge a gap.
    void refresh_pose(const SuperJumpState& expected,std::uint64_t now)override{
        if(!frame_qualified_||!pose_qualified_||mode_<3||!posed_||cleanup_||pose_failed_||
           !readback_||!super_jump_same(*posed_,expected)||now<last_owner_||now-last_owner_>400||
           !port_.checked_calls_available()||!port_.available("GET_FRAME_COUNT")||
           !port_.available("GET_ENTITY_ROTATION")||!port_.available("SET_ENTITY_ROTATION"))return;
        if(mode_==4&&(!arms_||ik_failed_||pose_.reach<=.1f||now-last_owner_<24||
           !port_.available("GET_ENTITY_COORDS")))return;
        try{
            const auto frame=port_.checked_call("GET_FRAME_COUNT",{});
            if(frame.state!=NativeCallState::Returned)return;
            const auto stamp=static_cast<std::uint32_t>(frame.values[0]);
            if(script_frame_&&*script_frame_==stamp)return;
            script_frame_=stamp;
            const auto body=body_.current();
            if(!body||!super_jump_same(expected,*body)||!super_jump_eligible(*body))return;
            if(mode_==4){
                // Do not write rotation, position, or tasks on this path.
                const auto pos=port_.checked_call("GET_ENTITY_COORDS",{body->actor.lo,body->actor.hi,1});
                if(pos.state!=NativeCallState::Returned)return;
                const auto at=slot_value<Vec3>(pos.values);
                if(std::isfinite(at.x)&&std::isfinite(at.y)&&std::isfinite(at.z))hands(body->actor,at);
                return;
            }
            const auto current=rotation(body->actor);if(!current)return;
            ++counters_.script_samples;
            if(aligned(*current,pose_.angles))return;
            ++counters_.script_resets;
            const auto pos=port_.checked_call("GET_ENTITY_COORDS",{body->actor.lo,body->actor.hi,1});
            if(pos.state!=NativeCallState::Returned)return;
            const auto at=slot_value<Vec3>(pos.values);
            if(!std::isfinite(at.x)||!std::isfinite(at.y)||!std::isfinite(at.z))return;
            const auto result=send("SET_ENTITY_ROTATION",{body->actor.lo,body->actor.hi,
                xy_slot(pose_.angles),fslot(pose_.angles.z),2,1});
            if(result!=SuperJumpSubmission::Submitted){
                ++counters_.script_misses;
                if(result==SuperJumpSubmission::Unknown){pose_failed_=true;release_pose();}
                return;
            }
            ++rotations_;
            const auto after=rotation(body->actor);
            if(!after||!aligned(*after,pose_.angles)){
                ++counters_.script_misses;readback_=false;return;
            }
            ++counters_.script_repairs;
            counters_.max_gap_ms=std::max(counters_.max_gap_ms,now-last_write_);
            last_write_=now;
            hands(body->actor,at);
        }catch(...){pose_failed_=true;release_pose();}
    }
    void sample_before_place(const SuperJumpState& body)override{
        before_.reset();
        if(!posed_||!super_jump_same(*posed_,body)||!pose_qualified_||pose_failed_||!readback_)return;
        try{before_=rotation(body.actor);}catch(...){}
    }
    void orient(const SuperJumpState& expected,Vec3 velocity,Vec3 at,std::uint64_t now,float airborne,bool aiming)override{
        if(mode_<3||!pose_qualified_||pose_failed_||cleanup_||!port_.checked_calls_available()||
           !port_.available("GET_ENTITY_ROTATION")||!port_.available("SET_ENTITY_ROTATION"))return;
        try{
            const auto e=expected.actor;
            const auto angles=rotation(e);
            if(!angles)return;
            if(!posed_){
                posed_=expected;pose_={};pose_.angles.z=angles->z;
                mismatches_=0;readback_=false;
            }else if(!super_jump_same(*posed_,expected)){release_pose();return;}
            if(before_&&!aiming){
                if(mode_==4)pose_.observe_pitch(before_->x);
                ++counters_.samples;
                if(!aligned(*before_,pose_.angles))++counters_.between_resets;
                else if(!aligned(*angles,pose_.angles))++counters_.placement_resets;
            }
            before_.reset();
            // Throttle angular integration only. A second placement inside
            // this interval still needs its previous orientation and IK.
            if(!last_pose_||now<last_pose_||now-last_pose_>=20){
                const float dt=last_pose_&&now>last_pose_?float(now-last_pose_)*.001f:.025f;
                const auto f=camera_forward();
                pose_.step(velocity,f.value_or(Vec3{}),dt,airborne,mode_==4);
                last_pose_=now;
            }else ++counters_.reapplied;
            if(!rotate(e,pose_.angles)){pose_failed_=true;release_pose();return;}
            ++rotations_;
            if(aiming)++counters_.aim_writes;
            if(last_write_&&now>=last_write_)counters_.max_gap_ms=std::max(counters_.max_gap_ms,now-last_write_);
            last_owner_=last_write_=now;
            const auto after=rotation(e);
            readback_=after&&aligned(*after,pose_.angles);
            if(!readback_)++counters_.write_misses;
            mismatches_=readback_?0:mismatches_+1;
            if(mismatches_>=4){pose_failed_=true;release_pose();return;}
            hands(e,at);
        }catch(...){pose_failed_=true;release_pose();}
    }
    void release_pose()override{
        if(posed_)cleanup_=posed_;
        posed_.reset();before_.reset();script_frame_.reset();last_owner_=last_write_=last_pose_=0;cleanup_ticks_=0;
    }
    void cleanup_pose()override{
        if(!cleanup_)return;
        try{
            if(++cleanup_ticks_>100||!pose_qualified_){cleanup_.reset();return;}
            if(!owner_||!owner_())return;
            const auto expected=*cleanup_;cleanup_.reset();
            const auto state=body_.current();
            if(!state||!super_jump_same(*state,expected)||state->dead||state->vehicle||state->ragdoll)return;
            const auto angles=rotation(state->actor);
            if(angles)rotate(state->actor,{0,0,angles->z});
        }catch(...){cleanup_.reset();}
    }
    void hold_locomotion()override{
        if(!port_.available("DISABLE_CONTROL_ACTION"))return;
        for(const auto* name:{"INPUT_MOVE_UD","INPUT_MOVE_LR","INPUT_SPRINT","INPUT_JUMP","INPUT_DUCK"})
            port_.call("DISABLE_CONTROL_ACTION",{0,static_cast<std::uint32_t>(engine_hash(name)),1});
    }
    void pose(Entity actor)override{pose_failed_=ik_failed_=false;if(mode_==2&&port_.available("TASK_SKY_DIVE"))send("TASK_SKY_DIVE",{actor.lo,actor.hi,1});}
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
    static bool aligned(Vec3 observed,Vec3 expected){
        return std::abs(observed.x-expected.x)<.1f&&
               std::abs(FlightPose::wrap(observed.z-expected.z))<.15f;
    }
    void hands(Entity e,Vec3 at){
        if((readback_||mismatches_==1)&&pose_.reach>.1f&&arms_&&!ik_failed_&&port_.available("SET_IK_TARGET")){
            // The same left/right hand channels as the power gestures.
            // Yield immediately to grab, blast and slam. No bone writes.
            for(auto side:{-1,1}){
                const auto point=pose_.hand(at,static_cast<float>(side));
                if(send("SET_IK_TARGET",{e.lo,e.hi,side<0?3ull:4ull,0,0,0xffffffffull,
                    xy_slot(point),fslot(point.z),0,100,160})!=SuperJumpSubmission::Submitted){
                    ik_failed_=true;break;
                }
                ++arm_requests_;
            }
        }
    }
    std::optional<std::uint32_t> script_frame_;
    std::uint64_t last_owner_{};
    bool frame_qualified_{};
    PoseCounts counters_{};
    std::optional<Vec3> before_;
    std::uint64_t last_write_{};
    FlightPose pose_{};
    std::optional<SuperJumpState> posed_,cleanup_;
    bool pose_qualified_{},arms_{},ik_failed_{},pose_failed_{},readback_{};
    std::uint64_t last_pose_{},rotations_{},arm_requests_{};
    unsigned mismatches_{},cleanup_ticks_{};
    std::optional<Vec3> rotation(Entity e){
        const auto result=port_.checked_call("GET_ENTITY_ROTATION",{e.lo,e.hi,2});
        if(result.state!=NativeCallState::Returned)return {};
        const auto angles=slot_value<Vec3>(result.values);
        if(!std::isfinite(angles.x)||!std::isfinite(angles.y)||!std::isfinite(angles.z))return {};
        return angles;
    }
    bool rotate(Entity e,Vec3 angles){
        return send("SET_ENTITY_ROTATION",{e.lo,e.hi,xy_slot(angles),fslot(angles.z),2,1})==SuperJumpSubmission::Submitted;
    }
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
