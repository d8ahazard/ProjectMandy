// Original bounded installer for a loadout resolved from private installation metadata.
#pragma once
#include "host_abi.hpp"
#include <functional>
#include <string>
namespace mandy {
struct AnimalLoadoutQualification {
    std::uint64_t process_token{},model{};std::uint32_t loadout{},weapon{};
    // verified includes the process-bound original native profile (HAS/GET/
    // collection wrappers); selection_verified additionally binds the existing
    // weapon-selection engine proof. Availability alone is never authority.
    bool verified{},mapping_verified{},selection_verified{};
};
struct AnimalLoadoutStatus {
    bool active{},submitted{},unknown{},verified{},attack_verified{};
    std::uint64_t correlation{},model{},process_token{};Entity actor{};
    std::uint32_t loadout{},expected_weapon{},actual{},requested{};
    bool actual_returned{},requested_agrees{};unsigned agreeing_reads{};
    bool inventory_known{},inventory_present{},equip_submitted{},equip_unknown{};
    unsigned inventory_agreeing_reads{},selection_stable_reads{};std::string equip_blocker;
    std::string message{"No animal loadout requested"};
};
class NativeAnimalLoadout {
public:
    using Profile=std::function<AnimalLoadoutQualification()>;
    NativeAnimalLoadout(NativePort& native,Profile profile):native_(native),profile_(std::move(profile)){}
    const AnimalLoadoutStatus& status()const{return status_;}
    bool active()const{return status_.active;}
    bool begin(std::uint64_t correlation,std::uint64_t now){
        if(status_.submitted||status_.active){status_.message="The prior one-shot installer is retained; no duplicate loadout request";return false;}
        const auto q=profile_?profile_():AnimalLoadoutQualification{};
        if(!correlation||!q.verified||!q.mapping_verified||!q.process_token||!q.model||!q.loadout||!q.weapon){status_.message="Current-process loadout code, registry membership and selected model mapping must be qualified";return false;}
        for(const auto* n:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","HAS_PED_GOT_WEAPON","GET_CURRENT_PED_WEAPON","_GIVE_WEAPON_COLLECTION_TO_PED"})
            if(!native_.available(n)){status_.message="Required loadout installer/readback native is unavailable";return false;}
        const auto actor=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if(!actor||!exists(actor)||native_.call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0]!=q.model){status_.message="Selected model mapping does not match the current actor";return false;}
        status_={};status_.active=true;status_.correlation=correlation;status_.model=q.model;status_.process_token=q.process_token;
        status_.actor=actor;status_.loadout=q.loadout;status_.expected_weapon=q.weapon;deadline_=now+5000;next_=now+100;
        // Original installed callers19b0030 and4dcf60 use this lifecycle reason.
        // Mark before entering the void installer: return is never completion.
        status_.submitted=true;status_.unknown=true;status_.message="Animal-compatible loadout requested once; awaiting actual/requested weapon readback";
        try{native_.call("_GIVE_WEAPON_COLLECTION_TO_PED",{actor.lo,actor.hi,q.loadout,0x066532ddu});}
        catch(...){status_.message="Loadout call outcome unknown; observing without resubmission";}
        return true;
    }
    void advance(std::uint64_t now){
        if(!status_.active||now<next_)return;next_=now+100;
        if(now>=deadline_){status_.active=false;status_.message=status_.inventory_known&&status_.inventory_present?
            "Animal attack weapon is present in inventory, but current/requested selection is unconfirmed; no repeated collection or equip":
            "Animal attack weapon was not confirmed in inventory before the deadline; collection outcome unknown, no repeated installer";return;}
        const auto q=profile_?profile_():AnimalLoadoutQualification{};
        if(q.process_token!=status_.process_token||!q.verified||!q.mapping_verified||q.model!=status_.model||q.loadout!=status_.loadout||q.weapon!=status_.expected_weapon){status_.inventory_known=false;status_.inventory_agreeing_reads=0;status_.selection_stable_reads=0;status_.message="Loadout outcome awaits the original process/model mapping; no repeated installer";next_=now+500;return;}
        try{
            const auto current=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
            if(!same(current,status_.actor)||!exists(current)||native_.call("GET_ENTITY_MODEL",{current.lo,current.hi})[0]!=status_.model){status_.active=false;status_.message="Player changed; original loadout outcome archived unknown, with no owned Task/resources and no repeat";return;}
            const bool present=(native_.call("HAS_PED_GOT_WEAPON",{current.lo,current.hi,status_.expected_weapon,0,1})[0]&255)!=0;
            std::uint32_t actual{},requested{};
            const bool ar=(native_.call("GET_CURRENT_PED_WEAPON",{current.lo,current.hi,reinterpret_cast<std::uintptr_t>(&actual),0,0})[0]&255)!=0;
            const bool agrees=(native_.call("GET_CURRENT_PED_WEAPON",{current.lo,current.hi,reinterpret_cast<std::uintptr_t>(&requested),0,1})[0]&255)!=0;
            const auto after=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
            if(!same(current,after)||native_.call("GET_ENTITY_MODEL",{after.lo,after.hi})[0]!=status_.model){status_.inventory_known=false;status_.inventory_agreeing_reads=0;status_.selection_stable_reads=0;status_.agreeing_reads=0;status_.message="Actor changed during loadout readback; sample discarded";return;}
            status_.inventory_known=true;status_.inventory_present=present;
            if(present){if(status_.inventory_agreeing_reads<3)++status_.inventory_agreeing_reads;}else status_.inventory_agreeing_reads=0;
            const bool empty=!actual&&!requested;
            const bool settled=empty||(ar&&agrees&&actual==requested);
            status_.selection_stable_reads=settled?(actual==status_.actual&&requested==status_.requested?status_.selection_stable_reads+1:1):0;
            status_.actual=actual;status_.requested=requested;status_.actual_returned=ar;status_.requested_agrees=agrees;
            if(ar&&agrees&&actual==status_.expected_weapon&&requested==status_.expected_weapon)++status_.agreeing_reads;else status_.agreeing_reads=0;
            // Intrinsic model attacks can be selected without appearing as a
            // carried inventory item. Preserve the negative inventory evidence;
            // three exact current/requested reads independently prove selection.
            // This does not authorize an equip when inventory is absent.
            if(status_.agreeing_reads>=3){status_.active=false;status_.unknown=false;status_.equip_unknown=false;status_.verified=true;status_.message=status_.inventory_agreeing_reads>=3?
                "Animal attack weapon inventory and current/requested selection confirmed three times; physical attack remains unverified":
                "Animal attack selection confirmed three times; inventory ownership is not reported; physical attack remains unverified";return;}
            if(status_.inventory_agreeing_reads>=3&&!status_.equip_submitted){
                if(status_.selection_stable_reads<3){status_.equip_blocker="Waiting for three stable weapon-selection reads before equipping the requested model attack";return;}
                if(!q.selection_verified){status_.equip_blocker="Attack weapon is in inventory; fresh mapped weapon-selection proof is unavailable";return;}
                if(!native_.available("SET_CURRENT_PED_WEAPON")){status_.equip_blocker="Attack weapon is in inventory; qualified equip binding is unavailable";return;}
                status_.equip_blocker.clear();status_.equip_submitted=true;status_.equip_unknown=true;deadline_=now+5000;
                status_.message="Animal attack weapon confirmed in inventory; equip requested once, awaiting current/requested agreement";
                // Same reviewed eight-cell contract as CatalogueFeatures::equip.
                // Mark before entering the void setter; an exception is never a retry.
                try{native_.call("SET_CURRENT_PED_WEAPON",{current.lo,current.hi,status_.expected_weapon,1,0,0,0,0});}
                catch(...){status_.message="Animal attack equip outcome unknown; observing without repeating equip or collection";}
            }
        }catch(...){status_.inventory_known=false;status_.inventory_agreeing_reads=0;status_.selection_stable_reads=0;status_.agreeing_reads=0;next_=now+500;status_.message="Loadout readback unavailable; original once-only outcome retained";}
    }
private:
    NativePort& native_;Profile profile_;AnimalLoadoutStatus status_;std::uint64_t deadline_{},next_{};
    static bool same(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}
    bool exists(Entity e){return e&&(native_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255)!=0;}
};
}
