// SPDX-License-Identifier: GPL-3.0-or-later
// Original setting ownership and once-only held-target handoff; no game calls.
#pragma once
#include "power_session.hpp"
#include <string>
namespace mandy {
class HumanJumpSupport {
    std::optional<PowerIdentity> actor_;std::uint64_t due_{};bool supported_{};
public:
    bool supported()const{return supported_;}
    bool observe(NativePort& port,const std::optional<PowerIdentity>& actor,bool qualified,std::uint64_t now){
        if(!qualified||!actor||!actor->alive){actor_.reset();supported_=false;return false;}
        const bool same=actor_&&actor_->entity.lo==actor->entity.lo&&actor_->entity.hi==actor->entity.hi&&actor_->model==actor->model&&actor_->process==actor->process;
        if(same&&now<due_)return supported_;
        actor_=actor;due_=now+250;supported_=false;
        try{
            const auto e=actor->entity;const auto exists=port.checked_call("DOES_ENTITY_EXIST",{e.lo,e.hi});
            if(exists.state!=NativeCallState::Returned||!exists.values[0])return false;
            const auto human=port.checked_call("IS_PED_HUMAN",{e.lo,e.hi});
            const auto model=port.checked_call("GET_ENTITY_MODEL",{e.lo,e.hi});
            const auto current=port.checked_call("PLAYER_PED_ID",{});const auto ped=slot_value<Entity>(current.values);
            supported_=human.state==NativeCallState::Returned&&human.values[0]&&model.state==NativeCallState::Returned&&model.values[0]==actor->model&&current.state==NativeCallState::Returned&&ped.lo==e.lo&&ped.hi==e.hi;
        }catch(...){supported_=false;}
        return supported_;
    }
};
class OwnedPowerToggle {
    bool owned_{},before_{};
public:
    bool owned()const{return owned_;}
    std::optional<bool> update(bool requested,bool qualified,bool current){
        if(requested&&qualified&&!owned_){owned_=true;before_=current;if(!current)return true;}
        else if(owned_&&(!requested||!qualified)){owned_=false;if(current!=before_)return before_;}
        return {};
    }
};
class HeldPowerHandoff {
    std::optional<PowerIdentity> actor_;unsigned command_{};std::uint64_t deadline_{};
    std::string status_{"No held-target handoff pending"};
public:
    bool pending()const{return command_!=0;}
    const std::string& status()const{return status_;}
    bool begin(unsigned command,PowerIdentity actor,std::uint64_t now){
        if(pending()||!command||!actor.entity||!actor.model||!actor.process||!actor.alive||now>UINT64_MAX-10000)return false;
        command_=command;actor_=actor;deadline_=now+10000;status_="Releasing the held target before the selected power";return true;
    }
    void cancel(std::string why){command_=0;actor_.reset();status_=std::move(why);}
    std::optional<unsigned> poll(std::uint64_t now,const std::optional<PowerIdentity>& actor,bool allowed,bool cleanup_pending){
        if(!pending())return {};
        if(!allowed||!actor||!actor->alive||!actor_||actor->entity.lo!=actor_->entity.lo||actor->entity.hi!=actor_->entity.hi||actor->model!=actor_->model||actor->process!=actor_->process){cancel("Power cancelled after input or player changed; no action submitted");return {};}
        if(now>=deadline_){cancel("Held-target cleanup did not finish; power was not submitted or repeated");return {};}
        if(cleanup_pending)return {};
        const auto command=command_;command_=0;actor_.reset();status_="Held target released; selected power dispatched once";return command;
    }
};
}
