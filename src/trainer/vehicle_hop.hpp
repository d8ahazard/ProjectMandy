// Original bounded driver-only vehicle hop. No gravity, task, freeze, collision
// or persistent vehicle settings are changed. Acceptance is not physical proof.
#pragma once
#include "host_abi.hpp"
#include <cmath>
#include <functional>
#include <optional>
#include <string>

namespace mandy {
enum class VehicleHopSubmission {NotSubmitted,Submitted,Unknown};
struct VehicleHopState {
    Entity actor{},vehicle{},driver{};std::uint64_t actor_model{},vehicle_model{},process{};
    Vec3 velocity{};bool airborne{},frozen{},dead{},collision_disabled{},attached{},networked{},collision_loaded{};
};
struct VehicleHopResult {
    bool ok{},pending{},submitted{},verified{};std::string phase{"idle"},message{"No vehicle hop requested"};
    std::optional<VehicleHopSubmission> submission;
};
inline bool vehicle_hop_same_entity(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}
inline bool vehicle_hop_same(const VehicleHopState&a,const VehicleHopState&b){return a.process==b.process&&a.actor_model==b.actor_model&&a.vehicle_model==b.vehicle_model&&vehicle_hop_same_entity(a.actor,b.actor)&&vehicle_hop_same_entity(a.vehicle,b.vehicle);}
inline bool vehicle_hop_velocity(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::abs(v.x)<=150&&std::abs(v.y)<=150&&std::abs(v.z)<=80;}
inline bool vehicle_hop_eligible(const VehicleHopState&s){return s.process&&s.actor_model&&s.vehicle_model&&vehicle_hop_same_entity(s.actor,s.driver)&&s.vehicle&&vehicle_hop_velocity(s.velocity)&&!s.frozen&&!s.dead&&!s.collision_disabled&&!s.attached&&!s.networked&&s.collision_loaded;}
inline bool vehicle_hop_grounded(const VehicleHopState&s){return vehicle_hop_eligible(s)&&!s.airborne&&std::abs(s.velocity.z)<1.f;}
class VehicleHopPort {
public:
    virtual ~VehicleHopPort()=default;
    virtual std::string blocked()const=0;
    virtual std::optional<VehicleHopState> current()=0;
    virtual VehicleHopSubmission boost(const VehicleHopState&,float)=0;
};
class VehicleHopController {
public:
    explicit VehicleHopController(VehicleHopPort& port):port_(port){}
    bool active()const{return result_.pending;}
    const VehicleHopResult& result()const{return result_;}
    VehicleHopResult request(std::uint64_t now,float vertical_speed=8.f){
        if(active())return rejected("Wait for the current vehicle hop; no request repeated");
        if(have_cooldown_&&now>=last_request_&&now-last_request_<1000)return rejected("Vehicle hop is cooling down");
        if(!std::isfinite(vertical_speed)||vertical_speed<6||vertical_speed>14)return rejected("Vehicle hop speed must be6 to14m/s");
        try{
            if(const auto why=port_.blocked();!why.empty())return rejected(why);
            const auto state=port_.current();
            if(!state||!vehicle_hop_grounded(*state))return rejected("Drive a local, grounded vehicle with collision enabled; passengers cannot hop");
            expected_=*state;speed_=vertical_speed;deadline_=now+2000;next_=now;grounded_=0;
            result_={true,true,false,false,"preparing","Confirming the same grounded driver and vehicle",{}};
            return result_;
        }catch(...){return rejected("Vehicle inspection failed; no hop submitted");}
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!active())return;
        if(!allowed){finish(false,"cancelled",result_.submitted?"Vehicle hop observation cancelled; impulse will not be repeated":"Vehicle hop cancelled before dispatch");return;}
        if(now<next_)return;next_=now+50;
        if(now>=deadline_){finish(false,"unconfirmed",result_.submitted?"Vehicle hop was submitted but rising velocity was not confirmed; no retry":"Vehicle preparation timed out; no hop submitted");return;}
        try{
            if(const auto why=port_.blocked();!why.empty()){finish(false,"blocked",why+"; no retry");return;}
            const auto state=port_.current();
            if(!state||!vehicle_hop_same(*state,expected_)||!vehicle_hop_eligible(*state)){finish(false,"handoff","Player, driver or vehicle changed; remaining hop work stopped");return;}
            if(result_.submitted){
                if(state->velocity.z>2.f){finish(true,"verified","Vehicle upward velocity confirmed; controls and collision remain unchanged");result_.verified=true;}
                return;
            }
            if(!vehicle_hop_grounded(*state)){finish(false,"not-submitted","Vehicle left the grounded preparation state; no hop submitted");return;}
            if(++grounded_<2)return;
            // Spend this intent BEFORE crossing the native boundary.
            result_.submission=VehicleHopSubmission::Unknown;have_cooldown_=true;last_request_=now;
            const auto submission=port_.boost(expected_,speed_);result_.submission=submission;
            if(submission==VehicleHopSubmission::NotSubmitted){finish(false,"not-submitted","Driver or vehicle changed before dispatch; no hop submitted");return;}
            if(submission==VehicleHopSubmission::Unknown){finish(false,"unknown","Vehicle hop outcome is uncertain; no automatic retry");return;}
            result_.submitted=true;result_.phase="submitted";result_.message="One upward vehicle velocity request submitted; checking readback";
        }catch(...){finish(false,result_.submission?"unknown":"not-submitted",result_.submission?"Vehicle hop outcome is uncertain; no retry":"Vehicle observation failed; no hop submitted");}
    }
    void cancel(){if(active())finish(false,"cancelled",result_.submitted?"Stopped observing the submitted hop; it will not be repeated":"Vehicle hop cancelled before dispatch");}
private:
    VehicleHopPort& port_;VehicleHopState expected_{};VehicleHopResult result_;float speed_{8};
    std::uint64_t deadline_{},next_{},last_request_{};unsigned grounded_{};bool have_cooldown_{};
    VehicleHopResult rejected(std::string why){VehicleHopResult value{false,false,false,false,"blocked",std::move(why),{}};if(!active())result_=value;return value;}
    void finish(bool ok,std::string phase,std::string message){result_.ok=ok;result_.pending=false;result_.phase=std::move(phase);result_.message=std::move(message);}
};
struct VehicleHopQualification {std::uint64_t process_token{};bool qualified{},host_ready{};};
class NativeVehicleHopPort final:public VehicleHopPort {
public:
    using Profile=std::function<VehicleHopQualification()>;
    NativeVehicleHopPort(NativePort& port,Profile profile):port_(port),profile_(std::move(profile)){}
    std::string blocked()const override{
        const auto q=profile();if(!q.process_token||!q.qualified||!q.host_ready)return "Vehicle hop requires current-process driver and velocity qualification";
        for(const auto* name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_VEHICLE_PED_IS_USING","GET_DRIVER_OF_VEHICLE","IS_ENTITY_A_VEHICLE","IS_ENTITY_DEAD","_IS_ENTITY_FROZEN","GET_ENTITY_COLLISION_DISABLED","IS_ENTITY_ATTACHED","NETWORK_GET_ENTITY_IS_NETWORKED","HAS_COLLISION_LOADED_AROUND_ENTITY","IS_ENTITY_IN_AIR","GET_ENTITY_SPEED_VECTOR","SET_ENTITY_VELOCITY"})
            if(!port_.available(name))return "A qualified vehicle-hop native is unavailable";
        return {};
    }
    std::optional<VehicleHopState> current()override{
        if(!blocked().empty())return {};
        const auto q=profile();VehicleHopState s;s.process=q.process_token;
        s.actor=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));const auto ped=s.actor;
        if(!ped||!exists(ped))return {};
        s.actor_model=model(ped);s.vehicle=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0}));const auto car=s.vehicle;
        if(!car||!exists(car)||!bit("IS_ENTITY_A_VEHICLE",car))return {};
        s.vehicle_model=model(car);s.driver=slot_value<Entity>(port_.call("GET_DRIVER_OF_VEHICLE",{car.lo,car.hi}));
        s.frozen=bit("_IS_ENTITY_FROZEN",car)||bit("_IS_ENTITY_FROZEN",ped);s.dead=bit("IS_ENTITY_DEAD",car)||bit("IS_ENTITY_DEAD",ped);
        s.collision_disabled=bit("GET_ENTITY_COLLISION_DISABLED",car);s.attached=bit("IS_ENTITY_ATTACHED",car);
        s.networked=bit("NETWORK_GET_ENTITY_IS_NETWORKED",car);s.collision_loaded=bit("HAS_COLLISION_LOADED_AROUND_ENTITY",car);
        s.airborne=bit("IS_ENTITY_IN_AIR",car);s.velocity=slot_value<Vec3>(port_.call("GET_ENTITY_SPEED_VECTOR",{car.lo,car.hi,0}));
        const auto current_actor=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        const auto current_car=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0}));
        const auto current_driver=slot_value<Entity>(port_.call("GET_DRIVER_OF_VEHICLE",{car.lo,car.hi}));
        if(!vehicle_hop_same_entity(current_actor,ped)||!vehicle_hop_same_entity(current_car,car)||!vehicle_hop_same_entity(current_driver,s.driver)||profile().process_token!=s.process||model(ped)!=s.actor_model||model(car)!=s.vehicle_model)return {};
        return s;
    }
    VehicleHopSubmission boost(const VehicleHopState& expected,float vertical_speed)override{
        Vec3 desired{};
        try{
            if(!std::isfinite(vertical_speed)||vertical_speed<6||vertical_speed>14)return VehicleHopSubmission::NotSubmitted;
            const auto actual=current();
            if(!actual||!vehicle_hop_same(*actual,expected)||!vehicle_hop_grounded(*actual))return VehicleHopSubmission::NotSubmitted;
            desired={actual->velocity.x,actual->velocity.y,vertical_speed};
            if(!vehicle_hop_velocity(desired))return VehicleHopSubmission::NotSubmitted;
        }catch(...){return VehicleHopSubmission::NotSubmitted;}
        try{port_.call("SET_ENTITY_VELOCITY",{expected.vehicle.lo,expected.vehicle.hi,xy_slot(desired),fslot(desired.z)});}
        catch(...){return VehicleHopSubmission::Unknown;}
        return VehicleHopSubmission::Submitted;
    }
private:
    NativePort& port_;Profile profile_;
    VehicleHopQualification profile()const{return profile_?profile_():VehicleHopQualification{};}
    bool bit(const char* name,Entity e){return (port_.call(name,{e.lo,e.hi})[0]&255)!=0;}
    bool exists(Entity e){return bit("DOES_ENTITY_EXIST",e);}
    std::uint64_t model(Entity e){return port_.call("GET_ENTITY_MODEL",{e.lo,e.hi})[0];}
};
}
