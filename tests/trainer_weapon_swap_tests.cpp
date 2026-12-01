// Original synthetic explicit replacement fixtures. No game data or game calls.
#include "../src/trainer/weapon_swap.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
int checks{};void check(bool value,const char* text){++checks;if(!value)throw std::runtime_error(text);}
constexpr std::uint32_t old_key=0x11111111,new_key=0x22222222;
struct Fixture final:NativePort {
    Entity player{0x1000000000000011,0x2000000000000022};std::uint32_t persona{0xd058819f},selected{old_key};
    WeaponSwapProfile profile{true,{{old_key,{3,false}},{new_key,{3,false}}}};
    std::set<std::uint32_t> owned{old_key};std::array<std::uint32_t,4> real_guid{1,2,3,4};
    bool agrees{true},different_guid{},remove_effect{true},grant_effect{true},old_restore_effect{true},grant_pending{},grant_canceled{},hold_grant{};
    unsigned native_calls{},removes{},grants{},equips{},ammo_writes{},grant_ticks{},cancels{},ped_reads{},drift_at_ped_read{};std::uint32_t grant_key{};int quantity{37};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> input)override{
        ++native_calls;const std::vector<std::uint64_t> a(input);Slots result{};
        if(name=="PLAYER_PED_ID"){if(++ped_reads==drift_at_ped_read)++player.hi;std::memcpy(result.data(),&player,16);}
        else if(name=="DOES_ENTITY_EXIST")result[0]=1;
        else if(name=="GET_ENTITY_MODEL")result[0]=0x6b13b6b43f959856;
        else if(name=="GET_PLAYER_INDEX")result[0]=0;
        else if(name=="VI_GET_PLAYER_CHARACTER_HASH")result[0]=persona;
        else if(name=="_INVENTORY_GET_INVENTORY_ID_FROM_PED")result[0]=2;
        else if(name=="HAS_PED_GOT_WEAPON")result[0]=owned.contains(static_cast<std::uint32_t>(a[2]));
        else if(name=="GET_CURRENT_PED_WEAPON"){check(a.size()==5&&a[3]==0,"current selection typed five-cell ABI");*reinterpret_cast<std::uint32_t*>(a[2])=selected;result[0]=a[4]?agrees:true;}
        else if(name=="GET_PED_WEAPON_GUID_AT_ATTACH_POINT"){
            check(a.size()==5&&a[3]<18,"GUID getter uses bounded real attach point");
            if(a[3]==2||a[3]==3){auto guid=real_guid;if(different_guid&&a[3]==3)++guid[0];std::memcpy(reinterpret_cast<void*>(a[2]),guid.data(),16);result[0]=1;}
        }else if(name=="INVENTORY_GET_INVENTORY_ITEM"){
            check(a.size()==4&&a[0]==2&&a[3]==0,"GUID proof resolves actual inventory ID");std::memcpy(reinterpret_cast<void*>(a[2]),reinterpret_cast<void*>(a[1]),16);std::memcpy(reinterpret_cast<unsigned char*>(a[2])+0x10,&old_key,4);result[0]=1;
        }else if(name=="GET_PED_AMMO_TYPE_FROM_WEAPON"){check(a[2]==old_key,"snapshot ammo from prior actual weapon");result[0]=0x1234;}
        else if(name=="GET_PED_AMMO_BY_TYPE")result[0]=static_cast<std::uint32_t>(quantity);
        else if(name=="SET_PED_AMMO_BY_TYPE"){check(a.size()==5&&a[2]==0x1234&&a[3]==37&&a[4]==0x4eb1d11a,"rollback quantity uses actual snapshot and measured direction policy");quantity=37;++ammo_writes;}
        else if(name=="_REMOVE_WEAPON_FROM_PED_BY_GUID"){
            check(a.size()==4&&a[3]==0x518e5c1c,"one GUID removal uses actual weapon-record removal reason");std::array<std::uint32_t,4> value{};std::memcpy(value.data(),reinterpret_cast<void*>(a[2]),16);check(value==real_guid,"no saved GUID padding or invented identity reaches removal");++removes;if(remove_effect)owned.erase(old_key);result[0]=123;
        }else if(name=="SET_CURRENT_PED_WEAPON"){check(a.size()==8&&a[3]==1&&a[4]==0&&a[7]==0,"selection options preserve established ABI");selected=static_cast<std::uint32_t>(a[2]);++equips;}
        else throw std::runtime_error("Unexpected replacement native "+std::string(name));return result;
    }
    WeaponSwapHooks hooks(){return {[this](){return profile;},[this](auto key,auto){check(!grant_pending,"only one typed child grant can be pending");grant_key=key;grant_pending=true;grant_canceled=false;grant_ticks=0;++grants;return true;},
        [this](auto){if(!grant_pending||hold_grant)return;if(++grant_ticks<2)return;grant_pending=false;if((grant_key==new_key&&grant_effect)||(grant_key==old_key&&old_restore_effect)){owned.insert(grant_key);if(grant_key==old_key)quantity=0;}},
        [this](){return grant_pending;},[this](){++cancels;grant_canceled=true;}};}
};
void pump(WeaponSwap& swap,std::uint64_t until=15000){for(std::uint64_t now=0;now<=until&&swap.active();now+=100)swap.advance(now);}
void tests(){
    Fixture disabled;disabled.profile.qualified=false;WeaponSwap absent(disabled,disabled.hooks());check(!absent.begin(new_key,0).ok&&disabled.native_calls==0,"unqualified default performs zero native calls");
    Fixture success;WeaponSwap swap(success,success.hooks());check(swap.begin(new_key,0).ok,"explicit same-class replacement begins");pump(swap);check(swap.verified()&&success.removes==1&&success.grants==1&&success.equips==1&&swap.new_inventory_verified()&&!success.owned.contains(old_key),"one genuine removal and one grant require ownership plus stable equipped readback");check(swap.transaction()==123&&swap.guid()==success.real_guid,"immutable actual GUID and transaction receipt retained");
    const auto previous_player=swap.player();const auto previous_persona=swap.persona();const auto previous_guid=swap.guid();++success.player.hi;success.persona=0x072b3ff4;
    check(!swap.begin(new_key,20000).ok&&swap.player().lo==previous_player.lo&&swap.player().hi==previous_player.hi&&swap.persona()==previous_persona&&swap.guid()==previous_guid&&swap.verified(),"already-owned refusal on a different actor preserves the complete historical successful receipt");
    success.owned.erase(new_key);success.drift_at_ped_read=success.ped_reads+2;
    check(!swap.begin(new_key,21000).ok&&swap.player().hi==previous_player.hi&&swap.persona()==previous_persona&&swap.guid()==previous_guid&&success.removes==1,"actor drift during new preflight cannot overwrite the prior receipt or submit another removal");
    Fixture different;different.profile.rules[new_key].kind=2;WeaponSwap other(different,different.hooks());other.begin(new_key,0);pump(other);check(!other.verified()&&different.removes==0&&different.grants==0,"different measured carry classes cannot remove anything");
    Fixture free;free.profile.rules[new_key].unrestricted=true;WeaponSwap exempt(free,free.hooks());check(!exempt.begin(new_key,0).ok&&free.native_calls==0,"class exemption cannot justify an unnecessary removal");
    Fixture transition;transition.agrees=false;WeaponSwap moving(transition,transition.hooks());moving.begin(new_key,0);pump(moving);check(transition.removes==0&&transition.grants==0,"pending requested selection refuses before removal");
    Fixture ambiguous;ambiguous.different_guid=true;WeaponSwap multiple(ambiguous,ambiguous.hooks());multiple.begin(new_key,0);pump(multiple);check(ambiguous.removes==0,"multiple genuine GUIDs cannot be resolved by guessing attach index");
    Fixture rejected;rejected.remove_effect=false;WeaponSwap denied(rejected,rejected.hooks());denied.begin(new_key,0);pump(denied);check(rejected.removes==1&&rejected.grants==0&&denied.recovery_pending(),"transaction return alone is not removal acceptance; no duplicate removal or grant");
    Fixture rollback;rollback.grant_effect=false;WeaponSwap restored(rollback,rollback.hooks());restored.begin(new_key,0);pump(restored,20000);check(!restored.verified()&&restored.old_inventory_restored()&&restored.old_ammo_restored()&&restored.old_selection_restored()&&rollback.grants==2&&rollback.removes==1&&rollback.ammo_writes==1&&!restored.recovery_pending(),"failed selected grant best-effort restores original weapon, actual ammo and selection once");
    Fixture stop;WeaponSwap canceled(stop,stop.hooks());canceled.begin(new_key,0);canceled.cancel();pump(canceled);check(stop.removes==0&&stop.grants==0,"cancel before removal leaves inventory intact");
    Fixture drift;drift.hold_grant=true;WeaponSwap changed(drift,drift.hooks());changed.begin(new_key,0);pump(changed,1800);check(drift.grant_pending,"controlled grant remains pinned pending");drift.persona=0x072b3ff4;changed.advance(1900);check(changed.active()&&drift.cancels&&drift.grants==1,"actor drift cannot abandon an accepted pending Task or start rollback against another actor");drift.hold_grant=false;changed.advance(2000);changed.advance(2100);check(!changed.active()&&changed.recovery_pending()&&drift.grants==1,"drift drains accepted Task then retains honest unresolved original receipt");
}
}
int main(){try{tests();std::cout<<checks<<" explicit weapon replacement checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
