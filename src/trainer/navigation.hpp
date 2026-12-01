// Original nonblocking waypoint travel with qualified collision/freeze natives.
#pragma once
#include "host_abi.hpp"
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <utility>
namespace mandy {
class WaypointTravel {
public:
    explicit WaypointTravel(NativePort& port):port_(port){}
    void configure(std::function<bool()> qualified){if(!active_)qualified_=std::move(qualified);}
    bool start(std::uint64_t now){
        if(active_){message_="Waypoint travel is already running";return false;}
        verified_=false;
        if(!qualified_||!qualified_()){message_="Waypoint/collision native profile is not qualified";return false;}
        for(const auto* name:required)if(!port_.available(name)){message_=std::string("Missing native: ")+name;return false;}
        if(!(port_.call("IS_WAYPOINT_ACTIVE",{})[0]&0xff)){message_="Place a waypoint on the map first";return false;}
        return startAt(slot_value<Vec3>(port_.call("_GET_WAYPOINT_COORDS",{})),now,true);
    }
    bool startAt(Vec3 destination,std::uint64_t now,bool ground=false){
        if(active_){message_="Travel is already running";return false;}
        verified_=false;
        if(!qualified_||!qualified_()){message_="Travel/collision native profile is not qualified";return false;}
        for(const auto* name:required)if(!port_.available(name)){message_=std::string("Missing native: ")+name;return false;}
        target_=destination;ped_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!ped_||!valid(target_)){message_="Player or waypoint is unavailable";return false;}
        model_=port_.call("GET_ENTITY_MODEL",{ped_.lo,ped_.hi})[0];origin_=position();
        if(!model_||!subject_exists()||!valid(origin_)){message_="Current player position/model is unavailable";return false;}
        if(frozen()){message_="Player is frozen by the game or an interaction; exit it before travelling";return false;}
        active_=true;verified_=false;moved_=freeze_owned_=thaw_requested_=cancel_requested_=false;stable_=0;stage_=ground?Stage::Ground:Stage::Preparing;deadline_=now+15000;poll_at_=now;
        focus(target_);message_=ground?"Loading waypoint ground and collision":"Preparing exact XYZ travel and collision; requested Z is preserved";return true;
    }
    // Explicit user recovery only: release the current actor's physical freeze.
    // This does not clear tasks, change player control, move, or set streaming focus.
    bool unfreeze(std::uint64_t now){
        if(active_){message_="Travel or freeze cleanup is already running";return false;}
        verified_=false;
        if(!qualified_||!qualified_()){message_="Freeze recovery native profile is not qualified";return false;}
        for(const auto* name:recovery_required)if(!port_.available(name)){message_=std::string("Missing native: ")+name;return false;}
        ped_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!ped_){message_="Current player is unavailable";return false;}
        model_=port_.call("GET_ENTITY_MODEL",{ped_.lo,ped_.hi})[0];
        if(!model_||!subject_exists()){message_="Current player model/reference is unavailable";return false;}
        const auto confirmed=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(confirmed.lo!=ped_.lo||confirmed.hi!=ped_.hi){message_="Player changed before freeze release; no release sent";return false;}
        active_=true;verified_=false;moved_=freeze_owned_=thaw_requested_=focus_owned_=cancel_requested_=false;
        stage_=Stage::Recovery;stable_=0;false_since_=0;deadline_=now+5000;poll_at_=now+100;
        port_.call("FREEZE_ENTITY_POSITION",{ped_.lo,ped_.hi,0});
        message_="Explicit freeze release requested; waiting for stable physical acknowledgement";return true;
    }
    void advance(std::uint64_t now){
        if(!active_||(now<poll_at_&&!cancel_requested_))return;poll_at_=now+100;
        if(!qualified_||!qualified_()){message_="Waypoint profile unavailable; mutation and cleanup deferred";return;}
        if(stage_==Stage::Cleanup){if(thaw())complete(pending_verified_,pending_message_);else message_="Travel cleanup pending; waiting for owned freeze release acknowledgement";return;}
        if(cancel_requested_){finish(false,"Waypoint travel cancelled");return;}
        const auto player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(player.lo!=ped_.lo||player.hi!=ped_.hi||!subject_exists()){finish(false,"Player changed; waypoint travel stopped");return;}
        if(now>=deadline_){finish(false,stage_==Stage::Recovery?"Explicit freeze release was not confirmed; no repeated release was sent":stage_==Stage::Releasing?"Player freeze release was not acknowledged":moved_?"Destination collision/arrival timed out":"Ground or player-freeze preparation timed out; player was not moved");return;}
        if(stage_==Stage::Recovery){
            poll_at_=now+250;
            if(frozen()){stable_=0;false_since_=0;message_="Explicit release pending; player is still frozen";return;}
            if(!stable_)false_since_=now;
            ++stable_;
            if(stable_>=3&&now-false_since_>=500)finish(true,"Player physical freeze release confirmed");
            return;
        }
        if(stage_==Stage::Ground){
            collision();const Vec3 probe{target_.x,target_.y,2000.f};float ground=std::numeric_limits<float>::quiet_NaN();alignas(16) std::array<float,4> normal{};
            const bool found=(port_.call("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD",{xy_slot(probe),fslot(probe.z),reinterpret_cast<std::uintptr_t>(&ground),reinterpret_cast<std::uintptr_t>(normal.data())})[0]&0xff)!=0;
            if(!found||!std::isfinite(ground)||ground< -1000.f||ground>2000.f||!std::isfinite(normal[2])||normal[2]<.6f)return;
            target_.z=ground+1.f;focus(target_);collision();
            freeze_or_relocate(now);return;
        }
        if(stage_==Stage::Preparing){collision();freeze_or_relocate(now);return;}
        if(stage_==Stage::Freezing){if(frozen())relocate(now);return;}
        collision();poll_at_=now+500;
        if(!matches(position())){finish(false,"Player left the requested waypoint; no repeated teleport");return;}
        const bool resident=(port_.call("HAS_COLLISION_LOADED_AROUND_ENTITY",{ped_.lo,ped_.hi})[0]&0xff)!=0;
        if(stage_==Stage::Collision){
            if(!resident){stable_=0;return;}if(++stable_<2)return;
            stage_=Stage::Releasing;stable_=0;deadline_=now+5000;message_="Collision is resident; waiting for owned freeze release acknowledgement";
            if(thaw()){stage_=Stage::Settling;message_="Collision is resident; checking arrival after confirmed release";}return;
        }
        if(!resident){finish(false,"Destination collision became unavailable after release");return;}
        if(stage_==Stage::Releasing){if(thaw()){stage_=Stage::Settling;stable_=0;deadline_=now+5000;message_="Owned freeze release confirmed; checking settled arrival";}return;}
        if(frozen()){finish(false,"Player was frozen again by the game; arrival was not confirmed");return;}
        if(++stable_>=3)finish(true,"Arrived at target; collision and settled position confirmed");
    }
    void cancel(){if(active_){cancel_requested_=true;if(qualified_&&qualified_())finish(false,"Waypoint travel cancelled");else message_="Cancel requested; waiting for qualified cleanup";}}
    bool active()const{return active_;}bool verified()const{return verified_;}
    Vec3 origin()const{return origin_;}Vec3 target()const{return target_;}
    const std::string& message()const{return message_;}
    inline static constexpr std::array required{"IS_WAYPOINT_ACTIVE","_GET_WAYPOINT_COORDS","PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","SET_ENTITY_COORDS","SET_FOCUS_POS_AND_VEL","CLEAR_FOCUS","REQUEST_COLLISION_AT_COORD","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD","FREEZE_ENTITY_POSITION","_IS_ENTITY_FROZEN","HAS_COLLISION_LOADED_AROUND_ENTITY"};
