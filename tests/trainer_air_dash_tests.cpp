#include "../src/trainer/air_dash.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool yes,const char*why){++checks;if(!yes)throw std::runtime_error(why);}
struct Port:AirDashPort {
    AirDashState state{{{1,2},3,4,{2,3,4},true,false,true},{0,1,0}};
    mutable unsigned gates{};unsigned reads{},writes{};bool qualified{true},throws{};AirDashSubmission answer{AirDashSubmission::Submitted};
    std::string blocked()const override{++gates;return qualified?"":"unqualified";}
    std::optional<AirDashState> current()override{++reads;return state;}
    AirDashSubmission dash(const AirDashState&s,float speed)override{++writes;check(super_jump_same(s.actor,state.actor)&&speed==20,"one dash binds full actor and speed");if(throws)throw std::runtime_error("uncertain");return answer;}
    void ground(){state.actor.airborne=state.actor.jumping=state.actor.falling=false;state.actor.velocity.z=0;}
    void air(){state.actor.airborne=true;state.actor.velocity.z=4;}
};
void controller(){
    Port p;AirDashController c(p);check(!c.request(0).ok,"default off");c.advance(0);check(p.reads==0&&p.gates==0,"off performs no monitoring");
    c.set_enabled(true);check(!c.request(0,false).ok&&p.reads==0,"UI ownership refuses before reads");
    check(c.request(1).ok&&p.writes==1&&c.awaiting_landing(),"one explicit airborne dash");check(!c.request(2).ok&&p.writes==1,"cooldown blocks autorepeat");
    c.set_enabled(false);c.set_enabled(true);check(!c.request(1000).ok&&p.writes==1,"toggle cannot reset airborne spend");
    p.ground();c.advance(1000);check(c.awaiting_landing(),"one ground observation cannot rearm");c.advance(1050);check(!c.awaiting_landing(),"two settled observations confirm landing");
    p.air();p.answer=AirDashSubmission::Unknown;check(!c.request(1100).ok&&p.writes==2&&c.last_submission()==AirDashSubmission::Unknown,"uncertain result explicitly retained");c.request(2100);check(p.writes==2,"uncertain dash not retried before landing");
    c.set_enabled(false);const auto reads=p.reads;c.advance(2200);check(p.reads==reads&&c.last_submission()==AirDashSubmission::Unknown,"off stops monitoring without erasing uncertainty");
    c.set_enabled(true);p.ground();c.advance(2200);c.advance(2250);p.air();p.answer=AirDashSubmission::NotSubmitted;check(!c.request(2300).ok&&p.writes==3&&c.last_submission()==AirDashSubmission::NotSubmitted,"known refusal spends only this intent");
    p.ground();c.advance(2400);c.advance(2450);p.air();p.throws=true;check(!c.request(3100).ok&&p.writes==4&&c.last_submission()==AirDashSubmission::Unknown,"post-entry exception remains uncertain");p.throws=false;
    p.ground();c.advance(3200);c.advance(3250);p.air();p.state.actor.actor={7,8};check(!c.request(4000).ok&&p.writes==4,"actor handoff requires a new landing");
    p.ground();c.advance(4050);c.advance(4100);p.air();p.state.actor.velocity.z=-26;check(!c.request(4200).ok&&p.writes==4,"extreme fall cannot be transformed into unlimited flight");
    p.state.actor.velocity.z=4;p.state.actor.frozen=true;check(!c.request(4300).ok&&p.writes==4,"frozen player cannot dash");p.state.actor.frozen=false;
    p.qualified=false;check(!c.request(4400).ok&&p.writes==4,"qualification loss blocks dispatch");
}
struct Native:NativePort {
    Entity actor{10,11};Vec3 velocity{7,8,-3},written{};float yaw{1.57079632679f};bool air{true},dead{},frozen{},seated{},setter_fault{};unsigned reads{},writes{},wrong_camera{};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t>args)override{
        ++reads;Slots out{};const std::vector<std::uint64_t>a(args);
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=20;
        else if(name=="GET_VEHICLE_PED_IS_USING"){if(seated)out[0]=30;}
        else if(name=="_IS_ENTITY_FROZEN")out[0]=frozen;
        else if(name=="IS_ENTITY_DEAD")out[0]=dead;
        else if(name=="IS_PED_RAGDOLL"||name=="IS_PED_JUMPING"||name=="IS_PED_FALLING"){}
        else if(name=="IS_ENTITY_IN_AIR")out[0]=air;
        else if(name=="GET_ENTITY_SPEED_VECTOR"){check(a.size()==3&&a[2]==0,"world velocity getter exact shape");std::memcpy(out.data(),&velocity,sizeof(velocity));}
        else if(name=="GET_FINAL_RENDERED_CAM_ROT"){check(a.size()==1&&a[0]==2,"rendered rotation order2");const Vec3 r{1,0,yaw};std::memcpy(out.data(),&r,sizeof(r));}
        else if(name.starts_with("GET_GAMEPLAY_CAM")){++wrong_camera;throw std::runtime_error("hidden camera");}
        else if(name=="SET_ENTITY_VELOCITY"){++writes;check(a.size()==4&&a[0]==actor.lo&&a[1]==actor.hi,"full entity velocity setter");written={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};if(setter_fault)throw std::runtime_error("uncertain setter");}
        else throw std::runtime_error("unexpected native");
        return out;
    }
};
void native(){
    Native n;AirDashQualification q{};NativeAirDashPort p(n,[&]{return q;});check(!p.current()&&n.reads==0,"no fresh proof means no reads");
    q={40,true,true,true};auto s=p.current();check(s&&std::abs(s->direction.x+1)<.001f&&std::abs(s->direction.y)<.001f&&s->direction.z==0,"final-rendered radians determine horizontal direction");
    n.velocity.z=5;check(p.dash(*s,20)==AirDashSubmission::Submitted&&std::abs(n.written.x+20)<.001f&&std::abs(n.written.y)<.001f&&n.written.z==5,"fresh vertical speed preserved and pitch injects no lift");
    const auto writes=n.writes;check(p.dash(*s,30)==AirDashSubmission::NotSubmitted&&n.writes==writes,"speed bounded before dispatch");
    q.process_token=41;check(p.dash(*s,20)==AirDashSubmission::NotSubmitted&&n.writes==writes,"stale process cannot dash");q.process_token=40;
    n.actor={90,91};check(p.dash(*s,20)==AirDashSubmission::NotSubmitted&&n.writes==writes,"actor handoff cannot dash");n.actor=s->actor.actor;
    n.air=false;check(p.dash(*s,20)==AirDashSubmission::NotSubmitted,"grounded player cannot dash");n.air=true;
    n.setter_fault=true;check(p.dash(*s,20)==AirDashSubmission::Unknown&&n.writes==writes+1,"setter fault never claims definite rejection");
    check(n.wrong_camera==0,"no hidden gameplay-camera reads");
}
}
int main(){try{controller();native();std::cout<<checks<<" air dash checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
