// Original explicit single-weapon replacement. Never used by Give All.
#pragma once
#include "host_abi.hpp"
#include <functional>
#include <map>
#include <set>
#include <string>
#include <optional>
namespace mandy {
struct WeaponCarryRule {std::uint32_t kind{};bool unrestricted{};bool operator==(const WeaponCarryRule&)const=default;};
struct WeaponSwapProfile {bool qualified{};std::map<std::uint32_t,WeaponCarryRule> rules;};
struct WeaponSwapResult {bool ok{};std::string message;};
struct WeaponSwapHooks {
    std::function<WeaponSwapProfile()> profile;
    // One existing typed grant controller; it owns and drains its managed Task.
    std::function<bool(std::uint32_t,std::uint64_t)> grant;
    std::function<void(std::uint64_t)> advance_grant;
    std::function<bool()> grant_active;
    std::function<void()> cancel_grant;
};
class WeaponSwap {
public:
    WeaponSwap(NativePort& port,WeaponSwapHooks hooks):port_(port),hooks_(std::move(hooks)){}
    std::string blocked()const{
        if(!hooks_.profile||!hooks_.profile().qualified)return "Explicit weapon-swap profile is not qualified for this process";
        for(auto name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_INVENTORY_GET_INVENTORY_ID_FROM_PED","GET_CURRENT_PED_WEAPON","GET_PED_WEAPON_GUID_AT_ATTACH_POINT","INVENTORY_GET_INVENTORY_ITEM","HAS_PED_GOT_WEAPON","_REMOVE_WEAPON_FROM_PED_BY_GUID","GET_PED_AMMO_TYPE_FROM_WEAPON","GET_PED_AMMO_BY_TYPE","SET_PED_AMMO_BY_TYPE","SET_CURRENT_PED_WEAPON"})if(!port_.available(name))return "Required measured weapon-swap native is unavailable";
        return {};
    }
    WeaponSwapResult begin(std::uint32_t key,std::uint64_t now){
        if(active_||grant_active()||recovery_pending_)return answer(false,"Previous replacement or unresolved recovery receipt is still pending");
        const auto why=blocked();if(!why.empty())return answer(false,why);const auto profile=hooks_.profile();const auto rule=profile.rules.find(key);
        if(rule==profile.rules.end()||rule->second.kind<1||rule->second.kind>3||rule->second.unrestricted)return answer(false,"Selected weapon has no qualified restricted carry class; no removal");
        // Preflight is transactional: refusal must not mix a new actor with a
        // previous attempt's immutable GUID, old weapon or recovery receipt.
        const auto player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!player||!exists(player))return answer(false,"Wait for the actual player before replacement");
        const auto model=port_.call("GET_ENTITY_MODEL",{player.lo,player.hi})[0];const auto index=port_.call("GET_PLAYER_INDEX",{})[0];const auto persona=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0]);const auto inventory=static_cast<std::uint32_t>(port_.call("_INVENTORY_GET_INVENTORY_ID_FROM_PED",{player.lo,player.hi})[0]);
        const auto current_player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));const auto current_index=port_.call("GET_PLAYER_INDEX",{})[0];
        if(!model||!persona||!inventory||current_player.lo!=player.lo||current_player.hi!=player.hi||!exists(current_player)||port_.call("GET_ENTITY_MODEL",{player.lo,player.hi})[0]!=model||static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{current_index})[0])!=persona||static_cast<std::uint32_t>(port_.call("_INVENTORY_GET_INVENTORY_ID_FROM_PED",{player.lo,player.hi})[0])!=inventory||(port_.call("HAS_PED_GOT_WEAPON",{player.lo,player.hi,key,0,1})[0]&0xff))return answer(false,"Selected weapon is already owned or actual player/inventory is unstable; no removal");
        player_=player;model_=model;persona_=persona;inventory_=inventory;
        target_=key;carry_=rule->second;old_=ammo_type_=0;old_ammo_=0;guid_={};guid_matches_.clear();attach_=stable_=0;transaction_=0;
        removal_submitted_=removed_=rollback_attempted_=new_inventory_=old_inventory_=old_ammo_restored_=old_selection_restored_=cancel_=recovery_pending_=false;
        active_=true;verified_=false;stage_="checking-equipped-weapon";next_poll_=now;deadline_=now+5000;message_="Checking stable equipped/requested weapon before one explicit same-class replacement";return {true,message_};
    }
    void advance(std::uint64_t now){
        if(!active_||now<next_poll_)return;next_poll_=now+100;
        try{
            if(grant_active()){if(!same_player()||!profile_matches())hooks_.cancel_grant();hooks_.advance_grant(now);if(grant_active())return;}
            if(!same_player()||!profile_matches()){recovery_pending_=removal_submitted_;finish(false,"Original player/model/persona/inventory or profile changed; no other actor was modified; previous-weapon receipt retained");return;}
            if(cancel_&&!removal_submitted_){finish(false,"Stopped before weapon removal; inventory unchanged");return;}
            if(stage_=="checking-equipped-weapon"){
                const auto key=current();if(!key){stable_=0;if(now>=deadline_)finish(false,"Equipped/requested weapon did not settle; no removal");return;}
                if(key!=old_){old_=key;stable_=1;}else ++stable_;if(stable_<3)return;
                const auto profile=hooks_.profile();const auto rule=profile.rules.find(old_);if(old_==target_||rule==profile.rules.end()||rule->second!=carry_||!has(old_)){finish(false,"Equip a currently owned weapon in the selected weapon's same restricted carry class; no removal");return;}
                attach_=0;stable_=0;stage_="checking-runtime-guid";deadline_=now+5000;return;
            }
            if(stage_=="checking-runtime-guid"){
                if(now>=deadline_){finish(false,"Runtime GUID proof deadline reached; no removal");return;}
                if(current()!=old_){finish(false,"Equipped weapon changed during GUID proof; no removal");return;}
                for(unsigned calls=0;attach_<18&&calls<3;++attach_,++calls){std::array<std::uint32_t,4> actual{},requested{};
                    if(!read_guid(attach_,false,actual))continue;const auto item=guid_item(actual);if(!item||*item!=old_)continue;
                    if(!read_guid(attach_,true,requested)||requested!=actual){finish(false,"Current/requested runtime GUID transition is unresolved; no removal");return;}guid_matches_.insert(actual);guid_attach_=attach_;
                }
                if(attach_<18)return;if(guid_matches_.size()!=1){finish(false,"A unique genuine equipped runtime GUID was not proved; no removal");return;}guid_=*guid_matches_.begin();
                std::array<std::uint32_t,4> again{},requested{};if(!read_guid(guid_attach_,false,again)||!read_guid(guid_attach_,true,requested)||again!=guid_||requested!=guid_||guid_item(guid_)!=std::optional<std::uint32_t>{old_}||current()!=old_){finish(false,"Equipped runtime GUID changed before removal; no mutation");return;}
                ammo_type_=static_cast<std::uint32_t>(port_.call("GET_PED_AMMO_TYPE_FROM_WEAPON",{player_.lo,player_.hi,old_})[0]);if(ammo_type_){old_ammo_=ammo();if(old_ammo_<0||old_ammo_>9999){finish(false,"Actual prior ammo quantity is outside supported snapshot bounds; no removal");return;}}
                if(!same_player()||!has(old_)||has(target_)){finish(false,"Ownership changed before explicit removal; no mutation");return;}
                removal_submitted_=true;transaction_=static_cast<std::int32_t>(port_.call("_REMOVE_WEAPON_FROM_PED_BY_GUID",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(guid_.data()),0x518e5c1c})[0]);
                stage_="waiting-old-absence";stable_=0;deadline_=now+10000;message_="One genuine-GUID quantity-one removal requested; transaction ID is not acceptance";return;
            }
            if(stage_=="waiting-old-absence"){
                if(has(old_))stable_=0;else{removed_=true;++stable_;}if(stable_<3){if(now>=deadline_){recovery_pending_=true;finish(false,"Removal remains unconfirmed and may settle later; no grant or repeated removal; original receipt retained");}return;}
                if(cancel_){rollback(now);return;}if(!start_grant(target_,now)){rollback(now);return;}stage_="granting-selected";return;
            }
            if(stage_=="granting-selected"){stage_="checking-selected-inventory";stable_=0;deadline_=now+5000;}
            if(stage_=="checking-selected-inventory"){
                if(has(target_))++stable_;else stable_=0;if(stable_>=3){new_inventory_=true;if(cancel_){finish(false,"Stopped after replacement inventory was confirmed; old weapon was not automatically restored");return;}port_.call("SET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,target_,1,0,0,0,0});stage_="checking-selected-equip";stable_=0;deadline_=now+5000;return;}
                if(now>=deadline_)rollback(now);return;
            }
            if(stage_=="checking-selected-equip"){
                if(current()==target_)++stable_;else stable_=0;if(stable_>=3){finish(true,"Selected same-class weapon ownership and equipped/requested selection confirmed; one old weapon removed");return;}
                if(now>=deadline_)finish(false,"Selected replacement is owned but equip did not settle; previous weapon was not regranted into a full class");return;
            }
            if(stage_=="restoring-old-grant"){stage_="checking-old-inventory";stable_=0;deadline_=now+5000;}
            if(stage_=="checking-old-inventory"){
                if(has(old_))++stable_;else stable_=0;if(stable_>=3){old_inventory_=true;restore_ammo(now);return;}if(now>=deadline_){recovery_pending_=true;finish(false,"Selected grant failed and one best-effort old-weapon grant remains unconfirmed; original receipt retained");}return;
            }
            if(stage_=="restoring-old-ammo"){
                if(ammo()==old_ammo_)++stable_;else stable_=0;if(stable_>=3){old_ammo_restored_=true;restore_equip(now);return;}if(now>=deadline_){recovery_pending_=true;finish(false,"Old weapon ownership restored but prior ammo quantity is unconfirmed");}return;
            }
            if(stage_=="restoring-old-equip"){
                if(current()==old_)++stable_;else stable_=0;if(stable_>=3){old_selection_restored_=true;finish(false,"Selected grant failed; old weapon, prior ammo and equipped selection restored by actual readback");return;}if(now>=deadline_){recovery_pending_=true;finish(false,"Old weapon inventory/ammo restored but equipped selection is unconfirmed");}return;
            }
        }catch(...){if(grant_active()){cancel_=true;hooks_.cancel_grant();message_="Transport failed; accepted managed grant is retained for terminal cleanup";}else{recovery_pending_=removal_submitted_;finish(false,"Transport failed; no repeated removal or grant; original receipt retained where needed");}}
    }
    void cancel(){if(!active_)return;cancel_=true;if(grant_active()&&stage_!="restoring-old-grant")hooks_.cancel_grant();}
    bool active()const{return active_||grant_active();}bool verified()const{return verified_;}bool recovery_pending()const{return recovery_pending_;}
    const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}
    std::uint32_t old_key()const{return old_;}std::uint32_t selected_key()const{return target_;}std::int32_t transaction()const{return transaction_;}
    Entity player()const{return player_;}std::uint64_t model()const{return model_;}std::uint32_t persona()const{return persona_;}std::uint32_t inventory()const{return inventory_;}
    bool removal_submitted()const{return removal_submitted_;}bool new_inventory_verified()const{return new_inventory_;}
    bool old_inventory_restored()const{return old_inventory_;}bool old_ammo_restored()const{return old_ammo_restored_;}bool old_selection_restored()const{return old_selection_restored_;}
    const std::array<std::uint32_t,4>& guid()const{return guid_;}
