#include "../src/trainer/sandbox_observation.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
struct Port:SandboxObservationPort {
    SandboxSubject actor{{1,2},3,4,{10,20,30}},target{{5,6},7,4,{10,24,31},true,true};
    unsigned reads{};bool velocity_ready{true},view_ready{true},handoff{},fault{},changed_target{};
    std::optional<SandboxSubject> player()override{++reads;if(fault)throw std::runtime_error("getter");auto s=actor;if(handoff)s.model++;return s;}
    std::optional<SandboxSubject> inspect(Entity e)override{++reads;auto s=sandbox_same(e,actor.entity)?actor:target;if(changed_target&&sandbox_same(e,target.entity))s.model++;return s;}
    std::optional<SandboxView> view()override{++reads;return view_ready?std::optional{SandboxView{{50,60,70},{0,0,90},67}}:std::nullopt;}
    std::optional<Vec3> velocity(const SandboxSubject& s)override{++reads;if(handoff_after_velocity)handoff=true;return velocity_ready?std::optional{Vec3{float(s.entity.lo),2,3}}:std::nullopt;}
    bool handoff_after_velocity{};
};
void snapshots(){
    Port p;SandboxObserver observer(p);observer.json_snapshot();check(p.reads==0&&observer.snapshot().sequence==0,"idle serialization does not call a native or scan a pool");
    check(observer.capture(100,p.target)&&observer.snapshot().stable&&observer.snapshot().target_is_held,"explicit capture records a current held identity");
    check(!observer.snapshot().player->is_ped&&!observer.snapshot().target->health_raw&&!observer.snapshot().target->ragdoll,"default optional physical methods preserve old consumers with unavailable fields");
    check(observer.snapshot().target->pose.frozen&&observer.snapshot().target->velocity->x==5&&observer.snapshot().view->position.x==50,"fresh target flags/velocity and final rendered view are retained");
    const auto reads=p.reads;observer.json_snapshot();observer.json_snapshot();check(p.reads==reads,"status updates reuse immutable last observation with zero extra reads");
    p.target.frozen=p.target.collision_disabled=false;p.target.position={40,50,60};check(observer.capture(200)&&!observer.snapshot().target_is_held&&observer.snapshot().target->pose.position.x==40&&!observer.snapshot().target->pose.frozen,"post-drop history reads the same exact target afresh without retaining mutation ownership");
    p.changed_target=true;check(observer.capture(300)&&!observer.snapshot().target,"reused target Entity with changed model cannot masquerade as the old body");p.changed_target=false;
    p.velocity_ready=p.view_ready=false;check(observer.capture(400)&&observer.snapshot().stable&&!observer.snapshot().player->velocity&&!observer.snapshot().view,"partial qualification produces explicit missing values, not guessed zero vectors");
    p.actor.process=8;p.target.process=8;check(observer.capture(500)&&!observer.snapshot().target,"new process clears historical target identity");
    p.handoff_after_velocity=true;check(!observer.capture(600)&&!observer.snapshot().stable&&!observer.snapshot().player&&!observer.snapshot().target&&!observer.snapshot().view,"actor handoff during readback rejects mixed snapshot");p.handoff_after_velocity=p.handoff=false;
    p.target.process=p.actor.process;check(observer.capture_observed(650,p.target)&&observer.snapshot().target&&!observer.snapshot().target_is_held,"submitted blast target readback does not acquire a held lease");
    p.fault=true;check(!observer.capture(700)&&observer.snapshot().sequence==8,"read exception is bounded and never presented as old successful data");
}
struct Native:NativePort {
    Entity player{10,11},target{20,21};unsigned reads{},writes{},physical_reads{};std::uint64_t target_model{200};
    bool target_ped{true},target_ragdoll{true},physical_available{true},change_target_on_health{};
    bool available(std::string_view name)const override{return physical_available||(name!="IS_ENTITY_A_PED"&&name!="IS_PED_RAGDOLL"&&name!="GET_ENTITY_HEALTH");}
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        ++reads;const std::vector<std::uint64_t>a(args);Slots s{};const bool actor=a.size()>1&&a[0]==player.lo;
        if(n=="PLAYER_PED_ID")std::memcpy(s.data(),&player,16);
        else if(n=="DOES_ENTITY_EXIST")s[0]=1;
        else if(n=="GET_ENTITY_MODEL")s[0]=actor?100:target_model;
        else if(n=="GET_ENTITY_COORDS"){const Vec3 p=actor?Vec3{1,2,3}:Vec3{4,5,6};std::memcpy(s.data(),&p,sizeof(p));}
        else if(n=="GET_ENTITY_SPEED_VECTOR"){check(a.size()==3&&a[2]==0,"read-only velocity uses exact qualified world-space threecell getter");const Vec3 p{4,5,6};std::memcpy(s.data(),&p,sizeof(p));}
        else if(n=="GET_FINAL_RENDERED_CAM_COORD"){const Vec3 p{99,88,77};std::memcpy(s.data(),&p,sizeof(p));}
        else if(n=="GET_FINAL_RENDERED_CAM_ROT"){const Vec3 p{0,0,1.57079632679f};std::memcpy(s.data(),&p,sizeof(p));}
        else if(n=="GET_FINAL_RENDERED_CAM_FOV")s[0]=fslot(67);
        else if(n=="_IS_ENTITY_FROZEN"||n=="GET_ENTITY_COLLISION_DISABLED"){}
        else if(n=="IS_ENTITY_A_PED"){++physical_reads;check(a.size()==2,"ped classification uses measured Entity16 two-cell getter");s[0]=actor||target_ped;}
        else if(n=="IS_PED_RAGDOLL"){++physical_reads;check(a.size()==2,"ragdoll uses measured Entity16 two-cell getter");s[0]=!actor&&target_ragdoll;}
        else if(n=="GET_ENTITY_HEALTH"){++physical_reads;check(a.size()==2,"health uses measured Entity16 two-cell getter");s[0]=actor?250:static_cast<std::uint64_t>(static_cast<std::int64_t>(-7));if(!actor&&change_target_on_health)++target_model;}
        else{++writes;throw std::runtime_error("unexpected native");}
        return s;
    }
};
int unblocked(){return 0;}
void native(){
    Native n;HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;
    SandboxQualification q{};q.process_token=50;q.entity_reads=q.pose=q.collision=q.rendered_view=true;
    NativeSandboxPort sandbox(n,&api,[&]{return q;});bool ready=false,velocity_ready=false;
    NativeSandboxObservationPort port(sandbox,n,[&]{return ready;},[&]{return velocity_ready;});SandboxObserver observer(port);
    check(!observer.capture(0)&&n.reads==0,"missing current process read authority does no game calls");ready=true;velocity_ready=true;
    check(observer.capture(1)&&observer.snapshot().player&&observer.snapshot().view->position.x==99&&std::abs(observer.snapshot().view->rotation.z-90)<.001f,"actual native observer uses final rendered origin and converted degrees");
    check(n.physical_reads==0&&!observer.snapshot().player->health_raw,"default-off physical proof makes no optional native calls while pose remains available");
    velocity_ready=false;check(observer.capture(2)&&!observer.snapshot().player->velocity,"velocity authority is independent and cannot be inferred from pose metadata");
    const auto reads=n.reads;observer.json_snapshot();check(n.reads==reads&&n.writes==0,"all observation paths avoid mutation and idle native calls");
    bool physical_ready=true;NativeSandboxObservationPort enriched(sandbox,n,[&]{return ready;},[&]{return velocity_ready;},[&]{return physical_ready;});SandboxObserver physical(enriched);
    const SandboxSubject target{n.target,200,50,{4,5,6}};
    check(physical.capture_observed(3,target)&&physical.snapshot().target&&physical.snapshot().target->is_ped==true&&physical.snapshot().target->ragdoll==true&&physical.snapshot().target->health_raw==-7,"explicit target observation retains actual ped/ragdoll and signed raw-health evidence without declaring death");
    const auto payload=json::dump(physical.json_snapshot());check(payload.find("\"health_raw\":-7")!=std::string::npos&&payload.find("scale/death not interpreted")!=std::string::npos,"cached JSON labels raw health units without guessed percentage/death semantics");
    const auto physical_reads=n.physical_reads;physical.json_snapshot();physical.json_snapshot();check(n.physical_reads==physical_reads,"serializing enriched evidence performs no extra native reads");
    n.target_ped=false;check(physical.capture_observed(4,target)&&physical.snapshot().target->is_ped==false&&!physical.snapshot().target->ragdoll,"non-ped target reports classification and leaves ragdoll unavailable");
    physical_ready=false;const auto before_optional=n.physical_reads;check(physical.capture_observed(5,target)&&!physical.snapshot().target->health_raw&&!physical.snapshot().target->is_ped&&n.physical_reads==before_optional,"revoked cached physical proof immediately removes optional evidence without game calls");
    physical_ready=true;n.physical_available=false;check(physical.capture_observed(6,target)&&!physical.snapshot().target->health_raw&&n.physical_reads==before_optional,"missing native binding leaves optional fields null without disturbing pose readback");
    n.physical_available=true;n.target_ped=true;n.change_target_on_health=true;check(physical.capture_observed(7,target)&&!physical.snapshot().target&&physical.snapshot().player,"target model reuse during health read rejects mixed physical evidence");
}
}
int main(){try{snapshots();native();std::cout<<checks<<" sandbox observation checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
