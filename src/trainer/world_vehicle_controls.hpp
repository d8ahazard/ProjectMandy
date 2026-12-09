// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from ScriptHook VI samples/trainer/trainer.hpp, GPL-3.0-or-later.
// Copyright (C) 2026 the ScriptHook VI contributors.
// Donor bfb9a3e3b48bc6299fcce8296d1768f9ef941de9; changes: actor revalidation,
// explicit bound-native requirements, off-path zero work, no generated tables.
#pragma once
#include "host_abi.hpp"
#include "vehicle_hop.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mandy {
struct WorldVehicleResult {bool ok{};std::string message;bool pending{},submitted{},verified{};std::uint64_t token{};};
struct VehicleControlQualification {
    std::uint64_t process_token{};bool driver{},host_ready{},repair{},upright{},boost{},clean{};
};
class WorldVehicleControls {
public:
    struct Weather {std::uint32_t key{};std::string label;};
    explicit WorldVehicleControls(NativePort& port):port_(port){}
    void configure(std::function<bool()> qualified){qualified_=std::move(qualified);}
    void configure_vehicle(std::function<VehicleControlQualification()> profile){vehicle_profile_=std::move(profile);}
    bool vehicle_pending()const{return vehicle_result_.pending;}
    const WorldVehicleResult& vehicle_result()const{return vehicle_result_;}
    WorldVehicleResult request(const std::string& action,float value,std::uint64_t now){
        if(vehicle_pending())return {false,"Previous vehicle action is pending; it was not repeated",true,vehicle_result_.submitted,false,vehicle_result_.token};
        if(!primary(action))return {false,"This action uses the ordinary vehicle controls"};
        if(!std::isfinite(value)||(action=="boost"&&(value<1||value>60)))return {false,"Boost must be between 1 and 60 m/s"};
        if(const auto why=vehicle_blocked(action);!why.empty())return {false,why};
        try{
            const auto state=driver_.current();
            if(!state||!vehicle_hop_eligible(*state))return {false,"Drive a local vehicle with collision loaded; passengers cannot change its motion"};
            if(action=="upright"&&std::hypot(state->velocity.x,state->velocity.y)>5)return {false,"Stop the vehicle before placing it upright"};
            expected_=*state;vehicle_action_=action;vehicle_value_=value;vehicle_deadline_=now+2500;vehicle_next_=now;vehicle_agree_=vehicle_observed_=0;vehicle_dispatched_=false;
            vehicle_result_={true,"Preparing the current driver and vehicle",true,false,false,++vehicle_token_};
            return vehicle_result_;
        }catch(...){return {false,"Vehicle inspection failed; no action submitted"};}
    }
    void cancel_vehicle(){if(vehicle_pending())finish_vehicle(false,false,vehicle_dispatched_?"Stopped observing the submitted vehicle action; it will not be repeated":"Vehicle action cancelled before dispatch");}
    void advance_vehicle(std::uint64_t now,bool allowed=true){
        if(!vehicle_pending())return;
        if(now>=vehicle_deadline_){finish_vehicle(false,false,vehicle_dispatched_?"Vehicle action was submitted but its effect was not confirmed; no retry":"Vehicle preparation timed out; no action submitted");return;}
        if(!allowed||now<vehicle_next_)return;vehicle_next_=now+100;
        try{
            if(const auto why=vehicle_blocked(vehicle_action_);!why.empty()){finish_vehicle(false,false,why+"; no retry");return;}
            const auto state=driver_.current();
            if(!state||!vehicle_hop_same(*state,expected_)||!vehicle_hop_eligible(*state)){finish_vehicle(false,false,"Player, driver or vehicle changed; no retarget or retry");return;}
            const auto car=state->vehicle;
            if(!vehicle_dispatched_){
                Vec3 desired{};
                if(vehicle_action_=="repair"){
                    vehicle_before_=float_value(port_.call("GET_VEHICLE_ENGINE_HEALTH",{car.lo,car.hi})[0]);
                    if(!std::isfinite(vehicle_before_)){finish_vehicle(false,false,"Engine health could not be read; no repair submitted");return;}
                }
                if(vehicle_action_=="stop")desired={0,0,state->velocity.z};
                if(vehicle_action_=="boost"){
                    const auto direction=slot_value<Vec3>(port_.call("GET_ENTITY_FORWARD_VECTOR",{car.lo,car.hi}));const float length=std::hypot(direction.x,direction.y);
                    if(!std::isfinite(length)||length<.1f||!std::isfinite(direction.z)){finish_vehicle(false,false,"Vehicle forward direction is unavailable; no boost submitted");return;}
                    desired={direction.x/length*vehicle_value_,direction.y/length*vehicle_value_,state->velocity.z};
                }
                // The extra getter may have yielded: revalidate the exact subject.
                const auto fresh=driver_.current();
                if(!fresh||!vehicle_hop_same(*fresh,expected_)||!vehicle_hop_eligible(*fresh)){finish_vehicle(false,false,"Driver changed before dispatch; no vehicle action submitted");return;}
                if(vehicle_action_=="stop"||vehicle_action_=="boost")desired.z=fresh->velocity.z;
                desired_velocity_=desired;vehicle_dispatched_=true;vehicle_result_.submitted=true;
                // Spend the intent before entering a setter. An exception is unknown.
                if(vehicle_action_=="repair")port_.call("SET_VEHICLE_FIXED",{car.lo,car.hi});
                else if(vehicle_action_=="clean")port_.call("SET_VEHICLE_DIRT_LEVEL",{car.lo,car.hi,fslot(0.f)});
                else if(vehicle_action_=="upright")port_.call("SET_VEHICLE_ON_GROUND_PROPERLY",{car.lo,car.hi,1,0,0});
                else port_.call("SET_ENTITY_VELOCITY",{car.lo,car.hi,xy_slot(desired),fslot(desired.z)});
                if(vehicle_action_=="clean"){finish_vehicle(true,false,"Wash requested once; no qualified dirt readback is available");return;}
                vehicle_result_.message="One vehicle action submitted; checking the same vehicle";return;
            }
            ++vehicle_observed_;bool agrees=false,repair_unchanged=false;
            if(vehicle_action_=="stop")agrees=std::hypot(state->velocity.x,state->velocity.y)<=.5f;
            else if(vehicle_action_=="boost")agrees=std::hypot(state->velocity.x-desired_velocity_.x,state->velocity.y-desired_velocity_.y)<=std::max(1.f,vehicle_value_*.15f);
            else if(vehicle_action_=="upright"){
                const auto factor=float_value(port_.call("GET_ENTITY_UPRIGHT_VALUE",{car.lo,car.hi})[0]);agrees=std::isfinite(factor)&&factor>.9f&&!state->airborne;
            }else if(vehicle_action_=="repair"){
                const auto health=float_value(port_.call("GET_VEHICLE_ENGINE_HEALTH",{car.lo,car.hi})[0]);
                agrees=std::isfinite(health)&&health>vehicle_before_+.01f;
                repair_unchanged=vehicle_observed_>=3&&std::isfinite(health)&&std::abs(health-vehicle_before_)<=.01f;
            }
            const auto still=driver_.current();
            if(!still||!vehicle_hop_same(*still,expected_)||!vehicle_hop_eligible(*still)){finish_vehicle(false,false,"Driver changed during readback; no retry");return;}
            if(repair_unchanged){finish_vehicle(true,false,"Repair requested once; engine health is unchanged. Bodywork needs visual confirmation");return;}
            vehicle_agree_=agrees?vehicle_agree_+1:0;
            if(vehicle_agree_>=2)finish_vehicle(true,true,vehicle_action_=="repair"?"Engine health improvement confirmed; inspect bodywork separately":vehicle_action_=="upright"?"Vehicle is upright and grounded":vehicle_action_=="stop"?"Vehicle horizontal speed is stopped; vertical motion was preserved":"Vehicle forward speed confirmed; vertical motion was preserved");
        }catch(...){finish_vehicle(false,false,vehicle_dispatched_?"Vehicle action outcome is uncertain; no automatic retry":"Vehicle inspection failed; no action submitted");}
    }
    const std::vector<Weather>& weather()const{return weather_;}
    bool set_weather_choices(std::vector<Weather> choices){
        if(choices.size()>512)return false;std::map<std::uint32_t,std::string> unique;
        for(const auto& c:choices)if(!c.key||c.label.empty()||c.label.size()>192||std::any_of(c.label.begin(),c.label.end(),[](unsigned char ch){return ch<32||ch==127;})||!unique.emplace(c.key,c.label).second)return false;
        weather_=std::move(choices);return true;
    }
    std::string blocked(const std::string& action)const{
        if(primary(action))return vehicle_blocked(action);
        if(!qualified_||!qualified_())return "Current process native profile is not qualified";
        const auto names=required(action);if(names.empty())return "This operation has no supported native contract";
        for(const auto& name:names)if(!port_.available(name))return "Required native is unavailable: "+name;
        return {};
    }
    bool traffic()const{return traffic_;}bool peds()const{return peds_;}bool ambient()const{return ambient_;}
    WorldVehicleResult density(const std::string& kind,bool enabled,float value){
        if(!std::isfinite(value)||value<0||value>3)return {false,"Density must be between0 and3"};
        const std::string action="density."+kind;if(enabled){const auto why=blocked(action);if(!why.empty())return {false,why};}
        if(kind=="traffic"){traffic_=enabled;traffic_value_=value;}
        else if(kind=="peds"){peds_=enabled;ped_value_=value;}
        else if(kind=="ambient"){ambient_=enabled;ambient_value_=value;}
        else return {false,"Unknown population control"};
        return {true,enabled?"Population override enabled; game scripts can still control population":"Population override stopped; normal game rules resume next frame"};
    }
    void advance(bool busy,float traffic=1,float peds=1,float ambient=1){
        if((!traffic_&&!peds_&&!ambient_)||busy)return;
        if(std::isfinite(traffic)&&traffic>=0&&traffic<=3)traffic_value_=traffic;
        if(std::isfinite(peds)&&peds>=0&&peds<=3)ped_value_=peds;
        if(std::isfinite(ambient)&&ambient>=0&&ambient<=3)ambient_value_=ambient;
        auto apply=[&](const char* action,float value){if(blocked(action).empty())for(const auto& name:required(action))port_.call(name,{fslot(value)});};
        if(traffic_)apply("density.traffic",traffic_value_);
        if(peds_)apply("density.peds",ped_value_);
        if(ambient_)apply("density.ambient",ambient_value_);
    }
    void stop(){traffic_=peds_=ambient_=false;}
    WorldVehicleResult request_weather(std::uint32_t key){
        if(!key||std::none_of(weather_.begin(),weather_.end(),[&](const auto& row){return row.key==key;}))return {false,"Weather definition is not in the private prepared list"};
        const auto why=blocked("weather.type");if(!why.empty())return {false,why};
        port_.call("SET_WEATHER_TYPE",{key,1,1,0,fslot(0.f),0,1});return {true,"Weather requested; story weather may override it; live effect unverified"};
    }
    WorldVehicleResult vehicle(const std::string& action,float value=0){
        if(primary(action))return {false,"Use the observed vehicle action service; no direct request was sent"};
        const auto why=blocked(action);if(!why.empty())return {false,why};
        if(!std::isfinite(value))return {false,"Vehicle value is not finite"};
        const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!ped)return {false,"Player is unavailable"};
        const auto player_model=port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];
        const auto car=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0}));
        if(!car)return {false,"Enter a vehicle first"};
        const auto model=port_.call("GET_ENTITY_MODEL",{car.lo,car.hi})[0];
        auto same=[&]{const auto p=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(p.lo!=ped.lo||p.hi!=ped.hi)return false;
            const auto v=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0}));
            return v.lo==car.lo&&v.hi==car.hi&&model&&player_model&&port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]==player_model&&port_.call("GET_ENTITY_MODEL",{car.lo,car.hi})[0]==model&&(port_.call("DOES_ENTITY_EXIST",{car.lo,car.hi})[0]&255);};
        auto once=[&](auto&& mutation){if(!same())return false;mutation();return true;};
        bool okay=false;
        if(action=="doors.open") {okay=true;for(unsigned door=0;door<6;++door)if(!once([&]{port_.call("SET_VEHICLE_DOOR_OPEN",{car.lo,car.hi,door,0,1});})){okay=false;break;}}
        else if(action=="doors.close")okay=once([&]{port_.call("SET_VEHICLE_DOORS_SHUT",{car.lo,car.hi,1});});
        else if(action=="tyres.fix") {okay=true;for(unsigned tyre=0;tyre<8;++tyre)if(!once([&]{port_.call("SET_VEHICLE_TYRE_FIXED",{car.lo,car.hi,tyre});})){okay=false;break;}}
        else if(action=="engine.on"||action=="engine.off")okay=once([&]{port_.call("SET_VEHICLE_ENGINE_ON",{car.lo,car.hi,action=="engine.on",1,0});});
        else if(action=="gravity.on"||action=="gravity.off")okay=once([&]{port_.call("SET_VEHICLE_GRAVITY",{car.lo,car.hi,action=="gravity.on"});});
        else if(action=="interior.on"||action=="interior.off")okay=once([&]{port_.call("SET_VEHICLE_INTERIORLIGHT",{car.lo,car.hi,action=="interior.on"});});
        else if(action=="beam.on"||action=="beam.off")okay=once([&]{port_.call("SET_VEHICLE_FULLBEAM",{car.lo,car.hi,action=="beam.on"});});
        else if(action=="hazards.on"||action=="hazards.off"){okay=true;for(unsigned side=0;side<2;++side)if(!once([&]{port_.call("SET_VEHICLE_INDICATOR_LIGHTS",{car.lo,car.hi,side,action=="hazards.on"});})){okay=false;break;}}
        else if(action=="lights.normal"||action=="lights.on"||action=="lights.off")okay=once([&]{port_.call("SET_VEHICLE_LIGHTS",{car.lo,car.hi,action=="lights.normal"?0ull:action=="lights.off"?1ull:2ull});});
        else if(action=="locks.lock"||action=="locks.unlock")okay=once([&]{port_.call("SET_VEHICLE_DOORS_LOCKED",{car.lo,car.hi,action=="locks.lock"?2ull:1ull});});
        else if(action=="boost"&&value>=0&&value<=150)okay=once([&]{port_.call("SET_VEHICLE_FORWARD_SPEED",{car.lo,car.hi,fslot(value),0});});
        else if(action=="power"&&value>=0&&value<=300)okay=once([&]{port_.call("MODIFY_VEHICLE_TOP_SPEED",{car.lo,car.hi,fslot(value)});});
        else if(action=="maxspeed"&&value>=0&&value<=300)okay=once([&]{port_.call("SET_ENTITY_MAX_SPEED",{car.lo,car.hi,fslot(value)});});
        else if(action=="stop")okay=once([&]{port_.call("SET_ENTITY_VELOCITY",{car.lo,car.hi,0,0});});
        else if(action=="upright")okay=once([&]{port_.call("SET_VEHICLE_ON_GROUND_PROPERLY",{car.lo,car.hi,1,0,0});});
        else return {false,"Vehicle value or operation is unsupported"};
        return {okay,okay?"Vehicle request sent; live effect unverified":"Player or vehicle changed; remaining requests stopped"};
    }
