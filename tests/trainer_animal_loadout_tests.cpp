#include "../src/trainer/animal_loadout.hpp"
#include <iostream>
#include <vector>
#include <stdexcept>
using namespace mandy;
unsigned checks{};void check(bool b,const char*s){++checks;if(!b)throw std::runtime_error(s);}
struct Port:NativePort{
 Entity actor{1,2};std::uint64_t model{3};unsigned writes{},reads{},inventory_reads{},equips{};std::uint32_t weapon{};bool agrees{},fault{},present{true},equip_fault{},equip_available{true},handoff_on_inventory{};
 bool available(std::string_view name)const override{return name!="SET_CURRENT_PED_WEAPON"||equip_available;}
 Slots call(std::string_view n,std::initializer_list<std::uint64_t> input)override{Slots out{};std::vector<std::uint64_t>a(input);
 if(n=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
 else if(n=="DOES_ENTITY_EXIST")out[0]=1;
 else if(n=="GET_ENTITY_MODEL")out[0]=model;
 else if(n=="_GIVE_WEAPON_COLLECTION_TO_PED"){check(a.size()==4&&a[0]==1&&a[1]==2&&a[2]==5&&a[3]==0x066532ddu,"exact collection and installed lifecycle reason cells");++writes;if(fault)throw std::runtime_error("uncertain");}
 else if(n=="HAS_PED_GOT_WEAPON"){++inventory_reads;check(a.size()==5&&a[0]==actor.lo&&a[1]==actor.hi&&a[2]==7&&a[3]==0&&a[4]==1,"exact existing qualified inventory discriminator cells");out[0]=present;if(handoff_on_inventory)actor={5,6};}
 else if(n=="SET_CURRENT_PED_WEAPON"){++equips;check(a==std::vector<std::uint64_t>({1,2,7,1,0,0,0,0}),"existing reviewed eight-cell equip contract");if(equip_fault)throw std::runtime_error("equip outcome uncertain");}
 else if(n=="GET_CURRENT_PED_WEAPON"){++reads;check(a.size()==5&&a[3]==0,"paired attachpoint0 read");*reinterpret_cast<std::uint32_t*>(a[2])=weapon;out[0]=a[4]?agrees:weapon!=0;}
 return out;}
};
int main(){try{
 Port p;AnimalLoadoutQualification q{9,3,5,7,true,true,true};NativeAnimalLoadout c(p,[&]{return q;});
 q.mapping_verified=false;check(!c.begin(1,0)&&p.writes==0,"no unproved model/loadout mapping mutation");q.mapping_verified=true;
 check(c.begin(1,0)&&c.active()&&c.status().submitted&&p.writes==1,"one qualified installer submitted");
 c.advance(100);check(c.active()&&c.status().unknown&&p.writes==1,"awaiting readback cannot repeat installer");
 check(!c.begin(2,200)&&p.writes==1,"duplicate/new correlation cannot replay installer");p.weapon=7;p.agrees=true;
 c.advance(300);c.advance(400);c.advance(500);check(c.status().verified&&!c.active()&&!c.status().attack_verified,"three independent paired reads confirm weapon, not physical attack");
 check(!c.begin(3,600)&&p.writes==1,"terminal same adapter cannot repeat one-shot installer");
 Port f;f.fault=true;NativeAnimalLoadout u(f,[&]{return q;});check(u.begin(9,0)&&u.status().unknown&&f.writes==1,"setter exception retains once-only unknown");u.advance(6000);check(f.writes==1&&!u.active()&&u.status().unknown,"deadline is terminal unknown without owned resources or replay");
 Port changed;NativeAnimalLoadout h(changed,[&]{return q;});h.begin(4,0);changed.model=4;h.advance(100);check(!h.active()&&h.status().unknown&&changed.reads==0,"actor/model handoff archives outcome without reading or reinstalling into replacement");
 Port unequipped;NativeAnimalLoadout equip(unequipped,[&]{return q;});equip.begin(10,0);equip.advance(100);equip.advance(200);
 check(unequipped.equips==0&&equip.status().inventory_agreeing_reads==2,"two presence reads cannot authorize equip");equip.advance(300);
 check(unequipped.writes==1&&unequipped.equips==1&&equip.status().equip_submitted&&equip.status().equip_unknown,"three positive inventory reads permit one qualified unequipped selection");
 equip.advance(400);check(unequipped.equips==1,"unconfirmed void equip is never repeated");unequipped.weapon=7;unequipped.agrees=true;equip.advance(500);equip.advance(600);equip.advance(700);
 check(equip.status().verified&&!equip.status().equip_unknown&&!equip.status().attack_verified,"inventory and paired selection evidence remain distinct from physical attack evidence");
 Port absent;absent.present=false;NativeAnimalLoadout missing(absent,[&]{return q;});missing.begin(11,0);missing.advance(100);missing.advance(200);missing.advance(300);
 check(missing.status().inventory_known&&!missing.status().inventory_present&&absent.equips==0,"known absent inventory cannot authorize equip");
 absent.weapon=7;absent.agrees=true;missing.advance(400);missing.advance(500);missing.advance(600);
 check(missing.status().verified&&!missing.status().unknown&&!missing.status().inventory_present&&absent.equips==0&&!missing.status().attack_verified,"intrinsic current/requested attack selection is independent of inventory ownership and physical attack evidence");
 Port unproved;q.selection_verified=false;NativeAnimalLoadout diagnostic(unproved,[&]{return q;});diagnostic.begin(12,0);diagnostic.advance(100);diagnostic.advance(200);diagnostic.advance(300);
 check(diagnostic.status().inventory_known&&diagnostic.status().inventory_present&&unproved.equips==0&&!diagnostic.status().equip_blocker.empty(),"availability alone cannot replace fresh selection proof");q.selection_verified=true;
 Port occupied;occupied.weapon=42;occupied.agrees=true;NativeAnimalLoadout selected(occupied,[&]{return q;});selected.begin(13,0);selected.advance(100);selected.advance(200);selected.advance(300);
 check(occupied.equips==1&&selected.status().equip_submitted,"explicit attack restoration replaces a stable inherited selection once");
 Port throwing;throwing.equip_fault=true;NativeAnimalLoadout unknown(throwing,[&]{return q;});unknown.begin(14,0);unknown.advance(100);unknown.advance(200);unknown.advance(300);unknown.advance(400);unknown.advance(5400);
 check(throwing.writes==1&&throwing.equips==1&&unknown.status().equip_unknown&&!unknown.active(),"equip exception and deadline never repeat either mutation");
 Port reused;reused.handoff_on_inventory=true;NativeAnimalLoadout stale(reused,[&]{return q;});stale.begin(15,0);stale.advance(100);
 check(!stale.status().inventory_known&&stale.status().inventory_agreeing_reads==0&&reused.equips==0,"actor handoff during inventory read discards the whole sample");
 std::cout<<checks<<" animal loadout checks passed\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
