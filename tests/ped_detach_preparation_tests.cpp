#include "../src/trainer/ped_detach_preparation.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
int main(){try{
 unsigned checks=0;auto check=[&](bool value){++checks;if(!value)throw std::runtime_error("NPC detach regression");};
 struct Native:NativePort{
 bool attached{true},network{},player{},vehicle{},unknown{};unsigned detaches{};std::uint64_t model{3};
 bool available(std::string_view)const override{return true;}
 Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
 if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_PED")return {1};if(name=="GET_ENTITY_MODEL")return {model};if(name=="IS_PED_A_PLAYER")return {player?1ull:0ull};if(name=="PLAYER_PED_ID")return {90,91};if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")return {network?1ull:0ull};if(name=="GET_VEHICLE_PED_IS_USING")return vehicle?Slots{50,51}:Slots{};if(name=="IS_ENTITY_ATTACHED")return {attached?1ull:0ull};
 if(name=="DETACH_ENTITY"){if(std::vector<std::uint64_t>(args)!=std::vector<std::uint64_t>{1,2,1,1})throw std::runtime_error("wrong detach cells");++detaches;if(unknown)throw std::runtime_error("unknown");return {};}
 throw std::runtime_error("Unexpected write/native");}
 }native;
 PhysicsImpulseQualification q{4,true};NativePedDetachPreparationPort p(native,[&]{return q;});PhysicsImpulseSubject s{{1,2},3,4};
 check(p.prepare(s,0,1).state==PhysicsPreparationState::Pending&&native.detaches==1);
 check(p.prepare(s,100,1).state==PhysicsPreparationState::Pending&&native.detaches==1);
 check(p.prepare(s,500,1).state==PhysicsPreparationState::Refused&&native.detaches==1);
 check(p.prepare(s,600,2).state==PhysicsPreparationState::Refused&&native.detaches==1);
 native.attached=false;check(p.prepare(s,601,2).state==PhysicsPreparationState::Ready);
 native.attached=true;check(p.prepare(s,602,2).state==PhysicsPreparationState::Pending&&native.detaches==2);
 native.network=true;check(p.prepare(s,700,3).state==PhysicsPreparationState::Refused&&native.detaches==2);native.network=false;
 native.player=true;check(p.prepare(s,701,3).state==PhysicsPreparationState::Refused&&native.detaches==2);native.player=false;
 native.vehicle=true;check(p.prepare(s,702,3).state==PhysicsPreparationState::Refused&&native.detaches==2);native.vehicle=false;
 native.attached=false;p.prepare(s,703,2);native.attached=native.unknown=true;check(p.prepare(s,704,3).state==PhysicsPreparationState::Unknown&&native.detaches==3);
 check(p.prepare(s,705,4).state==PhysicsPreparationState::Unknown&&native.detaches==3);
 native.attached=false;check(p.prepare(s,706,4).state==PhysicsPreparationState::Ready&&native.detaches==3);
 native.model=8;check(p.prepare(s,707,5).state==PhysicsPreparationState::Refused&&native.detaches==3);
 q.verified=false;check(p.prepare(s,708,5).state==PhysicsPreparationState::Refused&&native.detaches==3);
 std::cout<<checks<<" NPC detach checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
