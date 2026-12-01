// Original owned-inventory armor candidate. No saved GUID is accepted as input.
#pragma once
#include "catalogue_features.hpp"
#include <array>
#include <functional>

namespace mandy {
struct ArmorProtectionReadback { bool qualified{}; float current{},capacity{}; };
struct OwnedArmorHooks {
    std::function<bool()> qualified;
    std::function<ArmorProtectionReadback(Entity)> protection;
    std::function<bool()> parts_qualified;
    std::function<bool(Entity,bool)> identity_guard;
};
class OwnedArmor {
public:
    explicit OwnedArmor(NativePort& port,OwnedArmorHooks hooks={}):port_(port),hooks_(std::move(hooks)){}
    void configure(OwnedArmorHooks hooks){if(!active_)hooks_=std::move(hooks);}
    bool active()const{return active_;}
    const std::string& stage()const{return stage_;}
    const std::string& message()const{return message_;}
    bool equipped_verified()const{return equipped_;}
    bool protective_verified()const{return protective_;}
    std::int32_t transaction()const{return transaction_;}
    std::uint32_t inventory_id()const{return inventory_;}
    std::uint32_t item()const{return item_;}
    const std::array<std::uint32_t,4>& guid()const{return guid_;}
    FeatureResult fill(){
        if(active_)return result(false,"Owned armor equip/readback is still pending");
        if(!hooks_.parts_qualified||!hooks_.parts_qualified()||!port_.available("VI_GET_PED_VITAL")||!port_.available("VI_GET_PED_VITAL_MAX")||!port_.available("VI_SET_PED_VITAL"))return result(false,"Actual CArmourPart producer/getter/setter profile is not qualified");
        player_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!player_||!(port_.call("DOES_ENTITY_EXIST",{player_.lo,player_.hi})[0]&0xff))return result(false,"Wait for a valid player");
        std::array<float,6> maxima{};unsigned defined{};
        for(unsigned index=0;index<6;++index){const auto maximum=float_value(port_.call("VI_GET_PED_VITAL_MAX",{player_.lo,player_.hi,index})[0]);
            if(!std::isfinite(maximum)||maximum>10000)return result(false,"Invalid actual armor capacity; no part was changed");if(maximum>0){maxima[index]=maximum;++defined;}}
        if(!defined)return result(false,"No equipped armor definitions with positive capacity; no capacity was invented");
        unsigned confirmed{};for(unsigned index=0;index<6;++index)if(maxima[index]>0){
            port_.call("VI_SET_PED_VITAL",{player_.lo,player_.hi,fslot(maxima[index]),index});const auto actual=float_value(port_.call("VI_GET_PED_VITAL",{player_.lo,player_.hi,index})[0]);
            if(std::isfinite(actual)&&std::abs(actual-maxima[index])<0.01f)++confirmed;}
        return result(confirmed==defined,"Armor refill confirmed "+std::to_string(confirmed)+"/"+std::to_string(defined)+" actual defined parts; existing maxima unchanged");
    }
    FeatureResult begin(std::uint64_t now){
        if(active_)return result(false,"Owned armor operation already active; existing request preserved");
        if(!qualified()||!bindings())return result(false,"Owned armor native profile is not qualified for this process");
        player_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!player_||!(port_.call("DOES_ENTITY_EXIST",{player_.lo,player_.hi})[0]&0xff))return result(false,"Wait for a valid player");
        model_=port_.call("GET_ENTITY_MODEL",{player_.lo,player_.hi})[0];
        const auto index=port_.call("GET_PLAYER_INDEX",{})[0];
        persona_=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0]);
        inventory_=static_cast<std::uint32_t>(port_.call("_INVENTORY_GET_INVENTORY_ID_FROM_PED",{player_.lo,player_.hi})[0]);
        if(persona_==0xd058819f&&(model_==0x6b13b6b43f959856ull||model_==0x95460bfdb3907738ull)&&inventory_==0xc0000002)item_=0xaa9decef;
        else if(persona_==0x072b3ff4&&model_==0xfbf1dae41545b75dull&&inventory_==0xc0000003)item_=0x63eebfa8;
        else return result(false,"Actual persona/model/inventory does not match either measured owned vest profile");
        if(!hooks_.identity_guard||!hooks_.identity_guard(player_,true))return result(false,"Native identity/hair snapshot unavailable; no armor equip request");
        guid_={};
        if(!(port_.call("INVENTORY_GET_GUID_FROM_ITEMID",{inventory_,0,item_,kSlot,reinterpret_cast<std::uintptr_t>(guid_.data())})[0]&0xff)||!nonzero_halves())return result(false,"No actual owned military vest in this inventory's wardrobe slot");
        if(!read_record())return result(false,"Owned vest GUID/item/slot readback did not match; no equip request");
        protective_=false;transaction_=0;submitted_=false;
        if(!equipped_){
            // The measured handler copies the GUID into an engine transaction.
            // Actual clothing-equip caller2F80327 uses true/C2BB4AFA. The
            // transaction integer still does not prove equipped/protective state.
            transaction_=static_cast<std::int32_t>(port_.call("_INVENTORY_EQUIP_ITEM_WITH_GUID",{inventory_,reinterpret_cast<std::uintptr_t>(guid_.data()),1,0xc2bb4afa})[0]);
            submitted_=true;
        }
        active_=true;deadline_=now+15000;next_poll_=now;stage_="equipping-owned-vest";
        return result(true,"Owned vest request submitted once; waiting for inventory and independently correlated protection readback");
    }
    void advance(std::uint64_t now){
        if(!active_||now<next_poll_)return;next_poll_=now+250;
        try{
            if(!qualified()||!same_player()){finish("refused-after-submit","Player/profile changed; no further equip request or rollback claimed");return;}
            if(!hooks_.identity_guard||!hooks_.identity_guard(player_,false)){finish("identity-changed","Native identity/hair readback changed; no further request or automatic appearance overwrite");return;}
            if(!read_record()){if(now>=deadline_)finish("readback-unresolved","Owned vest record did not remain readable; submitted transaction is not assumed canceled");return;}
            if(equipped_&&hooks_.protection){const auto protection=hooks_.protection(player_);
                if(protection.qualified&&std::isfinite(protection.current)&&std::isfinite(protection.capacity)&&protection.current>0&&protection.capacity>0&&protection.current<=protection.capacity){
                    protective_=true;finish("protection-confirmed","Owned vest equipped and correlated armor value/capacity are positive");return;
                }}
            if(now>=deadline_)finish(equipped_?"equipped-protection-unverified":"equip-unconfirmed",equipped_?"Inventory equipped bit confirmed; protective armor remains unverified":"No equipped readback; transaction acceptance alone is not success");
        }catch(...){finish("transport-unresolved","Inventory transport failed after submission; no repeat equip or cancellation claim");}
    }
    void cancel(){if(active_)finish("tracking-stopped",submitted_?"Stopped tracking; submitted equip transaction may still complete":"Stopped tracking existing equipped vest; no mutation was submitted");}