private:
    NativePort& port_;WeaponSwapHooks hooks_;Entity player_{};std::uint64_t model_{},next_poll_{},deadline_{};std::uint32_t persona_{},inventory_{},target_{},old_{},ammo_type_{};std::int32_t old_ammo_{},transaction_{};WeaponCarryRule carry_{};
    std::array<std::uint32_t,4> guid_{};std::set<std::array<std::uint32_t,4>> guid_matches_;unsigned attach_{},guid_attach_{},stable_{};
    bool active_{},verified_{},cancel_{},removal_submitted_{},removed_{},rollback_attempted_{},new_inventory_{},old_inventory_{},old_ammo_restored_{},old_selection_restored_{},recovery_pending_{};std::string stage_{"idle"},message_{"No explicit weapon replacement requested"};
    WeaponSwapResult answer(bool ok,std::string text){message_=std::move(text);return {ok,message_};}
    bool grant_active()const{return hooks_.grant_active&&hooks_.grant_active();}
    bool exists(Entity p){return p&&(port_.call("DOES_ENTITY_EXIST",{p.lo,p.hi})[0]&0xff);}
    bool same_player(){const auto p=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));const auto index=port_.call("GET_PLAYER_INDEX",{})[0];return p.lo==player_.lo&&p.hi==player_.hi&&exists(p)&&port_.call("GET_ENTITY_MODEL",{p.lo,p.hi})[0]==model_&&static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0])==persona_&&static_cast<std::uint32_t>(port_.call("_INVENTORY_GET_INVENTORY_ID_FROM_PED",{p.lo,p.hi})[0])==inventory_;}
    bool profile_matches(){const auto p=hooks_.profile();const auto at=p.rules.find(target_);const auto old=p.rules.find(old_);return p.qualified&&at!=p.rules.end()&&at->second==carry_&&(!old_||(old!=p.rules.end()&&old->second==carry_));}
    bool has(std::uint32_t key){return(port_.call("HAS_PED_GOT_WEAPON",{player_.lo,player_.hi,key,0,1})[0]&0xff)!=0;}
    std::uint32_t current(){std::uint32_t a{},b{};const bool actual=(port_.call("GET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(&a),0,0})[0]&0xff)!=0;const bool agrees=(port_.call("GET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(&b),0,1})[0]&0xff)!=0;return actual&&agrees&&a&&a==b?a:0;}
    bool read_guid(unsigned slot,bool requested,std::array<std::uint32_t,4>& out){out={};return(port_.call("GET_PED_WEAPON_GUID_AT_ATTACH_POINT",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(out.data()),slot,requested?1u:0u})[0]&0xff)&&((out[0]||out[1])&&(out[2]||out[3]));}
    std::optional<std::uint32_t> guid_item(const std::array<std::uint32_t,4>& value){std::array<unsigned char,64> out{};if(!(port_.call("INVENTORY_GET_INVENTORY_ITEM",{inventory_,reinterpret_cast<std::uintptr_t>(value.data()),reinterpret_cast<std::uintptr_t>(out.data()),0})[0]&0xff))return {};std::array<std::uint32_t,4> actual{};std::uint32_t key{};std::memcpy(actual.data(),out.data(),16);std::memcpy(&key,out.data()+0x10,4);return actual==value&&key?std::optional{key}:std::nullopt;}
    std::int32_t ammo(){return static_cast<std::int32_t>(port_.call("GET_PED_AMMO_BY_TYPE",{player_.lo,player_.hi,ammo_type_})[0]);}
    bool start_grant(std::uint32_t key,std::uint64_t now){return hooks_.grant&&hooks_.grant(key,now);}
    void rollback(std::uint64_t now){
        if(has(target_)){new_inventory_=true;finish(false,"Replacement inventory exists; refusing an automatic second removal or old-weapon grant into a full class");return;}
        if(has(old_)){old_inventory_=true;restore_ammo(now);return;}
        if(rollback_attempted_){recovery_pending_=true;finish(false,"One best-effort restoration already attempted; no duplicate grant");return;}rollback_attempted_=true;
        if(!start_grant(old_,now)){recovery_pending_=true;finish(false,"Selected grant failed and prior-weapon restore could not start; original receipt retained");return;}stage_="restoring-old-grant";message_="Selected weapon absent; one best-effort prior-weapon grant requested";
    }
    void restore_ammo(std::uint64_t now){if(!ammo_type_){old_ammo_restored_=true;restore_equip(now);return;}const auto actual=ammo();if(actual<0||actual>9999){recovery_pending_=true;finish(false,"Old inventory restored; invalid actual ammo prevents a guessed correction");return;}if(actual==old_ammo_){old_ammo_restored_=true;restore_equip(now);return;}port_.call("SET_PED_AMMO_BY_TYPE",{player_.lo,player_.hi,ammo_type_,static_cast<std::uint32_t>(old_ammo_),old_ammo_>actual?0x4eb1d11au:0x518e5c1cu});stage_="restoring-old-ammo";stable_=0;deadline_=now+5000;}
    void restore_equip(std::uint64_t now){port_.call("SET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,old_,1,0,0,0,0});stage_="restoring-old-equip";stable_=0;deadline_=now+5000;}
    void finish(bool ok,std::string text){active_=false;verified_=ok;stage_=ok?"readback-confirmed":recovery_pending_?"recovery-unconfirmed":"failed";message_=std::move(text);}
};
}
