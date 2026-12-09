#include "../src/trainer/owned_armor.hpp"
#include <iostream>
#include <stdexcept>
namespace {
using namespace mandy;unsigned checks{};void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
struct Fixture:NativePort{
    Entity player{0x1122334455667788,0x8877665544332211};std::uint32_t persona{0xd058819f},inventory{0xc0000002},item{0xaa9decef};std::uint64_t model{0x6b13b6b43f959856ull};
    std::array<std::uint32_t,4> actual_guid{0x80000000,0,0x12345678,0xabcdef01};bool qualified{true},owned{true},equipped{},mismatch{},protective{},identity_valid{true};unsigned mutations{},lookups{},fills{};
    std::array<float,6> current{},maximum{-1,-1,-1,-1,-1,-1};
    OwnedArmorHooks hooks(){return{[this](){return qualified;},[this](Entity){return ArmorProtectionReadback{protective,150,150};},[this](){return qualified;},[this](Entity,bool){return identity_valid;}};}
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> input)override{
        std::vector<std::uint64_t> args(input);Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&player,sizeof(player));
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=model;
        else if(name=="GET_PLAYER_INDEX")out[0]=0;
        else if(name=="VI_GET_PLAYER_CHARACTER_HASH")out[0]=persona;
        else if(name=="_INVENTORY_GET_INVENTORY_ID_FROM_PED")out[0]=inventory;
        else if(name=="INVENTORY_GET_GUID_FROM_ITEMID"){
            ++lookups;check(args.size()==5&&args[0]==inventory&&args[1]==0&&args[2]==item&&args[3]==0x9fd13851,"actual inventory/item/wardrobe slot and optional null parent");
            if(owned)std::memcpy(reinterpret_cast<void*>(args[4]),actual_guid.data(),16);out[0]=owned;
        }else if(name=="INVENTORY_GET_INVENTORY_ITEM"){
            check(args.size()==4&&args[0]==inventory&&args[3]==0,"exact native item getter ABI");check(!std::memcmp(reinterpret_cast<void*>(args[1]),actual_guid.data(),16),"full native runtime GUID forwarded unchanged");
            auto* data=reinterpret_cast<unsigned char*>(args[2]);std::memcpy(data,actual_guid.data(),16);const auto actual_item=mismatch?item^1:item;const std::uint32_t slot=0x9fd13851;std::memcpy(data+0x10,&actual_item,4);std::memcpy(data+0x24,&slot,4);data[0x28]=static_cast<unsigned char>(equipped);out[0]=1;
        }else if(name=="VI_GET_PED_VITAL_MAX")out[0]=fslot(maximum.at(static_cast<std::size_t>(args[2])));
        else if(name=="VI_GET_PED_VITAL")out[0]=fslot(current.at(static_cast<std::size_t>(args[2])));
        else if(name=="VI_SET_PED_VITAL"){check(args.size()==4&&args[3]<6,"armor setter uses explicit actual part index in fourth cell");current.at(static_cast<std::size_t>(args[3]))=float_value(args[2]);++fills;}
        else if(name=="_INVENTORY_EQUIP_ITEM_WITH_GUID"){
            check(args.size()==4&&args[0]==inventory&&args[2]==1&&args[3]==0xc2bb4afa,"equip-once ABI uses actual clothing caller reason C2BB4AFA");check(!std::memcmp(reinterpret_cast<void*>(args[1]),actual_guid.data(),16),"equip receives real16-byte runtime GUID, not saved64 token");++mutations;out[0]=27;
        }else throw std::runtime_error("Unexpected owned armor native");return out;
    }
};
void exact_and_readback(){Fixture f;OwnedArmor armor(f,f.hooks());check(armor.begin(0).ok&&f.mutations==1&&armor.transaction()==27,"request records transaction without treating it as success");check(!armor.equipped_verified()&&!armor.protective_verified(),"submission proves neither equipment nor protection");check(!armor.begin(10).ok&&armor.active()&&f.mutations==1,"second begin preserves original active operation without duplicate mutation");f.equipped=true;armor.advance(250);check(armor.active()&&armor.equipped_verified()&&!armor.protective_verified(),"equipped flag is kept separate from protective value");armor.advance(15000);check(!armor.active()&&armor.stage()=="equipped-protection-unverified"&&!armor.protective_verified(),"visual/inventory-only result cannot become protective success");}
void actual_protection(){Fixture f;OwnedArmor armor(f,f.hooks());armor.begin(0);f.equipped=f.protective=true;armor.advance(250);check(!armor.active()&&armor.protective_verified()&&armor.stage()=="protection-confirmed","only independent correlated positive armor readback qualifies protection");}
void refusal_and_profiles(){Fixture unknown;unknown.inventory=0xc0000003;OwnedArmor armor(unknown,unknown.hooks());check(!armor.begin(0).ok&&unknown.mutations==0,"actual owner mismatch cannot equip another character's vest");Fixture missing;missing.owned=false;OwnedArmor absent(missing,missing.hooks());check(!absent.begin(0).ok&&missing.mutations==0,"missing owned vest never fabricates inventory");Fixture mismatched;mismatched.mismatch=true;OwnedArmor bad(mismatched,mismatched.hooks());check(!bad.begin(0).ok&&mismatched.mutations==0,"GUID getter output must match actual item and wardrobe slot before mutation");Fixture unqualified;unqualified.qualified=false;OwnedArmor gated(unqualified,unqualified.hooks());check(!gated.begin(0).ok&&unqualified.lookups==0&&unqualified.mutations==0,"metadata or known GUID cannot bypass fresh native qualification");Fixture male;male.persona=0x072b3ff4;male.model=0xfbf1dae41545b75dull;male.inventory=0xc0000003;male.item=0x63eebfa8;OwnedArmor jason(male,male.hooks());check(jason.begin(0).ok&&jason.item()==0x63eebfa8,"Jason profile uses actual logical/model/inventory triplet, no gender UI filter");}
void already_owned_and_stop(){Fixture f;f.equipped=true;OwnedArmor armor(f,f.hooks());check(armor.begin(0).ok&&f.mutations==0,"already equipped vest never resubmitted");armor.cancel();check(!armor.active()&&armor.stage()=="tracking-stopped"&&f.mutations==0,"stop does not falsely claim to undo existing equipment");Fixture changed;OwnedArmor pending(changed,changed.hooks());pending.begin(0);changed.model^=1;pending.advance(250);check(!pending.active()&&pending.stage()=="refused-after-submit"&&changed.mutations==1,"actor change stops tracking without another equip or false cancellation");}
void actual_parts_fill(){Fixture f;OwnedArmor armor(f,f.hooks());check(!armor.fill().ok&&f.fills==0,"all-null actual armor parts cannot gain invented capacity");f.maximum[2]=75;f.maximum[4]=25;check(armor.fill().ok&&f.fills==2&&f.current[2]==75&&f.current[4]==25,"every actually-defined part refills to its own existing maximum without index1 assumption");check(f.maximum[1]==-1&&f.current[1]==0,"unattached part remains untouched");f.qualified=false;check(!armor.fill().ok&&f.fills==2,"fresh producer/getter/setter proof gates every armor value write");Fixture identity;OwnedArmor pending(identity,identity.hooks());pending.begin(0);identity.identity_valid=false;pending.advance(250);check(pending.stage()=="identity-changed"&&!pending.protective_verified()&&identity.mutations==1,"identity or hair change prevents a false protected-equipment success");}
}
int main(){try{exact_and_readback();actual_protection();refusal_and_profiles();already_owned_and_stop();actual_parts_fill();std::cout<<checks<<" owned armor checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
