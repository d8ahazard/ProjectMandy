#include "../src/trainer/sandbox_native.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Ray:NativePort {
    unsigned starts{},polls{};std::uint32_t status{1},hit{1};Entity entity{20,21};Vec3 point{1,12,3};bool corrupt{},offsets{},point_on_last{};Vec3 endpoint{};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        const std::vector<std::uint64_t>a(args);Slots out{};
        if(name=="START_SHAPE_TEST_LOS_PROBE"){
            ++starts;check(a.size()==8&&a[4]==0xffffff7fu&&a[5]==10&&a[6]==11&&a[7]==0,"ray ignores only actor and the original water-probe category");
            check((a[4]&0x80u)==0&&(a[4]&1u)==1&&(a[4]|0x80u)==0xffffffffu,"water exclusion preserves the independent solid-world and every other collision category");
            check(float_value(a[0])==1&&float_value(a[0]>>32)==2&&float_value(a[1])==3,"ray origin exact cells");
            endpoint={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};
            if(!offsets||starts==1)check(endpoint.x==1&&endpoint.y==2+telekinesis_range_metres&&endpoint.z==3,"ray endpoint exactly bounded shared range");
            else check(std::abs(endpoint.x-1)<=telekinesis_range_metres*.016f+.01f&&std::abs(endpoint.z-3)<=telekinesis_range_metres*.016f+.01f&&endpoint.y<=2+telekinesis_range_metres,"widened ray stays inside matching bounded reticle aperture");out[0]=91;
        }else if(name=="GET_SHAPE_TEST_RESULT"){
            ++polls;check(a.size()==6&&a[0]==91&&a[5]==1,"same typed handle and physical-entity result filter");
            check(!(a[2]%16)&&!(a[3]%16)&&!(a[4]%16),"native vector and Entity outputs aligned16");
            if(status==2){*reinterpret_cast<std::uint32_t*>(a[1])=hit;if(point_on_last)point={1+(endpoint.x-1)*.05f,2+(endpoint.y-2)*.05f,3+(endpoint.z-3)*.05f};const float p[4]{point.x,point.y,point.z,0};std::memcpy(reinterpret_cast<void*>(a[2]),p,16);std::memcpy(reinterpret_cast<void*>(a[3]),p,16);std::memcpy(reinterpret_cast<void*>(a[4]),&entity,16);}
            if(corrupt)*reinterpret_cast<std::uint64_t*>(a[2]+16)=0;
            out[0]=status;
        }return out;
    }
};
CameraProbeFrame frame(){return {{10,11},100,9,{1,2,3},{0,1,0}};}
std::optional<Entity> sample(CameraTargetProbe& p,const CameraProbeFrame& f,std::uint64_t now){p.service();return p.select(f,now);}
void aperture_tests(){
 Ray r;r.offsets=r.point_on_last=true;r.status=2;r.entity={};CameraTargetProbe p(r,true);sample(p,frame(),0);
 check(!sample(p,frame(),20)&&p.pending()&&r.starts==2,"world geometry leads only to another independently occluded aperture ray, never a nearest-pool fallback");r.entity={20,21};const auto hit=sample(p,frame(),40);check(hit&&hit->lo==20&&r.starts==2&&!p.pending(),"near-reticle visible entity selected through its own qualified ray");
 Ray wall;wall.offsets=wall.point_on_last=true;wall.status=2;wall.entity={};CameraTargetProbe blocked(wall,true);sample(blocked,frame(),0);for(unsigned i=1;i<=5;++i)sample(blocked,frame(),i*20);check(!blocked.pending()&&wall.starts==5&&wall.polls==5,"solid geometry across aperture completes afterfive rays with no target and no extraquery");
 Ray cancelled;cancelled.offsets=true;CameraTargetProbe c(cancelled,true);sample(c,frame(),0);c.cancel();cancelled.status=2;c.drain();check(cancelled.starts==1&&!c.pending(),"cancelled aperture drains only existing handle and never opens another ray");
}
void shared_target_tests(){
 Ray r;r.status=2;CameraTargetProbe p(r,true);sample(p,frame(),0);check(sample(p,frame(),20).has_value(),"preview completes a visible target");
 const auto starts=r.starts,polls=r.polls;check(sample(p,frame(),21).has_value()&&sample(p,frame(),30).has_value()&&r.starts==starts&&r.polls==polls,"Grab shares the recent preview target without another native ray or poll");
 r.status=1;check(sample(p,frame(),100).has_value()&&r.starts==2,"visibility refresh retains a still-fresh target");check(p.select(frame(),110).has_value()&&r.polls==polls,"selection never polls; gameplay callback owns keepalive");check(sample(p,frame(),120).has_value(),"pending refresh does not flash a valid target amber");
 check(!sample(p,frame(),200),"pending refresh never extends the original180ms target proof");r.status=2;r.hit=0;check(!sample(p,frame(),220),"negative visibility result revokes cached selection");
 check(p.rays_started()==r.starts&&p.results_polled()==r.polls&&p.cache_hits()>=4,"cached diagnostic counters equal actual native submissions and reads");
 Ray cancel;cancel.status=2;CameraTargetProbe c(cancel);sample(c,frame(),0);sample(c,frame(),20);c.cancel();check(!sample(c,frame(),21)&&cancel.starts==2,"holster or ownership transfer clears target proof");
 Ray process;process.status=2;CameraTargetProbe q(process);sample(q,frame(),0);sample(q,frame(),20);auto changed=frame();changed.process=10;check(!sample(q,changed,21)&&process.starts==2,"process change cannot reuse preview target");
 Ray aim;aim.status=2;CameraTargetProbe a(aim);sample(a,frame(),0);changed=frame();changed.direction={.1f,.9949874f,0};check(!sample(a,changed,20)&&a.last_result().rejection=="aim-moved-off-hit","a completed ray must still hit the current aim aperture even within legacy view tolerance");
 Ray edge;edge.offsets=edge.point_on_last=true;edge.status=2;edge.entity={};CameraTargetProbe e(edge,true);sample(e,frame(),0);sample(e,frame(),20);edge.entity={20,21};check(sample(e,frame(),40).has_value(),"off-center target acquired");const auto endpoint=edge.endpoint;check(sample(e,frame(),120).has_value()&&edge.starts==3&&std::abs(edge.endpoint.x-endpoint.x)<.001f,"off-center visibility refresh starts with the winning ray instead of an unrelated center wall");
}
void probe_tests(){
    Ray r;CameraTargetProbe p(r);check(!sample(p,frame(),0)&&p.pending(),"one intent starts pending");
    check(!sample(p,frame(),20)&&p.pending()&&r.starts==1&&r.polls==1,"pending polls same handle without allocating");
    check(p.last_result().observed&&p.last_result().status==1&&p.last_result().rejection=="pending"&&r.polls==1,"pending snapshot is cached without extra polls");
    r.status=2;const auto got=sample(p,frame(),40);check(got&&sandbox_same(*got,r.entity)&&!p.pending(),"complete hit consumes handle");
    check(p.last_result().status==2&&p.last_result().hit==1&&p.last_result().guarded&&p.last_result().entity.lo==20&&p.last_result().point.y==12&&p.last_result().rejection.empty(),"valid ray snapshot retains actual typed output");
    Ray wall;wall.entity={};wall.status=2;CameraTargetProbe w(wall);sample(w,frame(),0);check(!sample(w,frame(),20)&&!w.pending()&&wall.starts==1,"world wall hit never falls through to nearest object");
    check(w.last_result().rejection=="world-geometry-without-entity","world geometry distinguished from invalid or missed probe");
    Ray miss;miss.hit=0;miss.status=2;CameraTargetProbe m(miss);sample(m,frame(),0);check(!sample(m,frame(),1)&&!m.pending(),"no-hit terminal result");
    check(m.last_result().rejection=="no-hit","no-hit snapshot precise");
    Ray invalid;invalid.status=0;CameraTargetProbe i(invalid);sample(i,frame(),0);sample(i,frame(),1);check(i.last_result().rejection=="invalid-handle"&&i.last_result().status==0,"invalid handle is distinct from no hit");
    Ray unexpected;unexpected.status=9;CameraTargetProbe u(unexpected);sample(u,frame(),0);sample(u,frame(),1);check(u.last_result().status==9&&u.last_result().rejection=="unexpected-status"&&u.draining(),"unexpected status retained with original pending handle");
    Ray cancel;CameraTargetProbe c(cancel);c.drain();check(cancel.polls==0,"idle cleanup does no native work");sample(c,frame(),0);c.cancel();check(!c.pending()&&c.draining(),"cancel retains abandoned handle");
    sample(c,frame(),1);check(cancel.starts==1,"new intent cannot race discarded handle");c.drain();check(c.draining(),"pending cancelled handle retained");cancel.status=2;c.drain();check(!c.draining()&&cancel.starts==1,"cancel drains consumed result without acquiring it");
    Ray stale;CameraTargetProbe s(stale);sample(s,frame(),0);auto changed=frame();changed.actor={30,31};check(!s.select(changed,20)&&s.draining()&&stale.polls==0,"actor change cancels before reading stale target");
    Ray moved;CameraTargetProbe v(moved);sample(v,frame(),0);changed=frame();changed.direction={1,0,0};check(!v.select(changed,20)&&v.draining(),"turned camera invalidates original ray");
    Ray late;CameraTargetProbe t(late);sample(t,frame(),0);check(!t.select(frame(),2000)&&t.draining()&&late.polls==0,"bounded2sec deadline retains cleanup");
    Ray bad;CameraTargetProbe b(bad);sample(b,frame(),0);bad.corrupt=true;check(!sample(b,frame(),20)&&b.draining(),"output-overrun contract rejected");bad.corrupt=false;bad.status=2;const auto before_bad_polls=bad.polls;b.drain();check(!sample(b,frame(),100)&&bad.starts==1&&bad.polls==before_bad_polls,"uncertain buffer contract cannot submit or poll again");
    check(b.last_result().rejection=="output-contract-violated","uncertain output remains explicitly unavailable");
    Ray outside;outside.point={9,12,3};outside.status=2;CameraTargetProbe o(outside);sample(o,frame(),0);check(!sample(o,frame(),20),"off-ray result cannot select an entity");check(o.last_result().entity.lo==20&&o.last_result().point.x==9&&o.last_result().rejection=="hit-outside-original-ray","off-ray rejection preserves exact returned point/entity");
}

