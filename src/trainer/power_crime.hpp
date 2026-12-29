// SPDX-License-Identifier: GPL-3.0-or-later
// Original pulse-scoped wanted escalation. This requests an engine wanted
// level; it does not claim that police spawned, witnessed a crime or arrived.
#pragma once
#include "host_abi.hpp"
#include <algorithm>
#include <functional>
#include <optional>
#include <string>
namespace mandy {
struct PowerCrimeProfile {std::uint64_t process{};bool verified{},never_wanted{};};
// Each distinct use contributes at most once, regardless of crowd size.
// Charge dissipates with time. Never carry it through an actor or session change.
class PowerSuspicion {
    Entity player_{};std::uint64_t model_{},session_{},last_{},first_{},raised_{};
    bool primed_{},cooling_{};
public:
    void clear(){*this={};}
    bool observe(Entity e,std::uint64_t model,std::uint64_t session,std::uint64_t id,std::uint64_t now){
        if(!session||!id||!e||!model)return false;
        if(session!=session_||model!=model_||e.lo!=player_.lo||e.hi!=player_.hi){
            clear();player_=e;session_=session;model_=model;
        }
        if(id<=last_)return false;
        last_=id;
        if(cooling_&&now-raised_<12000)return false;
        if(!primed_||now-first_>30000){primed_=true;first_=now;return false;}
        primed_=false;cooling_=true;raised_=now;return true;
    }
};
class PowerCrime {
public:
    PowerCrime(NativePort& port,std::function<PowerCrimeProfile()> profile):port_(port),profile_(std::move(profile)){}
    bool active()const{return active_;}
    void reset_suspicion(){suspicion_.clear();}
    // Called only after a confirmed submission to a revalidated actor or vehicle.
    bool effect(std::uint64_t pulse,std::uint64_t now){
        try{
            const auto q=profile_?profile_():PowerCrimeProfile{};
            if(!q.verified||!q.process||q.never_wanted){reset_suspicion();return false;}
            if(active_||!port_.checked_calls_available())return false;
            const auto who=read("PLAYER_PED_ID",{});if(!who)return false;
            const auto actor=slot_value<Entity>(*who);if(!actor||!exists(actor))return false;
            const auto model=read("GET_ENTITY_MODEL",{actor.lo,actor.hi});
            if(!model||!suspicion_.observe(actor,(*model)[0],q.process,pulse,now))return false;
            return submit(pulse,1,now);
        }catch(...){return false;}
    }
    bool verified()const{return verified_;}
    unsigned requested_level()const{return requested_;}
    unsigned observed_level()const{return observed_;}
    std::uint64_t request_id()const{return request_id_;}
    bool explicit_level_request()const{return explicit_level_;}
    std::optional<unsigned> current_level()const{return current_level_;}
    const std::string& message()const{return message_;}
    void refresh_current(std::uint64_t now){
        if(now<observe_at_)return;observe_at_=now+250;current_level_.reset();
        try{
            const auto q=profile_?profile_():PowerCrimeProfile{};
            if(!q.verified||!q.process||!port_.checked_calls_available())return;
            const auto actor=read("PLAYER_PED_ID",{});if(!actor)return;const auto e=slot_value<Entity>(*actor);if(!e||!exists(e))return;
            const auto value=read("GET_PLAYER_WANTED_LEVEL",{e.lo,e.hi});if(value&&(*value)[0]<=6)current_level_=static_cast<unsigned>((*value)[0]);
        }catch(...){current_level_.reset();}
    }
    // pulse_id is a nonzero, monotonically increasing ID per process, emitted
    // once after a completed area effect. affected counts successful subjects,
    // not scanned candidates. Repeated IDs never repeat an escalation.
    bool submit(std::uint64_t pulse_id,unsigned affected,std::uint64_t now){
        return begin(pulse_id,affected,{},now);
    }
    // Explicit level selection has its own ID domain; affected-count policy is
    // unchanged and cannot be faked to manufacture a six-star pulse.
    bool request_level(std::uint64_t id,unsigned desired,std::uint64_t now){
        if(desired>6){message_="Choose wanted level 0 through 6";return false;}
        reset_suspicion();
        return begin(id,0,desired,now);
    }
private:
    bool begin(std::uint64_t id,unsigned affected,std::optional<unsigned> desired,std::uint64_t now){
        if(active_)return false;
        verified_=false;
        try{
            const auto q=profile_?profile_():PowerCrimeProfile{};
            if(q.process!=process_){process_=q.process;last_pulse_=last_level_=0;current_level_.reset();}
            auto& previous=desired?last_level_:last_pulse_;
            if(!q.process||!id||id<=previous||now>UINT64_MAX-3000){message_="Wanted request already accounted for or process/clock unavailable";return false;}
            previous=id;request_id_=id;explicit_level_=desired.has_value();clearing_=desired&&*desired==0;
            if(!q.verified||!port_.checked_calls_available()){message_="Power wanted response is not qualified";return false;}
            if(q.never_wanted&&!clearing_){message_="Never wanted preserves your preference; no escalation requested";return false;}
            if(!desired&&!affected){message_="No affected subjects; no wanted escalation requested";return false;}
            for(auto name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_MAX_WANTED_LEVEL","GET_PLAYER_WANTED_LEVEL"})if(!port_.available(name)){message_="Wanted response native unavailable";return false;}
            if(!port_.available(clearing_?"CLEAR_PLAYER_WANTED_LEVEL":"VI_RAISE_PLAYER_WANTED_LEVEL")){message_="Wanted mutation native unavailable";return false;}
            const auto player=read("PLAYER_PED_ID",{});if(!player)return unavailable();
            actor_=slot_value<Entity>(*player);if(!actor_||!exists(actor_))return unavailable();
            const auto model=read("GET_ENTITY_MODEL",{actor_.lo,actor_.hi});
            const auto cap=read("GET_MAX_WANTED_LEVEL",{}),wanted=read("GET_PLAYER_WANTED_LEVEL",{actor_.lo,actor_.hi});
            if(!model||!cap||!wanted||!(*model)[0]||(*cap)[0]>6||(*wanted)[0]>6)return unavailable();
            model_=(*model)[0];observed_=static_cast<unsigned>((*wanted)[0]);
            if(!clearing_&&!(*cap)[0]){message_="Wanted limit is zero; no escalation requested";return false;}
            // Product severity policy inside the original bounded 1..6 level
            // contract. Never modify the game's global wanted cap.
            requested_=clearing_?0:std::min<unsigned>(desired?*desired:std::min(4u,observed_+1),static_cast<unsigned>((*cap)[0]));
            if(!clearing_&&observed_>=requested_){message_="Existing wanted level already meets the response; no change";return false;}
            if(!same_player())return unavailable();
            const auto latest=read("GET_PLAYER_WANTED_LEVEL",{actor_.lo,actor_.hi}),latest_cap=read("GET_MAX_WANTED_LEVEL",{});
            if(!latest||!latest_cap||(*latest)[0]>6||(*latest_cap)[0]>6)return unavailable();
            if(!clearing_&&!(*latest_cap)[0]){message_="Wanted limit changed to zero; no escalation requested";return false;}
            requested_=std::min(requested_,static_cast<unsigned>((*latest_cap)[0]));observed_=static_cast<unsigned>((*latest)[0]);
            if(!desired)requested_=std::min(requested_,observed_+1);
            if(!clearing_&&observed_>=requested_){message_="Existing wanted level already meets the response; no change";return false;}
            active_=true;agreements_=0;next_=now+100;deadline_=now+3000;
            const auto result=clearing_?port_.checked_call("CLEAR_PLAYER_WANTED_LEVEL",{actor_.lo,actor_.hi}):port_.checked_call("VI_RAISE_PLAYER_WANTED_LEVEL",{actor_.lo,actor_.hi,requested_});
            if(result.state==NativeCallState::NotSubmitted||result.state==NativeCallState::Unavailable){active_=false;message_="Wanted request was not submitted; pulse will not be retried";return false;}
            message_="Wanted level "+std::to_string(requested_)+" requested once; waiting for engine readback";
            return true;
        }catch(...){message_="Wanted outcome uncertain; no request repeated";return active_;}
    }
public:
    void advance(std::uint64_t now){
        if(!active_||now<next_)return;next_=now+100;
        try{
            if(!same_player()){active_=false;message_="Player, process or wanted preference changed; no further escalation";return;}
            const auto level=read("GET_PLAYER_WANTED_LEVEL",{actor_.lo,actor_.hi});
            if(level&&(*level)[0]<=6){
                observed_=static_cast<unsigned>((*level)[0]);current_level_=observed_;
                if(clearing_?observed_==0:observed_>=requested_){agreements_=agreements_&&agreement_level_==observed_?agreements_+1:1;agreement_level_=observed_;}else agreements_=0;
                if(agreements_>=3){active_=false;verified_=true;message_="Engine wanted level "+std::to_string(observed_)+" confirmed on three reads; police arrival unverified";return;}
            }else agreements_=0;
            if(now>=deadline_){active_=false;message_="Wanted escalation unconfirmed; no request repeated";}
        }catch(...){agreements_=0;if(now>=deadline_){active_=false;message_="Wanted readback unavailable; no request repeated";}}
    }
private:
    PowerSuspicion suspicion_{};
    NativePort& port_;std::function<PowerCrimeProfile()> profile_;Entity actor_{};
    std::uint64_t process_{},model_{},last_pulse_{},last_level_{},request_id_{},next_{},deadline_{},observe_at_{};
    unsigned requested_{},observed_{},agreements_{},agreement_level_{};bool active_{},verified_{},explicit_level_{},clearing_{};std::optional<unsigned> current_level_;
    std::string message_{"No power wanted response requested"};
    std::optional<Slots> read(std::string_view name,std::initializer_list<std::uint64_t> args){const auto r=port_.checked_call(name,args);return r.state==NativeCallState::Returned?std::optional<Slots>{r.values}:std::nullopt;}
    bool exists(Entity e){const auto r=read("DOES_ENTITY_EXIST",{e.lo,e.hi});return r&&((*r)[0]&255);}
    bool unavailable(){message_="Current player or wanted readback unavailable; no escalation requested";return false;}
    bool same_player(){
        const auto q=profile_?profile_():PowerCrimeProfile{};
        if(!q.verified||(q.never_wanted&&!clearing_)||!q.process||q.process!=process_)return false;
        const auto r=read("PLAYER_PED_ID",{});if(!r)return false;const auto e=slot_value<Entity>(*r);
        if(e.lo!=actor_.lo||e.hi!=actor_.hi||!exists(e))return false;
        const auto m=read("GET_ENTITY_MODEL",{e.lo,e.hi});return m&&(*m)[0]==model_;
    }
};
}