private:
    static constexpr std::uint32_t kSlot=0x9fd13851;
    NativePort& port_;OwnedArmorHooks hooks_;Entity player_{};std::uint64_t model_{},deadline_{},next_poll_{};
    std::uint32_t persona_{},inventory_{},item_{};std::array<std::uint32_t,4> guid_{};
    std::int32_t transaction_{};bool active_{},equipped_{},protective_{},submitted_{};
    std::string stage_{"idle"},message_{"Owned armor route has not been tested"};
    bool qualified()const{return hooks_.qualified&&hooks_.qualified();}
    bool nonzero_halves()const{return (guid_[0]||guid_[1])&&(guid_[2]||guid_[3]);}
    bool bindings()const{for(const auto* name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_INVENTORY_GET_INVENTORY_ID_FROM_PED","INVENTORY_GET_GUID_FROM_ITEMID","INVENTORY_GET_INVENTORY_ITEM","_INVENTORY_EQUIP_ITEM_WITH_GUID"})if(!port_.available(name))return false;return true;}
    bool same_player(){const auto player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(player.lo!=player_.lo||player.hi!=player_.hi||port_.call("GET_ENTITY_MODEL",{player.lo,player.hi})[0]!=model_)return false;
        const auto index=port_.call("GET_PLAYER_INDEX",{})[0];return static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0])==persona_&&static_cast<std::uint32_t>(port_.call("_INVENTORY_GET_INVENTORY_ID_FROM_PED",{player.lo,player.hi})[0])==inventory_;}
    bool read_record(){
        std::array<unsigned char,64> data{};
        if(!(port_.call("INVENTORY_GET_INVENTORY_ITEM",{inventory_,reinterpret_cast<std::uintptr_t>(guid_.data()),reinterpret_cast<std::uintptr_t>(data.data()),0})[0]&0xff))return false;
        std::array<std::uint32_t,4> actual{};std::uint32_t item{},slot{};std::memcpy(actual.data(),data.data(),16);std::memcpy(&item,data.data()+0x10,4);std::memcpy(&slot,data.data()+0x24,4);
        if(actual!=guid_||item!=item_||slot!=kSlot)return false;equipped_=(data[0x28]&1)!=0;return true;
    }
    FeatureResult result(bool okay,std::string message){message_=std::move(message);return{okay,message_};}
    void finish(std::string stage,std::string message){active_=false;stage_=std::move(stage);message_=std::move(message);}
};
}
