// Original actor-owned, paced cheats. Qualification never implies live effect.
#pragma once
#include "host_abi.hpp"
#include <cmath>
#include <functional>
#include <optional>
#include <string>

namespace mandy {
struct TrainerCheatProfile {bool clip{},stamina{},ammo{};};
struct TrainerCheatResult {bool ok{};std::string message;std::uint64_t token{};bool pending{};};
class TrainerCheats {
public:
    explicit TrainerCheats(NativePort& port):port_(port){}
    void configure(std::function<TrainerCheatProfile()> profile,std::function<TrainerCheatResult(std::uint32_t,int,std::uint64_t)> refill,std::function<std::uint64_t()> confirmed={}){profile_=std::move(profile);refill_=std::move(refill);confirmed_=std::move(confirmed);last_profile_=this->profile();}
    TrainerCheatResult set_clip(bool value,std::uint64_t now){
        if(!value){clip_=false;if(!restore_clip())return reply(false,"No reload is off; previous player's cleanup awaits qualification");return reply(true,"Trainer no reload disabled");}
        if(!profile().clip||!available({"SET_PED_INFINITE_AMMO_CLIP"}))return reply(false,"No reload is unavailable for this game session");
        clip_=true;next_=now;advance(now,false);if(!clip_owner_)clip_=false;return reply(clip_owner_.has_value(),clip_owner_?"No reload flag submitted once; firing behavior requires gameplay verification":"No reload was not enabled; wait for a safely identified player");
    }
    TrainerCheatResult set_stamina(bool value,std::uint64_t now){
        if(!value){stamina_=false;if(!restore_stamina())return reply(false,"Stamina is off; original depletion setting awaits safe restoration");return reply(true,"Unlimited stamina disabled; original depletion setting restored");}
        if(!profile().stamina||!available({"_GET_PED_STAMINA","_GET_PED_MAX_STAMINA","_GET_STAMINA_DEPLETION_MULTIPLIER","_SET_STAMINA_DEPLETION_MULTIPLIER","_RESTORE_PED_STAMINA"}))return reply(false,"Stamina control is unavailable for this game session");
        stamina_=true;next_=now;advance(now,false);if(!stamina_applied_)stamina_=false;return reply(stamina_owner_.has_value()&&stamina_applied_,stamina_applied_?"Stamina depletion disabled and read back; original setting retained for restore":"Stamina depletion change was not confirmed; captured setting will be restored");
    }
    TrainerCheatResult set_ammo(bool value,std::uint64_t now){
        if(value&&(!profile().ammo||!refill_||!confirmed_||!available({"GET_CURRENT_PED_WEAPON","GET_PED_AMMO_TYPE_FROM_WEAPON","GET_PED_AMMO_BY_TYPE"})))return reply(false,"Unlimited ammo requires qualified current-weapon and quantity transactions");
        ammo_=value;next_=now;return reply(true,value?"Unlimited ammo enabled; current ammunition is replenished through confirmed transactions":"Unlimited ammo disabled");
    }
    // Update only when a process qualification generation changes. Ordinary
    // idle ticks must not copy the feature profile/weapon-rule map.
    void update_capabilities(TrainerCheatProfile value){last_profile_=value;}
    bool stamina_refill_pending()const{return stamina_refill_.has_value();}
    bool ammo_pending()const{return pending_ammo_token_||ammo_uncertain_;}
    bool ammo_outcome_unknown()const{return ammo_uncertain_;}
    std::optional<float> original_stamina_depletion()const{return stamina_owner_?std::optional<float>{prior_depletion_}:std::nullopt;}
    bool stamina_depletion_confirmed()const{return stamina_applied_;}
    const TrainerCheatResult& stamina_refill_result()const{return stamina_refill_result_;}
    TrainerCheatResult refill_stamina(std::uint64_t now){
        if(stamina_refill_)return {false,"Previous stamina refill is pending; it was not repeated",stamina_refill_result_.token,true};
        if(stamina_uncertain_){
            try{if(current(stamina_uncertain_->ped,stamina_uncertain_->model))return {false,"Previous stamina refill is unconfirmed; no repeat until readback reconciles",stamina_refill_result_.token,false};}
            catch(...){return {false,"Previous stamina refill cannot yet be reconciled",stamina_refill_result_.token,false};}
            stamina_uncertain_.reset();
        }
        const auto q=profile();last_profile_=q;
        if(!q.stamina||!available({"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","_GET_PED_STAMINA","_GET_PED_MAX_STAMINA","_RESTORE_PED_STAMINA"}))
            return refill_reply(false,"Stamina refill is not qualified for this session");
        Owner owner{};float value{},maximum{};
        try{
            owner.ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(!owner.ped)return refill_reply(false,"Wait for the current player");
            owner.model=port_.call("GET_ENTITY_MODEL",{owner.ped.lo,owner.ped.hi})[0];
            value=read_float("_GET_PED_STAMINA",owner.ped);maximum=read_float("_GET_PED_MAX_STAMINA",owner.ped);
            if(!owner.model||!stamina_value(value,maximum)||!current(owner.ped,owner.model))return refill_reply(false,"Current player or stamina bounds could not be verified");
        }catch(...){return refill_reply(false,"Stamina inspection failed; no refill was submitted");}
        if(value+.01f>=maximum)return refill_reply(true,"Stamina is already full; no refill was submitted");
        const auto token=++stamina_refill_token_;stamina_refill_=StaminaRefill{owner,maximum,now+2000,now};
        stamina_refill_result_={true,"Stamina refill submitted; awaiting readback",token,true};
        try{port_.call("_RESTORE_PED_STAMINA",{owner.ped.lo,owner.ped.hi,fslot(1.f)});}
        catch(...){stamina_refill_result_.message="Stamina refill outcome is uncertain; checking without resubmission";}
        poll_stamina_refill(now);return stamina_refill_result_;
    }
    void advance(std::uint64_t now,bool busy){
        if(stamina_refill_&&now>=stamina_refill_->next_read)poll_stamina_refill(now);
        if(now<next_)return;next_=now+500;
        if(stamina_uncertain_)reconcile_stamina();
        if(pending_ammo_token_&&confirmed_&&confirmed_()==pending_ammo_token_)pending_ammo_token_=0;
        if(!clip_&&!stamina_&&!ammo_&&!clip_owner_&&!stamina_owner_)return;
        last_profile_=profile();
        if(!available({"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL"}))return;
        const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        const auto model=ped?port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]:0;
        if(clip_owner_&&(!clip_||!same(clip_owner_->ped,ped)||clip_owner_->model!=model))if(!restore_clip())return;
        if(stamina_owner_&&(!stamina_||!same(stamina_owner_->ped,ped)||stamina_owner_->model!=model))if(!restore_stamina())return;
        if(busy||!ped||!model||!current(ped,model))return;
        const auto q=last_profile_;
        if(clip_&&q.clip&&!clip_owner_){
            clip_owner_=Owner{ped,model}; // Retain ownership if transport throws.
            port_.call("SET_PED_INFINITE_AMMO_CLIP",{ped.lo,ped.hi,1});
        }
        if(stamina_&&q.stamina){
            if(!stamina_owner_){
                const float before=read_float("_GET_STAMINA_DEPLETION_MULTIPLIER",ped);
                if(!rate(before)||!current(ped,model)){message_="Stamina setting could not be safely captured";return;}
                stamina_owner_=Owner{ped,model};prior_depletion_=before;
                port_.call("_SET_STAMINA_DEPLETION_MULTIPLIER",{ped.lo,ped.hi,fslot(0.f)});
            }
            const float applied=read_float("_GET_STAMINA_DEPLETION_MULTIPLIER",ped);
            stamina_applied_=rate(applied)&&std::abs(applied)<.0001f&&current(ped,model);
            if(!stamina_applied_){message_="Stamina depletion change is unconfirmed; captured original setting remains owned";return;}
            const float value=read_float("_GET_PED_STAMINA",ped),maximum=read_float("_GET_PED_MAX_STAMINA",ped);
            if(stamina_value(value,maximum)&&value+0.01f<maximum&&!stamina_refill_&&current(ped,model))refill_stamina(now);
        }
        if(ammo_&&q.ammo&&refill_){
            if(pending_ammo_token_||ammo_uncertain_){message_="Previous ammo transaction is unconfirmed; no automatic resubmission";return;}
            std::uint32_t weapon{};
            if(!(port_.call("GET_CURRENT_PED_WEAPON",{ped.lo,ped.hi,reinterpret_cast<std::uintptr_t>(&weapon),0,1})[0]&0xff)||!weapon||!current(ped,model))return;
            const auto type=static_cast<std::uint32_t>(port_.call("GET_PED_AMMO_TYPE_FROM_WEAPON",{ped.lo,ped.hi,weapon})[0]);if(!type)return;
            const auto quantity=static_cast<std::int32_t>(port_.call("GET_PED_AMMO_BY_TYPE",{ped.lo,ped.hi,type})[0]);
            if(quantity>=0&&quantity<999&&current(ped,model)){
                // Latch before entering a transaction adapter. Exceptions and
                // accepted-without-correlation must never generate more grants.
                ammo_uncertain_=true;
                try{const auto action=refill_(weapon,999,now);if(action.ok&&action.token){pending_ammo_token_=action.token;ammo_uncertain_=false;message_="Ammo replenishment pending; no duplicate transaction will be submitted";}else if(!action.ok){ammo_uncertain_=false;message_=action.message;}else message_="Ammo transaction was accepted without a token; automatic replenishment stopped";}
                catch(...){message_="Ammo transaction outcome is uncertain; automatic replenishment stopped";}
            }
        }
    }
    void stop(std::uint64_t now){clip_=stamina_=ammo_=false;next_=now;advance(now,true);}
    bool clip()const{return clip_;}bool stamina()const{return stamina_;}bool ammo()const{return ammo_;}
    TrainerCheatProfile capabilities()const{return last_profile_;}
    bool cleanup_pending()const{return (!clip_&&clip_owner_)||(!stamina_&&stamina_owner_);}
    const std::string& message()const{return message_;}
private:
    struct Owner {Entity ped;std::uint64_t model;};
    struct StaminaRefill {Owner owner;float maximum;std::uint64_t deadline,next_read;};
    std::optional<StaminaRefill> stamina_refill_;std::optional<Owner> stamina_uncertain_;std::uint64_t stamina_refill_token_{};
    TrainerCheatResult stamina_refill_result_{false,"No stamina refill requested"};
    static bool stamina_value(float value,float maximum){return std::isfinite(value)&&std::isfinite(maximum)&&value>=0&&maximum>0&&maximum<=100000&&value<=maximum+.01f;}
    TrainerCheatResult refill_reply(bool ok,std::string text){stamina_refill_result_={ok,std::move(text)};return stamina_refill_result_;}
    void poll_stamina_refill(std::uint64_t now){
        if(!stamina_refill_)return;auto& request=*stamina_refill_;request.next_read=now+100;
        if(now>=request.deadline){stamina_uncertain_=request.owner;stamina_refill_.reset();stamina_refill_result_.ok=false;stamina_refill_result_.pending=false;stamina_refill_result_.message="Stamina refill readback timed out; further refills blocked until reconciled";return;}
        try{
            if(!profile().stamina)return;
            const auto owner=request.owner;
            if(!current(owner.ped,owner.model)){stamina_refill_.reset();stamina_refill_result_.ok=false;stamina_refill_result_.pending=false;stamina_refill_result_.message="Player changed after stamina refill; no retry or retarget";return;}
            const float maximum=read_float("_GET_PED_MAX_STAMINA",owner.ped),value=read_float("_GET_PED_STAMINA",owner.ped);
            if(!stamina_value(value,maximum)||std::abs(maximum-request.maximum)>.01f||!current(owner.ped,owner.model))return;
            if(value+.01f>=maximum){stamina_refill_.reset();stamina_refill_result_.ok=true;stamina_refill_result_.pending=false;stamina_refill_result_.message="Stamina refill confirmed against the current maximum";}
        }catch(...){/* The one submitted restore is never repeated. */}
    }
    NativePort& port_;std::function<TrainerCheatProfile()> profile_;std::function<TrainerCheatResult(std::uint32_t,int,std::uint64_t)> refill_;std::function<std::uint64_t()> confirmed_;std::uint64_t pending_ammo_token_{};
    void reconcile_stamina(){
        try{
            if(!profile().stamina)return;
            const auto owner=*stamina_uncertain_;
            if(!current(owner.ped,owner.model)){stamina_uncertain_.reset();return;}
            const float maximum=read_float("_GET_PED_MAX_STAMINA",owner.ped),value=read_float("_GET_PED_STAMINA",owner.ped);
            if(stamina_value(value,maximum)&&value+.01f>=maximum&&current(owner.ped,owner.model)){stamina_uncertain_.reset();stamina_refill_result_.ok=true;stamina_refill_result_.message="Previously unconfirmed stamina refill reconciled by full readback";}
        }catch(...){/* Read-only reconciliation never repeats the restore. */}
    }
    bool clip_{},stamina_{},ammo_{},ammo_uncertain_{},stamina_applied_{};TrainerCheatProfile last_profile_{};std::uint64_t next_{};std::optional<Owner> clip_owner_,stamina_owner_;float prior_depletion_{};std::string message_{"Player cheats are off"};
    static bool same(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}
    static bool rate(float value){return std::isfinite(value)&&value>=0&&value<=100000;}
    bool available(std::initializer_list<const char*> names)const{for(auto name:names)if(!port_.available(name))return false;return true;}
    TrainerCheatProfile profile()const{return profile_?profile_():TrainerCheatProfile{};}
    bool alive(const Owner& owner){return (port_.call("DOES_ENTITY_EXIST",{owner.ped.lo,owner.ped.hi})[0]&0xff)&&port_.call("GET_ENTITY_MODEL",{owner.ped.lo,owner.ped.hi})[0]==owner.model;}
    bool current(Entity ped,std::uint64_t model){const auto actual=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));return same(actual,ped)&&alive({ped,model});}
    float read_float(const char* name,Entity ped){return float_value(port_.call(name,{ped.lo,ped.hi})[0]);}
    bool restore_clip(){if(!clip_owner_)return true;if(!profile().clip)return false;if(!alive(*clip_owner_)){clip_owner_.reset();return true;}const auto owner=*clip_owner_;port_.call("SET_PED_INFINITE_AMMO_CLIP",{owner.ped.lo,owner.ped.hi,0});clip_owner_.reset();return true;}
    bool restore_stamina(){if(!stamina_owner_)return true;if(!profile().stamina)return false;if(!alive(*stamina_owner_)){stamina_owner_.reset();stamina_applied_=false;return true;}const auto owner=*stamina_owner_;port_.call("_SET_STAMINA_DEPLETION_MULTIPLIER",{owner.ped.lo,owner.ped.hi,fslot(prior_depletion_)});const auto actual=read_float("_GET_STAMINA_DEPLETION_MULTIPLIER",owner.ped);if(!rate(actual)||std::abs(actual-prior_depletion_)>.0001f)return false;stamina_owner_.reset();stamina_applied_=false;return true;}
    TrainerCheatResult reply(bool okay,std::string message){message_=std::move(message);return {okay,message_};}
};
}
