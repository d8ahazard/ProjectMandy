// Invented entity/native fixtures only; no game data.
#include "../src/trainer/physics_impulse.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool okay,const char* why){++checks;if(!okay)throw std::runtime_error(why);}
struct Port:NativePort{
 bool physics{true},exists{true},throw_impulse{},change_on_wake{};std::uint64_t model{3};unsigned wakes{},impulses{};
 bool available(std::string_view)const override{return true;}
 Slots call(std::string_view name,std::initializer_list<std::uint64_t> cells)override{
  std::vector<std::uint64_t> a(cells);
  if(name=="DOES_ENTITY_EXIST")return {exists?1ull:0ull};
  if(name=="GET_ENTITY_MODEL")return {model};
  if(name=="PLAYER_PED_ID")return {90,91};
  if(name=="DOES_ENTITY_HAVE_PHYSICS")return {physics?1ull:0ull};
  if(name=="ACTIVATE_PHYSICS"){check(a==std::vector<std::uint64_t>{1,2},"wake receives exact Entity16");++wakes;if(change_on_wake)++model;return {};}
  if(name=="APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS"){
   check(a==std::vector<std::uint64_t>{1,2,1,xy_slot({4,5,6}),fslot(6),0,0,1,0},"world mass-scaled type1 has exact nine cells and no attachment propagation");
   ++impulses;if(throw_impulse)throw std::runtime_error("unknown boundary");return {};
  }
  throw std::runtime_error("unexpected native");
 }
};
void run(){PhysicsImpulseSubject s{{1,2},3,4};PhysicsImpulseQualification q{4,true};Port p;NativePhysicsImpulsePort port(p,[&]{return q;});
 auto r=port.submit(s,{4,5,6},1);check(r.submission==PhysicsImpulseSubmission::Submitted&&r.wake_attempted&&r.impulse_attempted&&!r.motion_verified,"void native invocation is not motion verification");
 r=port.submit(s,{4,5,6},1);check(r.submission==PhysicsImpulseSubmission::NotSubmitted&&p.impulses==1&&p.wakes==1,"same correlation/entity cannot resend");
 q.verified=false;r=port.submit(s,{4,5,6},2);check(!r.wake_attempted&&p.impulses==1,"unqualified request does no physics mutation");q.verified=true;
 p.physics=false;r=port.submit(s,{4,5,6},2);check(!r.wake_attempted&&p.impulses==1,"missing body is explicit blocker, not accepted no-op");p.physics=true;
 p.throw_impulse=true;r=port.submit(s,{4,5,6},2);check(r.submission==PhysicsImpulseSubmission::Unknown&&p.impulses==2,"uncertain impulse retained");
 r=port.submit(s,{4,5,6},2);check(!r.impulse_attempted&&p.impulses==2,"uncertain impulse cannot resend");p.throw_impulse=false;
 p.change_on_wake=true;r=port.submit(s,{4,5,6},3);check(r.wake_attempted&&!r.impulse_attempted&&p.impulses==2,"actor-model handoff between wake and impulse is refused");
 q.process_token=5;r=port.submit({{1,2},p.model,5},{4,5,6},4);check(!r.wake_attempted,"adapter ownership cannot cross process");
 q.process_token=4;r=port.submit(s,{400,0,0},4);check(!r.wake_attempted,"nonfinite or excessive impulse cannot reach native");
}
}
int main(){try{run();std::cout<<checks<<" physics impulse checks passed\n";return 0;}catch(std::exception const&e){std::cerr<<e.what()<<'\n';return 1;}}
