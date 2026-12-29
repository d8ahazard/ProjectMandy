#include "../src/trainer/sandbox_native.hpp"
#include "../src/trainer/reticle_travel.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Ray:NativePort {
    unsigned starts{},polls{};std::uint32_t status{1},hit{1};Entity entity{20,21};Vec3 point{1,12,3};bool corrupt{},offsets{},point_on_last{},surface{};Vec3 endpoint{},normal{0,0,1};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        const std::vector<std::uint64_t>a(args);Slots out{};
        if(name=="START_SHAPE_TEST_LOS_PROBE"){
            ++starts;check(a.size()==8&&a[4]==0xffffff7fu&&a[5]==10&&a[6]==11&&a[7]==0,"surface and entity queries include vehicles and exclude only water");
            if(!surface)check((a[4]&0x80u)==0&&(a[4]&1u)==1&&(a[4]|0x80u)==0xffffffffu,"water exclusion preserves the independent solid-world and every other collision category");
            check(float_value(a[0])==1&&float_value(a[0]>>32)==2&&float_value(a[1])==3,"ray origin exact cells");
            endpoint={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};
            if(surface&&starts>1)check(endpoint.x==1&&endpoint.y>2&&endpoint.y<=telekinesis_world_xy&&endpoint.z==3,"streamed ray stays on original camera axis in world bounds");
            else if(!offsets||starts==1)check(endpoint.x==1&&endpoint.y==telekinesis_world_xy&&endpoint.z==3,"ray endpoint exactly bounded shared range");
            else check(std::abs(endpoint.x-1)<=telekinesis_range_metres*.016f+.01f&&std::abs(endpoint.z-3)<=telekinesis_range_metres*.016f+.01f&&endpoint.y<=telekinesis_world_xy+.01f,"widened ray stays inside matching bounded reticle aperture");out[0]=91;
        }else if(name=="GET_SHAPE_TEST_RESULT"){
            ++polls;check(a.size()==6&&a[0]==91&&a[5]==1,"same typed handle and physical-entity result filter");
            check(!(a[2]%16)&&!(a[3]%16)&&!(a[4]%16),"native vector and Entity outputs aligned16");
            if(status==2){*reinterpret_cast<std::uint32_t*>(a[1])=hit;if(point_on_last)point={1+(endpoint.x-1)*.05f,2+(endpoint.y-2)*.05f,3+(endpoint.z-3)*.05f};const float p[4]{point.x,point.y,point.z,0};std::memcpy(reinterpret_cast<void*>(a[2]),p,16);const float n[4]{normal.x,normal.y,normal.z,0};std::memcpy(reinterpret_cast<void*>(a[3]),n,16);std::memcpy(reinterpret_cast<void*>(a[4]),&entity,16);}
            if(corrupt)*reinterpret_cast<std::uint64_t*>(a[2]+16)=0;
            out[0]=status;
        }return out;
    }
};
CameraProbeFrame frame(){return {{10,11},100,9,{1,2,3},{0,1,0}};}
struct LandingRay:Ray {
 bool no_floor{},blocked_clearance{},bad_segment_hit{},invalid_child{};Vec3 from{};unsigned child_starts{};std::vector<std::pair<Vec3,Vec3>> segments;
 LandingRay(){surface=true;status=2;entity={};normal={0,-1,0};}
 Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
  const std::vector<std::uint64_t>a(args);Slots out{};
  if(name=="START_SHAPE_TEST_LOS_PROBE"&&starts){
   ++starts;++child_starts;check(a.size()==8&&a[5]==10&&a[6]==11,"follow-up retains the actual player GUID and checked ray ABI");
   from={float_value(a[0]),float_value(a[0]>>32),float_value(a[1])};endpoint={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};segments.emplace_back(from,endpoint);out[0]=91;return out;
  }
  if(name=="GET_SHAPE_TEST_RESULT"&&child_starts){
   ++polls;const bool down=endpoint.z<from.z;const bool contact=down?!no_floor:blocked_clearance;
   *reinterpret_cast<std::uint32_t*>(a[1])=contact;Vec3 p=down?Vec3{from.x,from.y,0.f}:Vec3{(from.x+endpoint.x)*.5f,(from.y+endpoint.y)*.5f,(from.z+endpoint.z)*.5f};
   if(bad_segment_hit)p.x+=100.f;
   const float xyz[4]{p.x,p.y,p.z,0},n[4]{0,0,1,0};std::memcpy(reinterpret_cast<void*>(a[2]),xyz,16);std::memcpy(reinterpret_cast<void*>(a[3]),n,16);Entity none{};std::memcpy(reinterpret_cast<void*>(a[4]),&none,16);out[0]=invalid_child?0:2;return out;
  }
  return Ray::call(name,args);
 }
};
void wall_landing_tests(){
 LandingRay r;unsigned moves{};Vec3 destination{};auto current=frame();ReticleTravel t(r,[&]{return std::optional<CameraProbeFrame>{current};},[&](Vec3 p){++moves;destination=p;return true;});
 check(t.begin(0),"wall landing starts from the actual rendered-camera query");t.advance(50,true);
 check(t.active()&&r.child_starts==1&&moves==0,"wall hit starts a bounded front-face column, never a wall teleport");
 check(r.segments[0].first.y<12.f&&r.segments[0].second.y<12.f,"nearby column remains on the camera-facing side of the occluding wall");
 for(unsigned now=100;now<=1000&&t.active();now+=50)t.advance(now,true);
 check(t.submitted()&&!t.active()&&moves==1&&r.child_starts==6,"one supported floor plus five clear space rays submits once");
 check(std::abs(destination.y-10.75f)<.001f&&std::abs(destination.z-1.2f)<.001f,"resolved floor uses the existing measured landing offset policy");
 t.advance(1500,true);check(moves==1,"resolved wall landing cannot replay after completion");
 for(unsigned variant=0;variant<4;++variant){
  LandingRay denied;denied.no_floor=variant==0;denied.blocked_clearance=variant==1;denied.bad_segment_hit=variant==2;denied.invalid_child=variant==3;unsigned warped{};
  ReticleTravel safe(denied,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warped;return true;});safe.begin(0);
  for(unsigned now=50;now<4000&&safe.active();now+=50)safe.advance(now,true);
  check(!safe.active()&&!safe.submitted()&&warped==0,"missing ground, blocked space, invalid geometry and expired handles cannot teleport");
  check(denied.child_starts<=18,"wall landing search has a fixed bound of three columns and five clearance rays each");
  if(variant==2)check(denied.child_starts==1,"invalid geometry stops immediately");
  if(variant==3){
   check(denied.child_starts==3,"dead handles get two bounded replacement attempts");
   for(const auto& query:denied.segments)check(query.first.x==denied.segments[0].first.x&&query.first.y==denied.segments[0].first.y&&query.first.z==denied.segments[0].first.z&&query.second.x==denied.segments[0].second.x&&query.second.y==denied.segments[0].second.y&&query.second.z==denied.segments[0].second.z,"reacquire the exact same segment, never skip an obstruction");
  }
 }
 LandingRay changed;current=frame();ReticleTravel stale(changed,[&]{return std::optional<CameraProbeFrame>{current};},[&](Vec3){++moves;return true;});stale.begin(0);stale.advance(50,true);current.actor.hi++;
 stale.advance(100,true);check(!stale.active()&&changed.child_starts==1&&moves==1,"real player change cancels a follow-up without fabricating a camera or launching another segment");
}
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
 // Real integration regression: begin allocates immediately, but accepting
 // a landing waits250ms. Two engine updates without getter keepalive expire
 // the handle regardless of whether the intended destination is nearby.
 ManagedRay held;held.surface=true;unsigned premature_moves{};
 ReticleTravel paused(held,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++premature_moves;return true;});
 check(paused.begin(0),"reticle hold begins one native query immediately");
 held.update();held.update();paused.advance(250,true);
 check(held.expired==1&&paused.active()&&!paused.submitted()&&premature_moves==0&&held.starts==2,"unserviced 250ms hold expires and replaces the query without committing travel");
 ManagedRay kept;kept.surface=true;unsigned landed{};
 ReticleTravel live(kept,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3 destination){check(destination.y==12,"staged nearby collision remains the only destination");++landed;return true;});
 check(live.begin(0),"kept-alive reticle intent allocates once");
 for(unsigned tick=0;tick<6;++tick){kept.update();if(tick==3)kept.status=2;live.service();check(landed==0&&!live.submitted(),"early transport service never accepts a landing or bypasses the resume hold");}
 const auto polled=kept.polls;live.advance(250,true,true);
 check(live.submitted()&&landed==1&&kept.starts==1&&kept.expired==0&&kept.polls==polled,"per-callback keepalive stages terminal once then accepts after250ms without replay or duplicate polling");
 live.service();live.advance(300,true,true);check(landed==1&&kept.starts==1&&kept.polls==polled,"completed reticle landing cannot replay after further callbacks");
 ManagedRay abandoned;abandoned.surface=true;unsigned forbidden{};
 ReticleTravel cancelled_travel(abandoned,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++forbidden;return true;});
 cancelled_travel.begin(0);abandoned.update();cancelled_travel.service();cancelled_travel.cancel("Menu opened during resume hold");abandoned.status=2;abandoned.update();cancelled_travel.service();cancelled_travel.advance(250,false,true);
 check(!cancelled_travel.active()&&!cancelled_travel.submitted()&&forbidden==0&&abandoned.starts==1,"cancelled hold drains its one query without selecting its staged hit");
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
    unsigned gameplay_reads{},starts{};bool missing_final{},distant{};std::vector<std::uint64_t> ray;
    bool available(std::string_view name)const override{return !missing_final||name!="GET_FINAL_RENDERED_CAM_COORD";}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        Slots out{};
        if(distant&&name=="GET_SHAPE_TEST_RESULT"){
            const std::vector<std::uint64_t> a(args);*reinterpret_cast<std::uint32_t*>(a[1])=1;
            const float point[4]{-1999,2,3,0},normal[4]{0,0,1,0};
            std::memcpy(reinterpret_cast<void*>(a[2]),point,16);std::memcpy(reinterpret_cast<void*>(a[3]),normal,16);
            std::memcpy(reinterpret_cast<void*>(a[4]),&target,16);out[0]=2;return out;
        }
        if(distant&&name=="GET_ENTITY_COORDS"&&*args.begin()==target.lo){const Vec3 point{-1999,2,3};std::memcpy(out.data(),&point,sizeof(point));return out;}
        if(name.starts_with("GET_GAMEPLAY_CAM_")){++gameplay_reads;throw std::runtime_error("wrong camera source");}
        if(name=="GET_FINAL_RENDERED_CAM_COORD"){const Vec3 p{1,2,3};std::memcpy(out.data(),&p,sizeof(p));return out;}
        if(name=="GET_FINAL_RENDERED_CAM_ROT"){check(args.size()==1&&*args.begin()==2,"rendered rotation preserves order2 contract");const Vec3 r{0,0,1.57079632679f};std::memcpy(out.data(),&r,sizeof(r));return out;}
        if(name=="GET_FINAL_RENDERED_CAM_FOV"){out[0]=fslot(63.f);return out;}
        if(name=="START_SHAPE_TEST_LOS_PROBE"){++starts;ray.assign(args);out[0]=90+starts;return out;}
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
    check(w.ray.size()==8&&std::abs(float_value(w.ray[2])+telekinesis_world_xy)<.02f&&std::abs(float_value(w.ray[2]>>32)-2.f)<.02f,"ray endpoint follows displayed90degree view rather than hidden gameplay camera");
    w.distant=true;
    check(!p.power_target()&&p.power_pending()&&w.starts==2,"power starts an independent sight line while preview drains");
    p.cancel_preview();p.poll_target_cleanup();const auto hit=p.power_target();
    check(hit&&hit->position.x==-1999&&sandbox_same(hit->entity,w.target),"preview cancellation preserves exact entity acquired two kilometres away");
    check(p.preview_target(1000)==1&&p.preview_surface()==ReticleSurface::Unknown,"new preview has no stale action hit");
    p.poll_target_cleanup();
    check(p.preview_target(1040)==2&&p.preview_surface()==ReticleSurface::Contact,"same centre result provides distinct entity and strike cues");
    p.cancel_preview();check(p.preview_surface()==ReticleSurface::Unknown,"cancellation drops geometry cue immediately");
    w.missing_final=true;check(!p.gameplay_view(),"missing rendered getter never falls back to gameplay-camera values");
}
}
void world_range_tests(){
 check(CameraTargetProbe::range()>200000.f,"numerical envelope is not a claim of live collision range");
 check(std::abs(CameraTargetProbe::ray_distance(frame())-(telekinesis_world_xy-2.f))<.01f,"ray clips at existing positive world-coordinate envelope");
 auto f=frame();f.direction={0,-1,0};check(std::abs(CameraTargetProbe::ray_distance(f)-(telekinesis_world_xy+2.f))<.01f,"negative direction remains finite and world bounded");
 f=frame();f.direction={0,0,1};check(std::abs(CameraTargetProbe::ray_distance(f)-(telekinesis_world_z-3.f))<.01f,"upward rays do not inject infinite or outside-world endpoints");
 Ray distant;distant.status=2;distant.point={1,20002,3};CameraTargetProbe p(distant);sample(p,frame(),0);check(sample(p,frame(),20).has_value(),"synthetic20km hit validates geometry only, not game streaming coverage");
 check(p.last_result().endpoint.y==telekinesis_world_xy&&std::abs(p.last_result().query_distance_metres-(telekinesis_world_xy-2))<.01f&&p.last_result().hit_distance_available&&p.last_result().hit_distance_metres==20000,"diagnostics distinguish submitted finite span from actual synthetic contact distance");
 Ray far_surface;far_surface.surface=true;far_surface.status=2;far_surface.entity={};far_surface.point={1,20002,3};unsigned moved{};ReticleTravel t(far_surface,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3 dest){++moved;return std::abs(dest.y-20002.f)<.1f;});check(t.begin(0),"long reticle travel intent begins");t.advance(50,true);check(moved==1&&t.submitted(),"distant solid hit passes once into existing streaming/collision travel");
}
void checked_query_tests(){
 struct CheckedRay:Ray {
  NativeCallState start_state{NativeCallState::Returned},read_state{NativeCallState::Returned};
  NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
   const auto state=name=="START_SHAPE_TEST_LOS_PROBE"?start_state:read_state;
   if(state==NativeCallState::NotSubmitted)return {{},state};
   return {call(name,args),state};
  }
 };
 CheckedRay failed_start;failed_start.start_state=NativeCallState::Failed;CameraTargetProbe start(failed_start);start.select(frame(),0);
 check(start.transport_uncertain()&&start.last_result().rejection=="submission-unconfirmed"&&failed_start.starts==1,"failed checked start cannot masquerade as native handle zero");start.select(frame(),100);check(failed_start.starts==1,"unknown allocation outcome cannot start another query");
 CheckedRay failed_read;CameraTargetProbe read(failed_read);read.select(frame(),0);failed_read.read_state=NativeCallState::Failed;read.service();
 check(read.transport_uncertain()&&read.draining()&&read.last_result().rejection=="result-read-failed"&&read.invalid_handles()==0,"failed checked result cannot fabricate status0 and discard a possibly consumed handle");const auto attempts=failed_read.polls;read.service();read.select(frame(),100);check(failed_read.polls==attempts&&failed_read.starts==1,"uncertain result is neither repolled nor resubmitted");
 CheckedRay withheld;CameraTargetProbe retry(withheld);retry.select(frame(),0);withheld.read_state=NativeCallState::NotSubmitted;retry.service();check(retry.pending()&&!retry.transport_uncertain()&&withheld.polls==0&&retry.last_result().rejection=="result-not-submitted","known unentered getter retains the same handle without inventing a result");withheld.read_state=NativeCallState::Returned;withheld.status=2;retry.service();check(retry.select(frame(),30).has_value()&&withheld.starts==1&&withheld.polls==1,"later eligible getter can finish the original unconsumed handle");
 CheckedRay refresh;refresh.status=2;CameraTargetProbe cached(refresh);sample(cached,frame(),0);check(sample(cached,frame(),20).has_value(),"initial cached visibility is qualified");refresh.start_state=NativeCallState::Failed;check(!cached.select(frame(),100)&&cached.transport_uncertain()&&refresh.starts==2,"an unknown refresh allocation cannot lend an older cache proof");
}
void distant_preparation_tests(){
 auto current=frame();Ray r;r.surface=true;r.status=2;r.hit=0;r.entity={};unsigned prepares{},releases{},moves{};bool focus{};
 ReticleTravel t(r,[&]{return std::optional<CameraProbeFrame>{current};},[&](Vec3 point){check(!focus,"prefetch focus releases before ordinary travel starts");check(point.y==2002,"only the actual hit becomes a destination");++moves;return true;});
 t.configure_preparation([&](Vec3 p){++prepares;focus=true;check(p.y==current.origin.y+(prepares==1?500.f:1500.f),"prefetch stage samples camera ray without inventing a landing");return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Acquired,{}};},[&]{++releases;focus=false;return true;});
 t.begin(0);t.advance(50,true);check(t.focus_owned()&&t.preparation_stage()==1&&moves==0&&r.starts==1,"genuine no-hit requests500m preparation without movement");t.advance(200,true);t.advance(400,true);t.advance(450,true);check(t.preparation_stage()==2&&prepares==2&&moves==0,"a second genuine full-origin no-hit advances to1500m preparation");t.advance(600,true);t.advance(800,true);r.hit=1;r.point={1,2002,3};t.advance(850,true);
 check(t.submitted()&&!t.active()&&!t.focus_owned()&&moves==1&&releases==1&&r.starts==3,"actual2km surface after preparation submits one existing travel transaction");
 check(t.probe_snapshot().hit_distance_available&&t.probe_snapshot().hit_distance_metres==2000,"reticle diagnostics expose observed distant contact, not prefetch distance");
 Ray empty;empty.surface=true;empty.status=2;empty.hit=0;unsigned requests{},clears{},warps{};ReticleTravel none(empty,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warps;return true;});
 check(none.reach()==telekinesis_range_metres&&none.preparation_steps()>8,"default streaming extends through the supported world");none.configure_reach(8000,300);
 none.configure_preparation([&](Vec3){++requests;return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Acquired,{}};},[&]{++clears;return true;});none.begin(0);
 const auto steps=static_cast<unsigned>(none.preparation_steps());check(steps==5,"custom reach prepares five distant steps out to 8 km");
 for(unsigned i=0;i<steps;++i){const auto at=i*400;none.advance(at+50,true);none.advance(at+200,true);none.advance(at+400,true);}none.advance(steps*400+100,true);
 check(!none.active()&&!none.submitted()&&requests==steps&&empty.starts==steps+1&&clears==1&&warps==0,"bounded preparation stages never turn an empty endpoint or sky into a warp");
 Ray far;far.surface=true;far.status=2;far.hit=0;std::vector<float> far_points;ReticleTravel reach(far,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warps;return true;});
 reach.configure_preparation([&](Vec3 p){far_points.push_back(p.y-frame().origin.y);return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Acquired,{}};},[]{return true;});
 reach.configure_reach(16000,600);check(reach.preparation_steps()==8&&reach.stream_wait()==600,"a longer reach adds distant steps and keeps its settle time");
 reach.begin(0);for(unsigned i=0;i<8;++i){const auto at=i*800;reach.advance(at+50,true);reach.advance(at+400,true);reach.advance(at+700,true);}reach.advance(8*800+100,true);
 check(far_points.size()==8&&std::abs(far_points[6]-15000.f)<1&&std::abs(far_points.back()-16000.f)<1&&!reach.active()&&warps==0,"the last step stops exactly at the chosen reach and an empty ray still never warps");
 reach.configure_reach(100000,10);check(reach.reach()==100000&&reach.stream_wait()==200,"reach can exceed 20km and settle time stays bounded");
 Ray motion;motion.surface=true;motion.status=2;motion.hit=0;current=frame();unsigned cancelled_clear{};ReticleTravel cancelled(motion,[&]{return std::optional<CameraProbeFrame>{current};},[&](Vec3){++warps;return true;});cancelled.configure_preparation([](Vec3){return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Acquired,{}};},[&]{++cancelled_clear;return true;});cancelled.begin(0);cancelled.advance(50,true);current.origin.x+=20;cancelled.advance(100,true);check(cancelled.active(),"flight motion preserves pending stream intent");current.direction={1,0,0};cancelled.advance(120,true);check(!cancelled.active()&&cancelled_clear==1&&motion.starts==1&&warps==0,"turning away during prefetch cancels and releases owned focus without another query");
 Ray busy;busy.surface=true;busy.status=2;busy.hit=0;unsigned foreign_clears{};ReticleTravel foreign(busy,[]{return std::optional<CameraProbeFrame>{frame()};},[](Vec3){return true;});foreign.configure_preparation([](Vec3){return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Refused,"Another focus owner"};},[&]{++foreign_clears;return true;});foreign.begin(0);foreign.advance(50,true);check(!foreign.active()&&foreign_clears==0,"refused prefetch never clears another service's streaming focus");
 Ray uncertain;uncertain.surface=true;uncertain.status=2;uncertain.hit=0;bool release_ready{};ReticleTravel cleanup(uncertain,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warps;return true;});cleanup.configure_preparation([](Vec3){return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Uncertain,{}};},[&]{return release_ready;});cleanup.begin(0);cleanup.advance(50,true);check(cleanup.active()&&cleanup.focus_owned()&&std::string(cleanup.phase())=="cleanup"&&uncertain.starts==1,"uncertain preparation retains cleanup only; no ray replay or movement");release_ready=true;cleanup.advance(100,false);check(!cleanup.active()&&!cleanup.focus_owned()&&warps==0,"owned cleanup can acknowledge while normal gameplay actions are withheld");
 Ray timeout;timeout.surface=true;timeout.status=2;timeout.hit=0;unsigned deadline_clear{};ReticleTravel deadline(timeout,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warps;return true;});deadline.configure_preparation([](Vec3){return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Acquired,{}};},[&]{++deadline_clear;return true;});deadline.configure_reach(8000,300);deadline.begin(0);deadline.advance(50,true);deadline.advance(12000,true);check(!deadline.active()&&deadline_clear==1&&timeout.starts==1&&warps==0,"total12second acquisition bound releases focus without a new late query");
 Ray wall;wall.surface=true;wall.status=2;wall.hit=0;unsigned wall_prepares{},wall_releases{};ReticleTravel occluded(wall,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warps;return true;});occluded.configure_preparation([&](Vec3){++wall_prepares;return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Acquired,{}};},[&]{++wall_releases;return true;});occluded.begin(0);occluded.advance(50,true);occluded.advance(200,true);occluded.advance(400,true);wall.hit=1;wall.entity={};wall.normal={1,0,0};wall.point={1,12,3};occluded.advance(450,true);check(!occluded.active()&&!occluded.submitted()&&wall_prepares==1&&wall_releases==1&&wall.starts==3&&warps==0,"a failed front-side follow-up after preparation stops without skipping the wall or replaying a query");
 Ray plain;plain.surface=true;plain.status=2;plain.hit=0;ReticleTravel no_preparation(plain,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warps;return true;});no_preparation.begin(0);no_preparation.advance(50,true);no_preparation.advance(100,true);check(!no_preparation.active()&&plain.starts==1&&warps==0&&no_preparation.probe_snapshot().rejection=="no-hit","one genuine no-hit ends an unprepared intent without silently rebuilding rays");
 Ray retained;retained.surface=true;retained.status=2;retained.hit=0;bool clear_ready{};unsigned release_attempts{};ReticleTravel no_late_move(retained,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++warps;return true;});no_late_move.configure_preparation([](Vec3){return ReticlePreparationDecision{ReticlePreparationDecision::Kind::Acquired,{}};},[&]{++release_attempts;return clear_ready;});no_late_move.begin(0);no_late_move.advance(50,true);no_late_move.advance(200,true);no_late_move.advance(400,true);retained.hit=1;no_late_move.advance(450,true);check(no_late_move.active()&&no_late_move.focus_owned()&&release_attempts==1&&warps==0,"unacknowledged focus release blocks movement without immediately repeating the release");clear_ready=true;no_late_move.advance(500,false);check(!no_late_move.active()&&!no_late_move.submitted()&&warps==0,"later cleanup acknowledgement does not replay a saved landing");
}
void reticle_travel_tests(){
 {
    Ray hover;hover.surface=true;hover.status=2;hover.entity={};hover.normal={0,0,1};unsigned submissions{};
    ReticleTravel travel(hover,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++submissions;return true;});
    check(travel.begin(0),"begin hovering");travel.advance(20,true,false,true);
    check(travel.active()&&!submissions,"hover waits without clearing a freeze");
    travel.advance(80,true);check(travel.submitted()&&submissions==1,"submit once when hover settles");
    check(travel.begin(200),"begin frozen hover");travel.advance(210,true,false,true);travel.advance(980,true,false,true);
    check(!travel.active()&&!travel.submitted()&&submissions==1,"persistent game freeze cancels safely");
 }
 {
    Ray expired;expired.surface=true;expired.status=0;unsigned submissions{};
    ReticleTravel retry(expired,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++submissions;return true;});
    check(retry.begin(0),"begin expiring surface probe");retry.advance(20,true);
    check(retry.active()&&expired.starts==2&&!submissions,"dead handle reacquires the same aim without moving");
    expired.status=2;expired.normal={0,0,1};expired.entity={};retry.advance(40,true);
    check(!retry.active()&&retry.submitted()&&submissions==1,"one fresh hit submits exactly one destination");
    expired.status=0;retry.begin(100);retry.advance(120,true);retry.advance(140,true);retry.advance(160,true);
    check(!retry.active()&&!retry.submitted()&&expired.starts==5&&submissions==1,"two replacement handles maximum per intent");
 }
 Ray vehicle;vehicle.surface=true;vehicle.status=2;vehicle.normal={1,0,0};unsigned seats{},floor_moves{};
 ReticleTravel seat(vehicle,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++floor_moves;return true;},[&](const CameraSurfaceHit& hit,std::uint64_t){check(hit.entity.lo==20,"typed hit preserves actual vehicle reference");++seats;return ReticleLandingDecision{ReticleLandingDecision::Kind::Submitted,"Seat request submitted once"};});
 check(seat.begin(0),"vehicle reticle intent begins");seat.advance(20,true);check(seat.submitted()&&seats==1&&floor_moves==0,"vehicle side hit goes to qualified seat route before floor normal check and never roof drops");

 Ray ground;ground.surface=true;ground.status=2;ground.entity={};auto current=frame();unsigned moves{};Vec3 destination{};
 ReticleTravel travel(ground,[&](){return std::optional<CameraProbeFrame>{current};},[&](Vec3 point){++moves;destination=point;return true;});
 check(travel.begin(0)&&!travel.begin(1),"one reticle intent owns one center query");travel.advance(50,true);
 check(moves==1&&travel.submitted()&&!travel.active()&&ground.starts==1,"anonymous static geometry submits one normal travel transaction");
 check(destination.x==1&&destination.y==12&&std::abs(destination.z-4.2f)<.001f,"landing offset is above the observed floor");travel.advance(100,true);check(moves==1,"completed intent never repeats relocation");
 Ray wall;wall.surface=true;wall.status=2;wall.normal={1,0,0};ReticleTravel denied(wall,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++moves;return true;});denied.begin(0);denied.advance(50,true);check(!denied.active()&&!denied.submitted()&&moves==1,"vertical wall cannot become a landing point");
 Ray pending;pending.surface=true;ReticleTravel cancelled(pending,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++moves;return true;});cancelled.begin(0);cancelled.advance(50,false);pending.status=2;cancelled.advance(100,false);check(!cancelled.active()&&moves==1&&pending.starts==1,"menu cancellation drains only its outstanding query");
 Ray changed;changed.surface=true;changed.status=2;current=frame();ReticleTravel stale(changed,[&](){return std::optional<CameraProbeFrame>{current};},[&](Vec3){++moves;return true;});stale.begin(0);current.process=10;stale.advance(50,true);check(!stale.active()&&moves==1,"changed process cannot move a replacement actor");
 Ray aim;aim.surface=true;aim.status=2;current=frame();ReticleTravel moved(aim,[&](){return std::optional<CameraProbeFrame>{current};},[&](Vec3){++moves;return true;});moved.begin(0);current.origin.x+=22;moved.advance(50,true);check(!moved.active()&&moves==2&&moved.submitted()&&moved.probe_snapshot().origin.x==1,"moving camera preserves original clicked point instead of cancelling or retargeting");
 Ray timeout;timeout.surface=true;ReticleTravel bounded(timeout,[]{return std::optional<CameraProbeFrame>{frame()};},[&](Vec3){++moves;return true;});bounded.begin(0);bounded.advance(4600,true);check(!bounded.active()&&!bounded.submitted()&&moves==2,"unresolved query has a bounded deadline and cannot move anything");
}
int main(){try{wall_landing_tests();world_range_tests();checked_query_tests();distant_preparation_tests();reticle_travel_tests();shared_target_tests();aperture_tests();probe_tests();lifetime_service_tests();eligibility_tests();native_throw_preparation();displayed_camera_tests();std::cout<<checks<<" native target checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
