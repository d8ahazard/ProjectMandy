// Invented actor/native fixtures only. No game files, addresses or extracted data.
#include "../src/trainer/sandbox_native.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool okay,const char* reason){++checks;if(!okay)throw std::runtime_error(reason);}
struct Native:NativePort{
 Entity player{1,2},target{3,4};bool mission{true},network{},ped{},ragdoll{},throw_task{},throw_velocity{},frozen{},collision_disabled{},attached{},in_vehicle{},throw_detach{},stat{},no_body{},activation_unknown{};unsigned dynamic_calls{},collision_calls{},detaches{},wakes{},tasks{},velocities{};std::vector<std::string>writes;
 bool available(std::string_view)const override{return true;}
 Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
  const std::vector<std::uint64_t>a(args);Slots result{};const bool actor=a.size()>=2&&a[0]==player.lo&&a[1]==player.hi;
  if(name=="PLAYER_PED_ID"){std::memcpy(result.data(),&player,sizeof(player));return result;}
  if(name=="DOES_ENTITY_EXIST")return {1};if(name=="DOES_ENTITY_HAVE_PHYSICS")return {no_body?0ull:1ull};
  if(name=="GET_ENTITY_MODEL")return {actor?10ull:20ull};
  if(name=="GET_ENTITY_COORDS"){const Vec3 pos=actor?Vec3{0,0,0}:Vec3{0,5,0};std::memcpy(result.data(),&pos,sizeof(pos));return result;}
  if(name=="_IS_ENTITY_FROZEN")return {!actor&&frozen?1ull:0ull};
  if(name=="GET_ENTITY_COLLISION_DISABLED")return {!actor&&collision_disabled?1ull:0ull};
  if(name=="IS_ENTITY_A_PED")return {ped?1ull:0ull};
  if(name=="IS_ENTITY_AN_OBJECT")return {ped?0ull:1ull};
  if(name=="IS_PED_RAGDOLL")return {ragdoll?1ull:0ull};
  if(name=="IS_ENTITY_A_MISSION_ENTITY")return {mission?1ull:0ull};
  if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")return {network?1ull:0ull};
  if(name=="IS_ENTITY_ATTACHED")return {!actor&&attached?1ull:0ull};
  if(name=="GET_VEHICLE_PED_IS_USING"){if(!actor&&in_vehicle)return {50,51};return {};}
  if(name=="IS_ENTITY_STATIC")return {stat?1ull:0ull};
  if(name=="IS_ENTITY_A_VEHICLE"||name=="IS_ENTITY_WAITING_FOR_WORLD_COLLISION"||name=="IS_PED_A_PLAYER")return {};
  if(name=="SET_ENTITY_DYNAMIC"){check(a==std::vector<std::uint64_t>{3,4,1},"prop dynamic activation preserves exact3cells");++dynamic_calls;writes.emplace_back(name);if(activation_unknown)throw std::runtime_error("unknown activation");stat=false;return {};}
  if(name=="SET_ENTITY_COLLISION"){check(a==std::vector<std::uint64_t>{3,4,1,1,0},"prop collision activation preserves exact5cells");++collision_calls;writes.emplace_back(name);collision_disabled=false;return {};}
  if(name=="DETACH_ENTITY"){check(a==std::vector<std::uint64_t>{3,4,1,1},"normal detach preserves exact GUID and two true boolean cells");++detaches;writes.emplace_back(name);if(throw_detach)throw std::runtime_error("unknown detach");return {};}
  if(name=="ACTIVATE_PHYSICS"){++wakes;writes.emplace_back(name);return {};}
  if(name=="TASK_KNOCKED_OUT"){check(a==std::vector<std::uint64_t>{3,4,2000,0},"one normal non-permanent2000ms task request shape");++tasks;writes.emplace_back(name);if(throw_task)throw std::runtime_error("unknown task");return {};}
  if(name=="SET_ENTITY_VELOCITY"){check(a==std::vector<std::uint64_t>{3,4,xy_slot({1,2,3}),fslot(3)},"continuous stream preserves exact four cells");++velocities;writes.emplace_back(name);if(throw_velocity)throw std::runtime_error("unknown velocity");return {};}
  throw std::runtime_error("Unexpected native: "+std::string(name));
 }
};
int unblocked(){return 0;}
SandboxQualification qualified(){SandboxQualification q{};q.process_token=5;q.entity_reads=q.pose=q.rendered_view=q.world_targets=q.physics_targets=q.velocity=q.physics_impulse=q.collision=q.targeting=true;return q;}
void seated_pickup(){
 HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;auto q=qualified();q.ped_detach=q.ped_physics_preparation=true;
 Native native;native.ped=native.attached=true;NativeSandboxPort port(native,&api,[&]{return q;});const auto s=port.inspect(native.target);
 check(s&&port.acquire_target(*s)&&native.writes.empty(),"qualified seated local NPC only enters preparation, without immediate detach or velocity");
 check(port.target_permitted(*s)&&port.prepare_dynamic_hold(*s,0)==SandboxThrowPreparation::Pending&&native.detaches==1&&native.tasks==0,"one detach precedes any knockout task");
 check(port.prepare_dynamic_hold(*s,100)==SandboxThrowPreparation::Pending&&native.detaches==1&&native.tasks==0,"still-attached readback cannot repeat detach or begin knockout");
 native.attached=false;check(port.prepare_dynamic_hold(*s,200)==SandboxThrowPreparation::Pending&&native.tasks==1&&native.velocities==0,"observed attachment clear permits only one normal knockout");
 native.ragdoll=true;check(port.prepare_dynamic_hold(*s,300)==SandboxThrowPreparation::Ready&&native.wakes==1,"actual detached ragdoll permits physics wake");
 check(port.servo_velocity(*s,{1,2,3})==SandboxSubmission::Submitted&&native.velocities==1,"velocity waits for detachment and actual ragdoll");
 native.attached=true;check(!port.target_permitted(*s)&&port.servo_velocity(*s,{1,2,3})==SandboxSubmission::NotSubmitted,"reattachment after readiness stops control instead of detaching again while held");port.release_manipulation(*s);
 Native vehicle;vehicle.ped=vehicle.attached=vehicle.in_vehicle=true;NativeSandboxPort vp(vehicle,&api,[&]{return q;});const auto vs=vp.inspect(vehicle.target);
 check(vs&&!vp.acquire_target(*vs)&&vp.target_reason().find("leave-vehicle")!=std::string::npos&&vehicle.detaches==0,"vehicle occupant gets distinct unsupported leave-vehicle explanation and no generic detach");
 Native prop;prop.attached=true;NativeSandboxPort pp(prop,&api,[&]{return q;});const auto ps=pp.inspect(prop.target);check(ps&&!pp.acquire_target(*ps)&&prop.detaches==0,"ped detachment never broadens attached prop acquisition");
 Native unqualified;unqualified.ped=unqualified.attached=true;q.ped_detach=false;NativeSandboxPort up(unqualified,&api,[&]{return q;});const auto us=up.inspect(unqualified.target);check(us&&!up.acquire_target(*us)&&unqualified.detaches==0,"missing process detach proof preserves refusal");
}
void prop_pickup(){
 HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;auto q=qualified();q.prop_activation=true;
 Native native;native.stat=native.collision_disabled=true;NativeSandboxPort port(native,&api,[&]{return q;});const auto s=port.inspect(native.target);
 check(s&&port.preparation_blocked(*s).empty()&&port.acquire_target(*s)&&native.writes.empty(),"qualified existing-body static prop can enter preparation without early writes");
 check(port.prepare_dynamic_hold(*s,0)==SandboxThrowPreparation::Pending&&native.dynamic_calls==1&&native.collision_calls==1&&native.wakes==0&&native.velocities==0,"one explicit activation waits for later fresh readback before wake or velocity");
 check(port.prepare_dynamic_hold(*s,16)==SandboxThrowPreparation::Ready&&native.dynamic_calls==1&&native.collision_calls==1&&native.wakes==1,"fresh dynamic collision-enabled body permits one wake");
 check(port.servo_velocity(*s,{1,2,3})==SandboxSubmission::Submitted,"prepared actual object can receive qualified intended velocity");port.release_manipulation(*s);
 check(native.dynamic_calls==1&&native.collision_calls==1&&!native.stat&&!native.collision_disabled,"user-intent prop activation persists without guessed inverse on drop");
 Native decoration;decoration.stat=decoration.collision_disabled=decoration.no_body=true;NativeSandboxPort dp(decoration,&api,[&]{return q;});const auto ds=dp.inspect(decoration.target);
 check(ds&&!dp.preparation_blocked(*ds).empty()&&!dp.acquire_target(*ds)&&decoration.dynamic_calls==0,"decorative no-body object remains refused before all activation writes");
 Native absent;absent.stat=absent.collision_disabled=true;q.prop_activation=false;NativeSandboxPort ap(absent,&api,[&]{return q;});const auto as=ap.inspect(absent.target);
 check(as&&!ap.preparation_blocked(*as).empty()&&!ap.acquire_target(*as)&&absent.dynamic_calls==0,"absent fresh prop proof cannot bypass static or collision guards");
 q.prop_activation=true;Native fault;fault.stat=fault.activation_unknown=true;NativeSandboxPort fp(fault,&api,[&]{return q;});const auto fs=fp.inspect(fault.target);check(fs&&fp.acquire_target(*fs),"unknown prop test gets only local lease");
 check(fp.prepare_dynamic_hold(*fs,0)==SandboxThrowPreparation::Unknown&&fault.dynamic_calls==1&&fault.collision_calls==0,"uncertain first activation prevents second setter and velocity");fp.release_manipulation(*fs);check(fp.acquire_target(*fs),"new explicit prop intent may inspect old uncertainty");
 check(fp.prepare_dynamic_hold(*fs,1)==SandboxThrowPreparation::Unknown&&fault.dynamic_calls==1,"new prop intent cannot resend prior unknown activation");
}
void run(){
 HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;auto q=qualified();Native native;NativeSandboxPort port(native,&api,[&]{return q;});
 check(port.dynamic_hold()&&port.blocked(false,true).empty(),"dynamic holding needs no freeze-owner context or coordinate setter qualification");
 const auto subject=port.inspect(native.target);check(subject&&port.acquire_target(*subject),"local scripted prop lease acquired without lifetime ownership changes");
 check(port.prepare_dynamic_hold(*subject,0)==SandboxThrowPreparation::Ready&&native.wakes==1,"existing prop body wakes once");
 check(port.prepare_dynamic_hold(*subject,16)==SandboxThrowPreparation::Ready&&native.wakes==1,"ready control ticks never repeat wake");
 check(port.servo_velocity(*subject,{1,2,3})==SandboxSubmission::Submitted&&port.servo_velocity(*subject,{1,2,3})==SandboxSubmission::Submitted&&native.velocities==2,"new intended control samples are a stream, not impulse retries");
 check(native.writes==std::vector<std::string>{"ACTIVATE_PHYSICS","SET_ENTITY_VELOCITY","SET_ENTITY_VELOCITY"},"holding never freezes, disables collision or teleports");
 check(port.servo_velocity(*subject,{31,0,0})==SandboxSubmission::NotSubmitted&&native.velocities==2,"stream norm bounded30");
 native.throw_velocity=true;check(port.servo_velocity(*subject,{1,2,3})==SandboxSubmission::Unknown,"exception remains unknown for controller to stop");native.throw_velocity=false;
 port.release_manipulation(*subject);check(port.servo_velocity(*subject,{1,2,3})==SandboxSubmission::NotSubmitted,"release removes stream authority without another physics write");
 native.ped=true;q.ped_physics_preparation=true;check(port.acquire_target(*subject),"NPC lease acquired");
 check(port.prepare_dynamic_hold(*subject,100)==SandboxThrowPreparation::Pending&&native.tasks==1,"one NPC task requested");
 check(port.prepare_dynamic_hold(*subject,200)==SandboxThrowPreparation::Pending&&native.tasks==1,"pending task never resent");
 native.ragdoll=true;check(port.prepare_dynamic_hold(*subject,300)==SandboxThrowPreparation::Ready,"observed ragdoll permits stream");
 native.ragdoll=false;check(port.prepare_dynamic_hold(*subject,400)==SandboxThrowPreparation::Pending&&native.tasks==2,"new observed exit AFTER ready permits one new transition");
 port.release_manipulation(*subject);check(port.acquire_target(*subject),"fresh NPC intent");native.throw_task=true;
 check(port.prepare_dynamic_hold(*subject,500)==SandboxThrowPreparation::Unknown,"uncertain task blocks control");check(port.prepare_dynamic_hold(*subject,600)==SandboxThrowPreparation::Unknown&&native.tasks==3,"uncertain task is never repeated");
    port.release_manipulation(*subject);check(port.acquire_target(*subject),"new explicit grab can inspect the unresolved target");
    check(port.prepare_dynamic_hold(*subject,700)==SandboxThrowPreparation::Unknown&&native.tasks==3,"new correlation cannot erase uncertain task ownership");
    native.ragdoll=true;native.throw_task=false;check(port.prepare_dynamic_hold(*subject,800)==SandboxThrowPreparation::Ready,"actual ragdoll readback reconciles earlier uncertain task");
 native.network=true;check(!port.target_permitted(*subject)&&port.servo_velocity(*subject,{1,2,3})==SandboxSubmission::NotSubmitted,"network handoff still ends scripted NPC manipulation before dispatch");native.network=false;
 port.release_manipulation(*subject);q.velocity=false;check(!port.dynamic_hold()&&!port.blocked(false,true).empty(),"missing velocity proof never falls back to unsafe frozen-coordinate holding");
}
}
int main(){try{run();seated_pickup();prop_pickup();std::cout<<checks<<" dynamic native checks passed\n";return 0;}catch(std::exception const&e){std::cerr<<e.what()<<'\n';return 1;}}
