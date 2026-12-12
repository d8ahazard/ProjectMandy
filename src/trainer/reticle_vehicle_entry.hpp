// SPDX-License-Identifier: GPL-3.0-or-later
// Original one-shot free-seat entry. No roof relocation, freeze or task clear.
#pragma once
#include "host_abi.hpp"
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>

namespace mandy {
struct ReticleVehicleEntryQualification {std::uint64_t process_token{};bool verified{},host_ready{},offline{};};
struct ReticleVehicleEntryResult {bool ok{},pending{},submitted{},verified{};std::string message;int seat{-2};};
class ReticleVehicleEntry {
public:
    using Profile=std::function<ReticleVehicleEntryQualification()>;
    ReticleVehicleEntry(NativePort& native,Profile profile):native_(native),profile_(std::move(profile)){}
    bool active()const{return result_.pending;}
    const ReticleVehicleEntryResult& result()const{return result_;}
    std::string blocked()const{
        const auto q=qualification();
        if(!q.process_token||!q.verified||!q.host_ready||!q.offline)return "Vehicle entry requires current-process seat qualification and a local gameplay session";
        if(!native_.checked_calls_available())return "Vehicle entry requires native-call outcome reporting";
        for(const auto* name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","IS_PED_HUMAN","IS_ENTITY_A_VEHICLE","IS_ENTITY_DEAD","NETWORK_GET_ENTITY_IS_NETWORKED","GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS","IS_VEHICLE_SEAT_FREE","GET_PED_IN_VEHICLE_SEAT","SET_PED_INTO_VEHICLE","GET_VEHICLE_PED_IS_USING"})
            if(!native_.available(name))return "A qualified vehicle-seat binding is unavailable";
        return {};
    }
    bool begin(Entity target,std::uint64_t now){
        if(active())return false; // retain the correlated pending result
        result_={};agree_=mismatches_=0;uncertain_=false;
        if(const auto why=blocked();!why.empty())return refuse(why);
        try{
            process_=qualification().process_token;
            actor_=entity("PLAYER_PED_ID",{});target_=target;
            if(actor_&&bit("DOES_ENTITY_EXIST",actor_)&&!bit("IS_PED_HUMAN",actor_))return refuse("Use a human player model to board a vehicle");
            if(!actor_||!target_||same(actor_,target_)||!valid())return refuse("A living local player and vehicle are required");
            actor_model_=read("GET_ENTITY_MODEL",{actor_.lo,actor_.hi})[0];
            target_model_=read("GET_ENTITY_MODEL",{target_.lo,target_.hi})[0];
            if(!actor_model_||!target_model_)return refuse("Player or vehicle model is unavailable");
            if(same(entity("GET_VEHICLE_PED_IS_USING",{actor_.lo,actor_.hi,0}),target_))return refuse("You are already in this vehicle");
            const auto passengers=static_cast<std::int32_t>(read("GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS",{target_.lo,target_.hi})[0]);
            // Zero also represents a missing seat component in this title.
            // Refuse that ambiguity instead of entering a seatless entity.
            if(passengers<1||passengers>15)return refuse("This vehicle has no qualified multi-seat layout");
            int seat=-2;
            for(int candidate=-1;candidate<passengers;++candidate)if(free(candidate)){seat=candidate;break;}
            if(seat==-2)return refuse("This vehicle has no empty seat; existing occupants stay in place");
            if(!free(seat)||!current())return refuse("Player, vehicle or selected seat changed; nothing submitted");
            result_={true,true,true,false,"One free-seat entry submitted; checking the current vehicle",seat};
            deadline_=now+3000;next_=now;
            // The engine rechecks a specific seat and refuses an occupant.
            const auto reply=native_.checked_call("SET_PED_INTO_VEHICLE",{actor_.lo,actor_.hi,target_.lo,target_.hi,static_cast<std::uint64_t>(static_cast<std::int64_t>(seat))});
            if(reply.state==NativeCallState::NotSubmitted||reply.state==NativeCallState::Unavailable){result_.pending=result_.submitted=result_.ok=false;result_.message="Seat entry was not submitted";return false;}
            if(reply.state!=NativeCallState::Returned){uncertain_=true;result_.message="Seat entry outcome is pending; no repeat request will be sent";}
            return true;
        }catch(...){
            if(result_.submitted){uncertain_=true;result_.pending=true;result_.message="Seat entry outcome is pending; no repeat request will be sent";return true;}
            return refuse("Vehicle-seat observation failed; no entry submitted");
        }
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!active()||!allowed||now<next_)return;
        next_=now+100;
        try{
            if(!blocked().empty()){agree_=mismatches_=0;result_.ok=false;result_.message="Seat qualification is temporarily unavailable; submitted intent remains pending";return;}
            if(identity_changed()){result_.ok=result_.pending=false;result_.message="Original player or process changed; entry observation abandoned without retargeting or resubmission";return;}
            if(!current()){agree_=mismatches_=0;result_.ok=false;result_.message="Player or vehicle observation is unavailable; submitted entry remains pending";return;}
            const auto actual=entity("GET_VEHICLE_PED_IS_USING",{actor_.lo,actor_.hi,0});
            const auto occupant=entity("GET_PED_IN_VEHICLE_SEAT",{target_.lo,target_.hi,seat_slot()});
            if(same(actual,target_)&&same(occupant,actor_)){mismatches_=0;if(++agree_>=3){result_.ok=true;result_.pending=false;result_.verified=true;result_.message="Entered the selected free seat; player and seat readbacks agree";}}
            else{agree_=0;if(mismatches_&&same(actual,mismatch_vehicle_)&&same(occupant,mismatch_occupant_))++mismatches_;else{mismatch_vehicle_=actual;mismatch_occupant_=occupant;mismatches_=1;}}
            if(active()&&now>=deadline_){
                result_.ok=false;
                if(!uncertain_&&mismatches_>=3){result_.pending=false;result_.message="Seat entry did not confirm within three seconds; stable readbacks do not match, and no request was repeated";}
                else result_.message="Seat entry remains unconfirmed; read-only reconciliation continues without resubmission";
            }
        }catch(...){agree_=mismatches_=0;result_.message="Seat readback unavailable; submitted entry remains pending";}
    }
    void cancel(){if(active()){result_.ok=false;uncertain_=true;result_.message="Entry cancelled; existing submission will only be observed, never repeated";deadline_=0;}}
private:
    NativePort& native_;Profile profile_;ReticleVehicleEntryResult result_;
    Entity actor_{},target_{},mismatch_vehicle_{},mismatch_occupant_{};std::uint64_t process_{},actor_model_{},target_model_{},deadline_{},next_{};unsigned agree_{},mismatches_{};bool uncertain_{};
    ReticleVehicleEntryQualification qualification()const{return profile_?profile_():ReticleVehicleEntryQualification{};}
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    Slots read(const char* name,std::initializer_list<std::uint64_t> args){const auto reply=native_.checked_call(name,args);if(reply.state!=NativeCallState::Returned)throw std::runtime_error("Unconfirmed native observation");return reply.values;}
    Entity entity(const char* name,std::initializer_list<std::uint64_t> args){return slot_value<Entity>(read(name,args));}
    bool bit(const char* name,Entity e){return (read(name,{e.lo,e.hi})[0]&255)!=0;}
    bool valid(){return bit("DOES_ENTITY_EXIST",actor_)&&bit("DOES_ENTITY_EXIST",target_)&&bit("IS_PED_HUMAN",actor_)&&bit("IS_ENTITY_A_VEHICLE",target_)&&!bit("IS_ENTITY_DEAD",actor_)&&!bit("IS_ENTITY_DEAD",target_)&&!bit("NETWORK_GET_ENTITY_IS_NETWORKED",actor_)&&!bit("NETWORK_GET_ENTITY_IS_NETWORKED",target_);}
    bool current(){return blocked().empty()&&qualification().process_token==process_&&same(entity("PLAYER_PED_ID",{}),actor_)&&valid()&&read("GET_ENTITY_MODEL",{actor_.lo,actor_.hi})[0]==actor_model_&&read("GET_ENTITY_MODEL",{target_.lo,target_.hi})[0]==target_model_;}
    bool identity_changed(){
        if(qualification().process_token!=process_)return true;
        const auto first=entity("PLAYER_PED_ID",{}),second=entity("PLAYER_PED_ID",{});
        if(first&&same(first,second)&&!same(first,actor_))return true;
        if(!same(first,actor_)||!same(second,actor_))return false;
        const auto model1=read("GET_ENTITY_MODEL",{actor_.lo,actor_.hi})[0],model2=read("GET_ENTITY_MODEL",{actor_.lo,actor_.hi})[0];
        if(model1&&model1==model2&&model1!=actor_model_)return true;
        const auto target1=read("GET_ENTITY_MODEL",{target_.lo,target_.hi})[0],target2=read("GET_ENTITY_MODEL",{target_.lo,target_.hi})[0];
        return target1&&target1==target2&&target1!=target_model_;
    }
    bool free(int seat){return (read("IS_VEHICLE_SEAT_FREE",{target_.lo,target_.hi,static_cast<std::uint64_t>(static_cast<std::int64_t>(seat))})[0]&255)&&!entity("GET_PED_IN_VEHICLE_SEAT",{target_.lo,target_.hi,static_cast<std::uint64_t>(static_cast<std::int64_t>(seat))});}
    std::uint64_t seat_slot()const{return static_cast<std::uint64_t>(static_cast<std::int64_t>(result_.seat));}
    bool refuse(std::string why){result_={false,false,false,false,std::move(why),-2};return false;}
};
}
