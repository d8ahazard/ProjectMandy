#include "../src/trainer/ped_physics_preparation.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
int main(){try{
 unsigned checks=0;auto check=[&](bool b){++checks;if(!b)throw std::runtime_error("NPC physics preparation regression");};
 struct Port:NativePort{bool ragdoll{},player{},throw_task{};unsigned tasks{},checked_tasks{};bool call_status{true};NativeCallState task_state{NativeCallState::Returned};std::uint64_t model{3};
 bool available(std::string_view)const override{return true;}
 bool checked_calls_available()const override{return call_status;}
 NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
  if(name=="TASK_KNOCKED_OUT"){++checked_tasks;if(task_state!=NativeCallState::Returned)return {{},task_state};}
  return NativePort::checked_call(name,args);
 }
 Slots call(std::string_view n,std::initializer_list<std::uint64_t> a)override{
  if(n=="DOES_ENTITY_EXIST"||n=="IS_ENTITY_A_PED")return {1};if(n=="GET_ENTITY_MODEL")return {model};if(n=="IS_PED_A_PLAYER")return {player?1ull:0ull};if(n=="PLAYER_PED_ID")return {90,91};if(n=="IS_PED_RAGDOLL")return {ragdoll?1ull:0ull};
  if(n=="TASK_KNOCKED_OUT"){if(std::vector<std::uint64_t>(a)!=std::vector<std::uint64_t>{1,2,2000,0})throw std::runtime_error("wrong task cells");++tasks;if(throw_task)throw std::runtime_error("unknown");return {};}
  throw std::runtime_error("unexpected mutation");}
 }native;
 PhysicsImpulseQualification q{4,true};NativePedPhysicsPreparationPort port(native,[&]{return q;});PhysicsImpulseSubject s{{1,2},3,4};
 check(port.prepare(s,0,1).state==PhysicsPreparationState::Pending&&native.tasks==1);
 check(port.prepare(s,100,1).state==PhysicsPreparationState::Pending&&native.tasks==1);
 check(port.prepare(s,1000,1).state==PhysicsPreparationState::Refused&&native.tasks==1);
 native.ragdoll=true;check(port.prepare(s,1001,1).state==PhysicsPreparationState::Ready&&native.tasks==1);
 native.ragdoll=false;native.player=true;check(port.prepare(s,1100,2).state==PhysicsPreparationState::Refused&&native.tasks==1);native.player=false;
 native.throw_task=true;check(port.prepare(s,1200,2).state==PhysicsPreparationState::Unknown&&native.tasks==2);check(port.prepare(s,1300,2).state==PhysicsPreparationState::Unknown&&native.tasks==2);
 q.verified=false;check(port.prepare(s,1400,3).state==PhysicsPreparationState::Refused&&native.tasks==2);
 for(const auto state:{NativeCallState::NotSubmitted,NativeCallState::Unavailable,NativeCallState::Deferred,NativeCallState::Failed}){
  Port fixture;fixture.task_state=state;NativePedPhysicsPreparationPort checked(fixture,[]{return PhysicsImpulseQualification{4,true};});
  const auto result=checked.prepare(s,0,1);const bool refused=state==NativeCallState::NotSubmitted||state==NativeCallState::Unavailable;
  check(result.state==(refused?PhysicsPreparationState::Refused:PhysicsPreparationState::Unknown)&&fixture.checked_tasks==1&&fixture.tasks==0);
  check(checked.prepare(s,10000,1).state==result.state&&fixture.checked_tasks==1);
  fixture.ragdoll=true;check(checked.prepare(s,10001,1).state==PhysicsPreparationState::Ready&&fixture.checked_tasks==1);
 }
 Port no_status;no_status.call_status=false;NativePedPhysicsPreparationPort unsupported(no_status,[]{return PhysicsImpulseQualification{4,true};});
 check(unsupported.prepare(s,0,1).state==PhysicsPreparationState::Refused&&no_status.checked_tasks==0&&no_status.tasks==0);
 std::cout<<checks<<" NPC physics preparation checks passed\n";return 0;
}catch(std::exception const&e){std::cerr<<e.what()<<'\n';return 1;}}
