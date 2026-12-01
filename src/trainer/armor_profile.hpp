// Original, condition-gated native armor profile fallback. No game memory writes.
#pragma once
#include "catalogue_features.hpp"
#include <array>
#include <functional>
#include <optional>

namespace mandy {
struct ArmorProfileHooks {
    // Includes fresh process, native spans and actual profile/definition registry proof.
    std::function<bool()> qualified;
    std::function<std::optional<std::uint32_t>(Entity)> read_override;
    std::function<bool(Entity,bool)> identity_guard;
};
class ArmorProfile {
public:
    explicit ArmorProfile(NativePort& port,ArmorProfileHooks hooks={}):port_(port),hooks_(std::move(hooks)){}
    void configure(ArmorProfileHooks hooks){if(!active_&&!held_)hooks_=std::move(hooks);}
    bool active()const{return active_;}
    bool held()const{return held_;}
    bool protective_verified()const{return protective_;}
    std::uint32_t prior_override()const{return prior_;}
    std::uint32_t current_override()const{return current_;}
    const std::string& stage()const{return stage_;}
    const std::string& message()const{return message_;}
    FeatureResult apply(std::uint64_t now){
        if(active_||held_)return response(false,"An armor profile request or restoration receipt is still held");
        protective_=false;
        try{
            if(!qualified()||!bindings())return response(false,"Fresh armor profile, recipe and native qualification unavailable");
            player_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(!player_||!exists(player_))return response(false,"Wait for a valid player");
            model_=port_.call("GET_ENTITY_MODEL",{player_.lo,player_.hi})[0];
            const auto index=port_.call("GET_PLAYER_INDEX",{})[0];
            persona_=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0]);
            if(!hooks_.identity_guard||!hooks_.identity_guard(player_,true))return response(false,"Identity snapshot unavailable; no armor profile change");
            const auto before=read_override();
            if(!before)return response(false,"Actual armor profile override could not be captured stably");
            prior_=current_=*before;
            if(!condition())return response(false,"Actual armor appearance condition is false; wear a supported vest first");
            // Re-check the subject and stable override immediately before the only setter.
            if(!same_player()||!identity_ok()||read_override()!=before||!qualified())return response(false,"Actor, identity or armor override changed before submission");
            deadline_=now+10000;next_poll_=now;active_=true;stage_="waiting-armor-definitions";
            if(prior_!=profile){
                held_=true; // A throwing transport may have submitted; retain the receipt.
                port_.call(setter,{player_.lo,player_.hi,profile});
            }
            message_="Armor profile submitted once; awaiting actual defined capacity and refill readback";
            return {true,message_};
        }catch(...){return fail("Armor profile transport failed; submission is not assumed canceled");}
    }
    void advance(std::uint64_t now){
        if(!active_||now<next_poll_)return;
        next_poll_=now+100;
        try{
            if(!qualified()||!same_player()||!identity_ok()){fail("Actor, qualification or protected identity changed after submission");return;}
            const auto value=read_override();
            if(!value){if(now>=deadline_)fail("Armor override readback remained unavailable");return;}
            current_=*value;
            if(current_!=profile){fail("Actual armor override no longer matches the submitted profile");return;}
            if(!condition()){fail("Supported armor appearance condition disappeared");return;}
            std::array<float,6> maxima{};
            for(unsigned i=0;i<6;++i){
                maxima[i]=float_value(port_.call("VI_GET_PED_VITAL_MAX",{player_.lo,player_.hi,i})[0]);
                if(!std::isfinite(maxima[i])||maxima[i]>10000){fail("Invalid actual armor capacity; no refill attempted");return;}
            }
            // This exact profile's actual registry defines part1 with capacity150.
            if(std::abs(maxima[1]-150.0f)>0.01f){if(now>=deadline_)fail("Qualified profile did not produce its measured armor definition");return;}
            for(unsigned i=0;i<6;++i)if(maxima[i]>0){
                if(!same_player()||!qualified()||!identity_ok()||read_override()!=std::optional<std::uint32_t>(profile)||!condition()){
                    fail("Armor subject or appearance changed before refill");return;
                }
                port_.call("VI_SET_PED_VITAL",{player_.lo,player_.hi,fslot(maxima[i]),i});
                const auto actual=float_value(port_.call("VI_GET_PED_VITAL",{player_.lo,player_.hi,i})[0]);
                const auto capacity=float_value(port_.call("VI_GET_PED_VITAL_MAX",{player_.lo,player_.hi,i})[0]);
                if(!std::isfinite(actual)||!std::isfinite(capacity)||std::abs(actual-maxima[i])>0.01f||std::abs(capacity-maxima[i])>0.01f){
                    fail("Armor refill or unchanged-capacity readback did not match");return;
                }
            }
            if(!same_player()||!identity_ok()){fail("Protected actor identity changed during armor readback");return;}
            active_=false;protective_=true;stage_="armor-values-confirmed";
            message_="Actual armor values refilled to existing capacity; damage absorption remains untested";
        }catch(...){fail("Armor readback transport failed; restoration receipt retained when unresolved");}
    }
    FeatureResult restore(){
        active_=false;protective_=false;
        try{
            if(!held_){stage_="unchanged";return response(true,"No addon-owned armor profile override to restore");}
            if(!qualified()||!same_player()||!identity_ok())return restoration_required("Original armor subject or qualification unavailable; receipt retained");
            auto value=read_override();
            if(!value)return restoration_required("Current armor override unreadable; receipt retained");
            current_=*value;
            if(current_==prior_){held_=false;stage_="restored";return response(true,"Original armor profile already restored");}
            if(current_!=profile)return restoration_required("Another system changed the armor override; it was not overwritten");
            port_.call(setter,{player_.lo,player_.hi,prior_});
            value=read_override();
            if(!value||*value!=prior_)return restoration_required("Original armor override restoration has not been confirmed");
            current_=*value;held_=false;stage_="restored";return response(true,"Original armor profile override restored and read back");
        }catch(...){return restoration_required("Armor restoration transport failed; receipt retained");}
    }
