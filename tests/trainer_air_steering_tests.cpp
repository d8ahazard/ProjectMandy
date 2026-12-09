#include "../src/trainer/air_steering.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
struct Port:AirSteeringPort {
    AirSteeringState state{{{1,2},3,4,{0,0,4},true},{0,1,0},{1,0,0}};
    mutable unsigned gates{};unsigned reads{},writes{};bool fault{},ready{true};Vec3 written{};AirSteeringSubmission answer{AirSteeringSubmission::Submitted};
    std::string blocked()const override{++gates;return ready?"":"unqualified";}
    std::optional<AirSteeringState> current()override{++reads;return state;}
    AirSteeringSubmission steer(const AirSteeringState& s,Vec3 v)override{check(super_jump_same(s.actor,state.actor),"steering binds exact actor snapshot");++writes;written=v;if(fault)throw std::runtime_error("uncertain setter");return answer;}
};
void controller(){
    Port p;AirSteeringController c(p);c.advance(0,{1,0,0});check(!c.enabled()&&p.reads==0&&p.gates==0,"default off does no monitoring");
    c.set_enabled(true);c.advance(1,{},false);c.advance(2,{});check(c.enabled()&&!c.active()&&p.reads==0,"menu-enabled idle option waits without reads or writes");
    c.advance(10,{1,0,0});check(c.active()&&p.writes==1&&p.written.y==20,"one directional input starts bounded airborne steering");
    c.advance(20,{1,0,0});check(p.writes==1,"pacing prevents repeated same-frame thrust");
    c.advance(60,{});check(p.writes==1&&c.active(),"neutral observes safety but submits nothing");
    c.advance(110,{1,1,1});check(p.writes==2&&std::abs(p.written.x*p.written.x+p.written.y*p.written.y+p.written.z*p.written.z-400)<.01f,"diagonal speed stays at20m/s total");
    c.advance(160,{1,0,0},false);check(!c.enabled()&&!c.active()&&p.writes==2,"menu/focus ownership stops an active mode before any read or write");
    c.set_enabled(true);c.advance(200,{0,0,1});p.state.actor.model=5;c.advance(250,{1,0,0});check(!c.enabled()&&p.writes==3,"actor handoff stops instead of steering replacement");p.state.actor.model=3;
    c.set_enabled(true);p.answer=AirSteeringSubmission::Unknown;c.advance(300,{1,0,0});c.advance(400,{1,0,0});check(!c.enabled()&&p.writes==4&&c.last_submission()==AirSteeringSubmission::Unknown,"unknown stops mode without replaying velocity");
    c.set_enabled(true);p.answer=AirSteeringSubmission::NotSubmitted;c.advance(500,{1,0,0});check(!c.enabled()&&p.writes==5&&c.last_submission()==AirSteeringSubmission::NotSubmitted,"known dispatch refusal disables further automatic requests");
    c.set_enabled(true);p.answer=AirSteeringSubmission::Submitted;p.fault=true;c.advance(600,{1,0,0});check(!c.enabled()&&p.writes==6&&c.last_submission()==AirSteeringSubmission::Unknown,"exception after entry retains unknown and stops");p.fault=false;
    c.set_enabled(true);c.advance(700,{1,0,0});c.advance(1000,{1,0,0});check(!c.enabled()&&p.writes==7,"missing interval stops held input rather than applying stale steering");
    c.set_enabled(true);c.advance(1100,{1,0,0});for(unsigned t=1150;t<16100;t+=50)c.advance(t,{});c.set_enabled(true);c.advance(16100,{1,0,0});check(!c.enabled()&&p.writes==8,"neutral input and redundant enable do not extend15second deadline");
    for(auto member:{&SuperJumpState::frozen,&SuperJumpState::dead,&SuperJumpState::ragdoll,&SuperJumpState::vehicle}){c.set_enabled(true);p.state.actor.*member=true;c.advance(17000,{1,0,0});check(!c.enabled()&&p.writes==8,"unsafe actor state refuses steering without a setter");p.state.actor.*member=false;}
    c.set_enabled(true);p.state.actor.airborne=false;c.advance(18000,{1,0,0});check(!c.enabled()&&p.writes==8,"grounded player requires a fresh explicit airborne intent");p.state.actor.airborne=true;
    c.set_enabled(true);p.state.actor.velocity.z=-26;c.advance(19000,{1,0,0});check(!c.enabled()&&p.writes==8,"extreme falling speed is refused");p.state.actor.velocity.z=4;
    c.set_enabled(true);c.advance(20000,{1,0,0});c.advance(19999,{1,0,0});check(!c.enabled()&&p.writes==9,"backwards clock cannot extend active steering");
}
struct Native:NativePort {
    Entity actor{10,11};Vec3 rotation{0,0,1.57079632679f},velocity{1,2,3},written{};bool air{true},fault{};unsigned writes{},forbidden{};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        Slots out{};const std::vector<std::uint64_t> a(args);
        if(n=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
        else if(n=="DOES_ENTITY_EXIST")out[0]=1;
        else if(n=="GET_ENTITY_MODEL")out[0]=20;
        else if(n=="IS_ENTITY_IN_AIR")out[0]=air;
        else if(n=="GET_ENTITY_SPEED_VECTOR"){check(a.size()==3&&a[2]==0,"native state reads world velocity");std::memcpy(out.data(),&velocity,sizeof(velocity));}
        else if(n=="GET_FINAL_RENDERED_CAM_ROT"){check(a.size()==1&&a[0]==2,"displayed camera uses proved rotation order");std::memcpy(out.data(),&rotation,sizeof(rotation));}
        else if(n=="SET_ENTITY_VELOCITY"){++writes;check(a.size()==4&&a[0]==actor.lo&&a[1]==actor.hi,"velocity uses exact entity16/fourcell contract");written={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};if(fault)throw std::runtime_error("unknown");}
        else if(n=="GET_VEHICLE_PED_IS_USING"||n=="_IS_ENTITY_FROZEN"||n=="IS_ENTITY_DEAD"||n=="IS_PED_RAGDOLL"||n=="IS_PED_JUMPING"||n=="IS_PED_FALLING"){}
        else{++forbidden;throw std::runtime_error("unexpected mutation/native");}
        return out;
    }
};
void native(){
    Native n;AirSteeringQualification q{};NativeAirSteeringPort p(n,[&]{return q;});check(!p.current(),"missing proof refuses native state");q={40,true,true,true};auto s=p.current();check(s&&std::abs(s->forward.x+1)<.001f&&std::abs(s->right.y-1)<.001f,"rendered radians supply forward/right basis");
    check(p.steer(*s,{0,20,0})==AirSteeringSubmission::Submitted&&n.written.y==20,"qualified native velocity can request one steer");
    const auto writes=n.writes;check(p.steer(*s,{20,20,20})==AirSteeringSubmission::NotSubmitted&&n.writes==writes,"total speed above20 rejected");
    q.process_token=41;check(p.steer(*s,{0,20,0})==AirSteeringSubmission::NotSubmitted&&n.writes==writes,"old process snapshot rejected");q.process_token=40;
    n.air=false;check(p.steer(*s,{0,20,0})==AirSteeringSubmission::NotSubmitted,"landed actor cannot receive further steering");n.air=true;
    n.fault=true;check(p.steer(*s,{0,20,0})==AirSteeringSubmission::Unknown&&n.writes==writes+1,"native setter exception remains uncertain");check(n.forbidden==0,"no gravity/collision/freeze/camera writes or unknown native calls");
}
}
int main(){try{controller();native();std::cout<<checks<<" air steering checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