// Synthetic model of the original query manager: pending polls refresh a
// flag, manager updates clear it, and an unrefreshed next update expires it.
struct ManagedRay:Ray {
 bool alive{},touched{};unsigned expired{};
 Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
  if(name=="START_SHAPE_TEST_LOS_PROBE"){alive=touched=true;return Ray::call(name,args);}
  if(name=="GET_SHAPE_TEST_RESULT"){
   if(!alive){const auto saved=status;status=0;const auto out=Ray::call(name,args);status=saved;return out;}
   touched=true;const auto out=Ray::call(name,args);if(status==0||status==2)alive=false;return out;
  }
  return Ray::call(name,args);
 }
 void update(){if(!alive)return;if(touched)touched=false;else{alive=false;++expired;}}
};
void lifetime_service_tests(){
 ManagedRay r;CameraTargetProbe p(r);p.select(frame(),0);
 for(unsigned tick=0;tick<6;++tick){r.update();p.service();check(r.alive&&r.starts==1&&r.polls==tick+1,"every gameplay callback keeps one native query alive without wall-time progress");}
 check(p.keepalive_polls()==6&&p.invalid_handles()==0,"keepalive diagnostics count actual native reads");
 r.status=2;r.update();p.service();const auto reads=r.polls;check(p.pending()&&!r.alive,"consumed terminal is staged and remains acquisition-pending");
 for(unsigned i=0;i<4;++i)p.service();check(r.polls==reads,"staged terminal never re-queries consumed handle");
 const auto hit=p.select(frame(),40);check(hit&&hit->lo==20&&r.polls==reads&&!p.pending(),"selection consumes only staged value after geometry validation");
 ManagedRay missed;CameraTargetProbe expired(missed);expired.select(frame(),0);missed.update();missed.update();expired.service();check(missed.expired==1&&expired.invalid_handles()==1,"fixture demonstrates actual missing-keepalive failure");check(!expired.select(frame(),20)&&expired.last_result().rejection=="invalid-handle","expired query is reported rather than returning stale hit");
 ManagedRay cancelled;CameraTargetProbe drained(cancelled);drained.select(frame(),0);drained.cancel();
 for(unsigned i=0;i<3;++i){cancelled.update();drained.service();}
 cancelled.status=2;drained.service();const auto count=cancelled.polls;drained.service();drained.drain();check(!drained.draining()&&cancelled.polls==count&&cancelled.starts==1,"discarded handle stays alive until one terminal consumption and cannot allocate another query");
 Ray changed;changed.status=2;CameraTargetProbe staged(changed);staged.select(frame(),0);staged.service();auto actor=frame();actor.actor={30,31};check(!staged.select(actor,20)&&changed.polls==1&&!staged.pending(),"actor change discards staged result without polling its consumed handle");
 Ray center;center.offsets=center.point_on_last=true;center.status=2;CameraTargetProbe aperture(center,true);sample(aperture,frame(),0);const auto first=sample(aperture,frame(),20);check(first&&center.starts==1,"center entity reaches external eligibility check");
 aperture.reject_selection({88,99},"unrelated rejection",21);check(center.starts==1&&aperture.select(frame(),21).has_value(),"stale caller cannot reject another candidate");
 aperture.reject_selection(*first,"Static dock is not movable",21);check(aperture.pending()&&center.starts==2,"ineligible center continues next independent aperture ray");
 center.entity={30,31};const auto side=sample(aperture,frame(),40);check(side&&side->lo==30&&center.starts==2,"visible side vehicle can be selected after center dock rejection without ignoring world");
}
struct World:NativePort {
    Entity player{10,11},target{20,21};bool mission{},statik{},attached{},streaming{},vehicle{true},ped{},network{},frozen{},collision{},read_fault{},setter_fault{},ragdoll{};unsigned grants{},velocity_calls{},knockouts{};std::map<std::string,unsigned> reads;
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        ++reads[std::string(name)];const std::vector<std::uint64_t>a(args);Slots out{};const bool actor=a.size()>1&&a[0]==player.lo;
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&player,16);
        else if(name=="GET_ID_OF_THIS_THREAD")out[0]=42;
        else if(name=="GET_HASH_OF_THIS_SCRIPT_NAME")out[0]=1;
        else if(name=="GET_PLAYER_TARGET_ENTITY"){std::memcpy(reinterpret_cast<void*>(a[1]),&target,16);out[0]=1;}
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL"){if(read_fault)throw std::runtime_error("invented getter fault");out[0]=actor?100:200;}
        else if(name=="GET_ENTITY_COORDS"){const Vec3 p=actor?Vec3{1,2,3}:Vec3{1,12,3};std::memcpy(out.data(),&p,sizeof(p));}
        else if(name=="IS_ENTITY_A_VEHICLE")out[0]=!actor&&vehicle;
        else if(name=="IS_ENTITY_AN_OBJECT")out[0]=!actor&&!vehicle&&!ped;
        else if(name=="IS_ENTITY_A_PED")out[0]=actor||ped;
        else if(name=="IS_ENTITY_A_MISSION_ENTITY")out[0]=mission;
        else if(name=="IS_ENTITY_STATIC")out[0]=statik;
        else if(name=="IS_ENTITY_ATTACHED")out[0]=attached;
        else if(name=="IS_ENTITY_WAITING_FOR_WORLD_COLLISION")out[0]=streaming;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="_IS_ENTITY_FROZEN")out[0]=!actor&&frozen;
        else if(name=="GET_ENTITY_COLLISION_DISABLED")out[0]=!actor&&collision;
        else if(name=="FREEZE_ENTITY_POSITION"){frozen=a[2]!=0;++grants;}
        else if(name=="SET_ENTITY_COLLISION"){collision=a[2]==0;++grants;}
        else if(name=="IS_PED_RAGDOLL")out[0]=ragdoll;
        else if(name=="TASK_KNOCKED_OUT"){check(a==std::vector<std::uint64_t>{target.lo,target.hi,2000,0},"native held throw uses exact normal non-permanent NPC task cells");++knockouts;}
        else if(name=="DOES_ENTITY_HAVE_PHYSICS")out[0]=1;
        else if(name=="APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS"){++velocity_calls;if(setter_fault)throw std::runtime_error("invented uncertain setter");}
        return out;
    }
};
int unblocked(){return 0;}int enter(std::uint32_t){return 0;}int leave(){return 0;}
void eligibility_tests(){
    World w;HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;api.script_context_enter=enter;api.script_context_leave=leave;
    SandboxQualification q{};q.process_token=9;q.entity_reads=q.pose=q.collision=q.targeting=q.velocity=q.world_targets=q.freeze_owner_context=q.freeze_owner_lookup=q.exact_motion=q.physics_targets=q.rendered_view=q.physics_impulse=true;
    NativeSandboxPort p(w,&api,[&]{return q;},{},[](std::uint32_t){return std::optional<std::uint32_t>{1};});
    auto t=p.target();check(t&&t->vehicle,"target inspection records actual vehicle type");check(p.acquire_target(*t),"qualified ambient vehicle lease");w.mission=true;check(p.target_permitted(*t),"local scripted vehicle remains eligible without adopting lifetime ownership");p.release_manipulation(*t);w.mission=false;
    w.statik=true;w.vehicle=false;check(!p.target()&&p.target_reason().find("Static")!=std::string::npos,"static prop refused before lease");
    w.ped=true;t=p.target();check(t&&p.acquire_target(*t),"kinematic NPC is classified by actual ped kind, not static physics state");
    check(p.target_permitted(*t),"captured NPC physics state cannot self-disqualify its lease");p.release_manipulation(*t);
    w.ped=false;w.vehicle=true;t=p.target();check(t&&p.acquire_target(*t),"boat-like vehicle kind remains eligible even with static physics; no water/category-mask guess");p.release_manipulation(*t);
    w.statik=false;
    w.attached=true;check(!p.target(),"attached entity refused");w.attached=false;
    w.streaming=true;check(!p.target(),"incomplete world collision refused");w.streaming=false;
    w.network=true;check(!p.target(),"network entity refused");w.network=false;
    q.physics_targets=false;const auto before=w.reads;check(!p.target()&&w.reads==before,"missing fresh physics proof performs no native reads");
    q.physics_targets=true;t=p.target();check(t&&p.acquire_target(*t),"second target intent acquires after clean release");
    check(p.freeze(*t,true)&&p.collision(*t,false)&&w.frozen&&w.collision,"native adapter owns captured scoped physical state");
    q.world_targets=q.targeting=q.physics_targets=q.velocity=q.exact_motion=q.freeze_owner_lookup=false;w.network=true;w.mission=true;
    check(p.cleanup_blocked(false,true).empty()&&!p.blocked(false,true).empty(),"cleanup uses captured owner without acquisition capabilities or new lookup");
    check(p.freeze(*t,false)&&p.collision(*t,true)&&!w.frozen&&!w.collision,"lost acquisition capability/changed ownership cannot strand exact captured cleanup");
    const auto writes=w.grants;check(p.freeze(*t,false)&&p.collision(*t,true)&&w.grants==writes,"cleanup does not resend already submitted owner setters");
    p.release_state(*t);p.release_manipulation(*t);
    q.world_targets=q.targeting=q.physics_targets=q.velocity=q.exact_motion=q.freeze_owner_lookup=true;w.network=w.mission=false;
    t=p.target();check(t&&p.acquire_target(*t),"throw fixture owns fresh target lease");
    check(p.submit_velocity(*t,{51,0,0})==SandboxSubmission::NotSubmitted&&w.velocity_calls==0,"unsafe velocity fails before submission");
    w.network=true;check(p.submit_velocity(*t,{1,0,0})==SandboxSubmission::NotSubmitted&&w.velocity_calls==0,"network handoff before throw refuses dispatch");w.network=false;
    w.read_fault=true;check(p.submit_velocity(*t,{1,0,0})==SandboxSubmission::NotSubmitted&&w.velocity_calls==0,"getter exception is known not submitted");w.read_fault=false;
    q.physics_impulse=false;check(p.submit_velocity(*t,{1,0,0})==SandboxSubmission::NotSubmitted&&w.velocity_calls==0,"absent independent impulse proof refuses the throw");q.physics_impulse=true;
    w.setter_fault=true;check(p.submit_velocity(*t,{1,0,0})==SandboxSubmission::Unknown&&w.velocity_calls==1,"exception after native entry remains uncertain");w.setter_fault=false;
    check(p.submit_velocity(*t,{1,0,0})==SandboxSubmission::NotSubmitted&&w.velocity_calls==1,"same uncertain impulse lease is never repeated");
    p.release_manipulation(*t);t=p.target();check(t&&p.acquire_target(*t),"a separate later intent reacquires after physical cleanup");
    w.mission=true;check(p.submit_velocity(*t,{1,0,0})==SandboxSubmission::Submitted&&w.velocity_calls==2,"local scripted vehicle receives one impulse without lifetime ownership writes");
    p.release_manipulation(*t);
}
void native_throw_preparation(){
    World w;HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;api.script_context_enter=enter;api.script_context_leave=leave;
    SandboxQualification q{};q.process_token=9;q.entity_reads=q.pose=q.collision=q.targeting=q.velocity=q.world_targets=q.freeze_owner_context=q.freeze_owner_lookup=q.exact_motion=q.physics_targets=q.rendered_view=q.physics_impulse=true;
    NativeSandboxPort p(w,&api,[&]{return q;},{},[](std::uint32_t){return std::optional<std::uint32_t>{1};});
    auto t=p.target();check(t&&p.acquire_target(*t),"native throw preparation owns exact target");
    check(p.prepare_throw(*t,0)==SandboxThrowPreparation::Ready&&w.knockouts==0,"vehicle needs no NPC task qualification");p.release_manipulation(*t);
    w.vehicle=false;w.ped=true;t=p.target();check(t&&p.acquire_target(*t),"native NPC preparation acquires current local NPC");
    check(p.prepare_throw(*t,1)==SandboxThrowPreparation::Refused&&w.knockouts==0,"missing NPC task proof refuses without a task");
    q.ped_physics_preparation=true;check(p.prepare_throw(*t,2)==SandboxThrowPreparation::Pending&&w.knockouts==1,"one qualified finite task starts held NPC preparation");
    check(p.prepare_throw(*t,3)==SandboxThrowPreparation::Pending&&w.knockouts==1,"pending held NPC task is polled not resent");
    w.ragdoll=true;check(p.prepare_throw(*t,4)==SandboxThrowPreparation::Ready&&w.knockouts==1,"actual ragdoll readback makes throw ready");
    check(p.submit_velocity(*t,{1,0,0})==SandboxSubmission::Submitted&&w.velocity_calls==1,"prepared NPC receives one wake and impulse");
    p.release_manipulation(*t);
}
struct DisplayedCamera:World {
    unsigned gameplay_reads{},starts{};bool missing_final{};std::vector<std::uint64_t> ray;
    bool available(std::string_view name)const override{return !missing_final||name!="GET_FINAL_RENDERED_CAM_COORD";}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        Slots out{};
        if(name.starts_with("GET_GAMEPLAY_CAM_")){++gameplay_reads;throw std::runtime_error("wrong camera source");}
        if(name=="GET_FINAL_RENDERED_CAM_COORD"){const Vec3 p{1,2,3};std::memcpy(out.data(),&p,sizeof(p));return out;}
        if(name=="GET_FINAL_RENDERED_CAM_ROT"){check(args.size()==1&&*args.begin()==2,"rendered rotation preserves order2 contract");const Vec3 r{0,0,1.57079632679f};std::memcpy(out.data(),&r,sizeof(r));return out;}
        if(name=="GET_FINAL_RENDERED_CAM_FOV"){out[0]=fslot(63.f);return out;}
        if(name=="START_SHAPE_TEST_LOS_PROBE"){++starts;ray.assign(args);out[0]=91;return out;}
        return World::call(name,args);
    }
};
void displayed_camera_tests(){
    DisplayedCamera w;HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;api.script_context_enter=enter;api.script_context_leave=leave;
    SandboxQualification q{};q.process_token=9;q.entity_reads=q.pose=q.collision=q.targeting=q.velocity=q.world_targets=q.freeze_owner_context=q.freeze_owner_lookup=q.exact_motion=q.physics_targets=true;
    NativeSandboxPort p(w,&api,[&]{return q;},{},[](std::uint32_t){return std::optional<std::uint32_t>{1};});
    check(!p.gameplay_view()&&!p.target()&&w.reads.empty(),"old qualification cannot read a view or dispatch weapon-aim fallback");
    q.rendered_view=q.physics_impulse=true;auto view=p.gameplay_view();check(view&&view->position.x==1&&view->position.y==2&&view->position.z==3,"view origin is final rendered camera");
    check(std::abs(view->rotation.z-90.f)<.001f&&view->fov==63.f&&w.gameplay_reads==0,"rendered radians convert once; FOV unchanged; no gameplay-camera read");
    q.camera_ray=true;check(!p.target()&&p.target_pending()&&w.starts==1,"native target starts exactly one rendered-view ray");
    check(w.ray.size()==8&&std::abs(float_value(w.ray[2])+telekinesis_range_metres-1.f)<.001f&&std::abs(float_value(w.ray[2]>>32)-2.f)<.001f,"ray endpoint follows displayed90degree view rather than hidden gameplay camera");
    w.missing_final=true;check(!p.gameplay_view(),"missing rendered getter never falls back to gameplay-camera values");
}
}
int main(){try{shared_target_tests();aperture_tests();probe_tests();lifetime_service_tests();eligibility_tests();native_throw_preparation();displayed_camera_tests();std::cout<<checks<<" native target checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