private:
    static constexpr std::uint32_t profile=0xa15c4005,appearance_condition=0x1868c65d;
    static constexpr const char* query="_0xEF6490AA6C162BBA";
    static constexpr const char* setter="_0x3A50383585BB93AA";
    NativePort& port_;ArmorProfileHooks hooks_;Entity player_{};
    std::uint64_t model_{},deadline_{},next_poll_{};std::uint32_t persona_{},prior_{},current_{};
    bool active_{},held_{},protective_{};std::string stage_{"idle"},message_{"Armor fallback has not run"};
    bool qualified()const{return hooks_.qualified&&hooks_.qualified();}
    bool bindings()const{for(const auto* name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH",query,setter,"VI_GET_PED_VITAL","VI_GET_PED_VITAL_MAX","VI_SET_PED_VITAL"})if(!port_.available(name))return false;return true;}
    bool exists(Entity p){return (port_.call("DOES_ENTITY_EXIST",{p.lo,p.hi})[0]&0xff)!=0;}
    bool same_player(){const auto actual=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(actual.lo!=player_.lo||actual.hi!=player_.hi||!exists(actual)||port_.call("GET_ENTITY_MODEL",{actual.lo,actual.hi})[0]!=model_)return false;
        const auto index=port_.call("GET_PLAYER_INDEX",{})[0];return static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0])==persona_;}
    bool identity_ok()const{return hooks_.identity_guard&&hooks_.identity_guard(player_,false);}
    bool condition(){return (port_.call(query,{player_.lo,player_.hi,appearance_condition})[0]&0xff)!=0;}
    std::optional<std::uint32_t> read_override()const{return hooks_.read_override?hooks_.read_override(player_):std::nullopt;}
    FeatureResult response(bool ok,std::string message){message_=std::move(message);return {ok,message_};}
    FeatureResult restoration_required(std::string message){stage_="restoration-required";return response(false,std::move(message));}
    FeatureResult fail(std::string reason){active_=false;protective_=false;
        if(held_){const auto cleanup=restore();message_=std::move(reason)+"; "+cleanup.message;if(cleanup.ok)stage_="failed-restored";return {false,message_};}
        stage_="failed";return response(false,std::move(reason));}
};
}