private:
    NativePort& port_;std::function<bool()> qualified_;std::vector<Weather> weather_;
    std::function<VehicleControlQualification()> vehicle_profile_;
    NativeVehicleHopPort driver_{port_,[this]{const auto q=vehicle_profile_?vehicle_profile_():VehicleControlQualification{};return VehicleHopQualification{q.process_token,q.driver,q.host_ready};}};
    VehicleHopState expected_{};WorldVehicleResult vehicle_result_;std::string vehicle_action_;float vehicle_value_{},vehicle_before_{};Vec3 desired_velocity_{};
    std::uint64_t vehicle_deadline_{},vehicle_next_{},vehicle_token_{};unsigned vehicle_agree_{},vehicle_observed_{};bool vehicle_dispatched_{};
    static bool primary(const std::string& action){return action=="repair"||action=="clean"||action=="upright"||action=="stop"||action=="boost";}
    std::string vehicle_blocked(const std::string& action)const{
        if(!vehicle_profile_)return "Current vehicle action qualification is unavailable";
        const auto q=vehicle_profile_();
        if(const auto why=driver_.blocked();!why.empty())return why;
        if((action=="repair"&&!q.repair)||(action=="clean"&&!q.clean)||(action=="upright"&&!q.upright)||(action=="boost"&&!q.boost))return "This vehicle operation has not passed current-process contract qualification";
        const auto names=action=="repair"?std::vector<const char*>{"SET_VEHICLE_FIXED","GET_VEHICLE_ENGINE_HEALTH"}:action=="clean"?std::vector<const char*>{"SET_VEHICLE_DIRT_LEVEL"}:action=="upright"?std::vector<const char*>{"SET_VEHICLE_ON_GROUND_PROPERLY","GET_ENTITY_UPRIGHT_VALUE"}:action=="boost"?std::vector<const char*>{"GET_ENTITY_FORWARD_VECTOR"}:std::vector<const char*>{};
        for(const auto* name:names)if(!port_.available(name))return "Required vehicle action native is unavailable";
        return {};
    }
    void finish_vehicle(bool ok,bool verified,std::string message){vehicle_result_.ok=ok;vehicle_result_.verified=verified;vehicle_result_.pending=false;vehicle_result_.message=std::move(message);}
    bool traffic_{},peds_{},ambient_{};float traffic_value_{1},ped_value_{1},ambient_value_{1};
    static std::vector<std::string> required(const std::string& action){
        if(action=="density.traffic")return {"SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME","SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME","SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"};
        if(action=="density.peds")return {"SET_PED_DENSITY_MULTIPLIER_THIS_FRAME","SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME"};
        if(action=="density.ambient")return {"_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME"};
        if(action=="weather.type")return {"SET_WEATHER_TYPE"};
        std::string native;
        if(action=="doors.open")native="SET_VEHICLE_DOOR_OPEN";else if(action=="doors.close")native="SET_VEHICLE_DOORS_SHUT";
        else if(action=="tyres.fix")native="SET_VEHICLE_TYRE_FIXED";
        else if(action.starts_with("engine."))native="SET_VEHICLE_ENGINE_ON";
        else if(action.starts_with("gravity."))native="SET_VEHICLE_GRAVITY";
        else if(action.starts_with("interior."))native="SET_VEHICLE_INTERIORLIGHT";
        else if(action.starts_with("beam."))native="SET_VEHICLE_FULLBEAM";
        else if(action.starts_with("hazards."))native="SET_VEHICLE_INDICATOR_LIGHTS";
        else if(action.starts_with("lights."))native="SET_VEHICLE_LIGHTS";
        else if(action.starts_with("locks."))native="SET_VEHICLE_DOORS_LOCKED";
        else if(action=="boost")native="SET_VEHICLE_FORWARD_SPEED";else if(action=="power")native="MODIFY_VEHICLE_TOP_SPEED";
        else if(action=="maxspeed")native="SET_ENTITY_MAX_SPEED";else if(action=="stop")native="SET_ENTITY_VELOCITY";
        else if(action=="upright")native="SET_VEHICLE_ON_GROUND_PROPERLY";
        if(native.empty())return {};return {"PLAYER_PED_ID","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","GET_VEHICLE_PED_IS_USING",native};
    }
};
}
