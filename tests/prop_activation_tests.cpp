#include "../src/trainer/prop_activation.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool b,const char*m){++checks;if(!b)throw std::runtime_error(m);}
struct Port:NativePort {
 Entity player{1,2},prop{3,4};std::uint64_t model{5};bool body{true},stat{true},disabled{true},network{},attached{},streaming{},frozen{},ped{},vehicle{},no_effect{},fault{},collision_fault{},handoff{};unsigned dynamic_calls{},collision_calls{};
 bool available(std::string_view)const override{return true;}
 Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
  const std::vector<std::uint64_t>a(args);Slots out{};
  if(n=="PLAYER_PED_ID"){std::memcpy(out.data(),&player,sizeof(player));return out;}
  if(n=="DOES_ENTITY_EXIST")return {1};if(n=="GET_ENTITY_MODEL")return {model};if(n=="IS_ENTITY_AN_OBJECT")return {1};
  if(n=="IS_ENTITY_A_PED")return {ped};if(n=="IS_ENTITY_A_VEHICLE")return {vehicle};if(n=="DOES_ENTITY_HAVE_PHYSICS")return {body};
  if(n=="NETWORK_GET_ENTITY_IS_NETWORKED")return {network};if(n=="IS_ENTITY_ATTACHED")return {attached};if(n=="IS_ENTITY_WAITING_FOR_WORLD_COLLISION")return {streaming};if(n=="_IS_ENTITY_FROZEN")return {frozen};
  if(n=="IS_ENTITY_STATIC")return {stat};if(n=="GET_ENTITY_COLLISION_DISABLED")return {disabled};
  if(n=="SET_ENTITY_DYNAMIC"){check(a==std::vector<std::uint64_t>{3,4,1},"exact dynamic three cells");++dynamic_calls;if(fault)throw std::runtime_error("uncertain");if(!no_effect)stat=false;if(handoff)++model;return {};}
  if(n=="SET_ENTITY_COLLISION"){check(a==std::vector<std::uint64_t>{3,4,1,1,0},"exact collision five cells retaining body");++collision_calls;if(collision_fault)throw std::runtime_error("uncertain");if(!no_effect)disabled=false;return {};}
  throw std::runtime_error("unexpected native");
 }
};
void run(){
 PhysicsImpulseQualification q{7,true};PhysicsImpulseSubject s{{3,4},5,7};
 {Port p;NativePropActivationPort a(p,[&]{return q;});check(a.prepare(s,0,1).state==PhysicsPreparationState::Pending,"writes require later readback");check(p.dynamic_calls==1&&p.collision_calls==1,"one explicit activation each");check(a.prepare(s,1,1).state==PhysicsPreparationState::Ready,"dynamic collision enabled body observed");check(a.prepare(s,2,2).state==PhysicsPreparationState::Ready&&p.dynamic_calls==1&&p.collision_calls==1,"later intent does not repeat completed activation");}
 {Port p;p.body=false;NativePropActivationPort a(p,[&]{return q;});check(a.prepare(s,0,1).state==PhysicsPreparationState::Refused&&p.dynamic_calls==0&&p.collision_calls==0,"no-body geometry never receives setters");}
 {Port p;p.no_effect=true;NativePropActivationPort a(p,[&]{return q;});a.prepare(s,0,1);check(a.prepare(s,500,1).state==PhysicsPreparationState::Pending,"poll retains original deadline");check(a.prepare(s,1000,1).state==PhysicsPreparationState::Refused&&p.dynamic_calls==1&&p.collision_calls==1,"no observed transition refuses without setters retry");}
 for(bool collision:{false,true}){Port p;p.fault=!collision;p.collision_fault=collision;NativePropActivationPort a(p,[&]{return q;});check(a.prepare(s,0,1).state==PhysicsPreparationState::Unknown,"entered setter fault is uncertain");const auto writes=p.dynamic_calls+p.collision_calls;check(a.prepare(s,10,2).state==PhysicsPreparationState::Unknown&&p.dynamic_calls+p.collision_calls==writes,"new correlation cannot resend unknown activation");}
 for(unsigned kind=0;kind<6;++kind){Port p;if(kind==0)p.network=true;if(kind==1)p.attached=true;if(kind==2)p.streaming=true;if(kind==3)p.frozen=true;if(kind==4)p.ped=true;if(kind==5)p.vehicle=true;NativePropActivationPort a(p,[&]{return q;});check(a.prepare(s,0,1).state==PhysicsPreparationState::Refused&&p.dynamic_calls==0,"invalid object eligibility rejects before writes");}
 {Port p;p.handoff=true;NativePropActivationPort a(p,[&]{return q;});check(a.prepare(s,0,1).state==PhysicsPreparationState::Refused&&p.dynamic_calls==1&&p.collision_calls==0,"model handoff prevents second setter");}
 {Port p;q.verified=false;NativePropActivationPort a(p,[&]{return q;});check(a.prepare(s,0,1).state==PhysicsPreparationState::Refused&&p.dynamic_calls==0,"missing proof cannot activate");q.verified=true;}
}
}
int main(){try{run();std::cout<<checks<<" prop activation checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