private:
    inline static constexpr std::array recovery_required{"PLAYER_PED_ID","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","FREEZE_ENTITY_POSITION","_IS_ENTITY_FROZEN"};
    enum class Stage{Ground,Preparing,Freezing,Collision,Releasing,Settling,Cleanup,Recovery};
    NativePort& port_;std::function<bool()> qualified_;Entity ped_{};Vec3 origin_{},target_{};std::uint64_t model_{},poll_at_{},deadline_{},false_since_{};unsigned stable_{};
    Stage stage_{Stage::Ground};bool active_{},verified_{},focus_owned_{},moved_{},freeze_owned_{},thaw_requested_{},cancel_requested_{},pending_verified_{};std::string pending_message_{};std::string message_{"No waypoint travel requested"};
    static bool valid(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<100000.f&&std::abs(p.y)<100000.f&&std::abs(p.z)<10000.f;}
    Vec3 position(){return slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped_.lo,ped_.hi,1}));}
    bool matches(Vec3 p)const{return valid(p)&&std::abs(p.x-target_.x)<5.f&&std::abs(p.y-target_.y)<5.f&&std::abs(p.z-target_.z)<2.5f;}
    bool subject_exists(){return (port_.call("DOES_ENTITY_EXIST",{ped_.lo,ped_.hi})[0]&0xff)&&port_.call("GET_ENTITY_MODEL",{ped_.lo,ped_.hi})[0]==model_;}
    void focus(Vec3 p){port_.call("SET_FOCUS_POS_AND_VEL",{xy_slot(p),fslot(p.z),0,0});focus_owned_=true;}
    void collision(){port_.call("REQUEST_COLLISION_AT_COORD",{xy_slot(target_),fslot(target_.z)});}
    void move(Vec3 p){port_.call("SET_ENTITY_COORDS",{ped_.lo,ped_.hi,xy_slot(p),fslot(p.z),0,0,0,0,fslot(-1.f)});}
    bool frozen(){return (port_.call("_IS_ENTITY_FROZEN",{ped_.lo,ped_.hi})[0]&0xff)!=0;}
    void freeze_or_relocate(std::uint64_t now){
        // A game-owned freeze can begin while ground/streaming preparation waits.
        // It is not our acknowledgement and must never authorize relocation.
        if(frozen()){finish(false,"Player became frozen by the game before travel; player was not moved");return;}
        freeze_owned_=true;thaw_requested_=false;port_.call("FREEZE_ENTITY_POSITION",{ped_.lo,ped_.hi,1});stage_=Stage::Freezing;deadline_=now+5000;message_="Waiting for player freeze before relocation";
    }
    void relocate(std::uint64_t now){move(target_);moved_=true;stage_=Stage::Collision;stable_=0;deadline_=now+15000;poll_at_=now+500;message_="Player held at waypoint while destination collision loads";}
    bool thaw(){
        if(!freeze_owned_)return true;
        if(!subject_exists())return false; // Never redirect cleanup to a changed actor.
        if(!thaw_requested_){port_.call("FREEZE_ENTITY_POSITION",{ped_.lo,ped_.hi,0});thaw_requested_=true;}
        if(frozen())return false;
        freeze_owned_=false;return true;
    }
    void finish(bool verified,std::string message){
        // Roll back only our still-frozen, unchanged target before releasing
        // it into missing collision. Never replace a later actor relocation.
        if(!verified&&moved_&&stage_==Stage::Collision&&freeze_owned_&&subject_exists()&&(port_.call("_IS_ENTITY_FROZEN",{ped_.lo,ped_.hi})[0]&0xff)&&matches(position())){
            focus(origin_);port_.call("REQUEST_COLLISION_AT_COORD",{xy_slot(origin_),fslot(origin_.z)});move(origin_);message+="; returned to original position";
        }
        pending_verified_=verified;pending_message_=std::move(message);stage_=Stage::Cleanup;
        if(thaw())complete(pending_verified_,pending_message_);
        else message_="Travel cleanup pending; waiting for owned freeze release acknowledgement";
    }
    void complete(bool verified,std::string message){
        active_=false;verified_=verified;message_=std::move(message);
        if(focus_owned_){port_.call("CLEAR_FOCUS",{});focus_owned_=false;}
    }
};
}
