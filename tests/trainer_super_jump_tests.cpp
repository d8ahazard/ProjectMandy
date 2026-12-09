#include "../src/trainer/super_jump.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
struct Port:SuperJumpPort {
    SuperJumpState state{{1,2},3,4,{2,3,0}};unsigned reads{},writes{};mutable unsigned gates{};bool available{true},throws{};SuperJumpSubmission result{SuperJumpSubmission::Submitted};
    std::string blocked()const override{++gates;return available?"":"unqualified";}
    std::optional<SuperJumpState> current()override{++reads;return state;}
    SuperJumpSubmission boost(const SuperJumpState& expected,float speed)override{++writes;check(super_jump_same(expected,state)&&speed==12.f,"one boost is bound to the current full actor and bounded speed");if(throws)throw std::runtime_error("uncertain setter");return result;}
    void ground(){state.airborne=state.jumping=state.falling=false;state.velocity.z=0;}
    void jump(){state.airborne=state.jumping=true;state.falling=false;state.velocity.z=4;}
};
void arm(SuperJumpController& c,Port& p,std::uint64_t t){p.ground();c.advance(t);c.advance(t+20);}
void controller_tests(){
    Port p;SuperJumpController c(p);c.advance(0);check(!c.enabled()&&p.reads==0&&p.gates==0,"disabled controller performs zero monitoring");
    c.set_enabled(true);arm(c,p,0);c.set_enabled(true);p.state.jumping=true;c.advance(40);check(p.writes==0,"grounded anticipation is not a boost");p.jump();c.advance(60);check(p.writes==1&&c.last_submission()==SuperJumpSubmission::Submitted,"real grounded-to-rising jump submits once");
    for(auto t:{80,100,120,140})c.advance(t);check(p.writes==1,"held jump cannot produce repeated thrust");
    arm(c,p,200);p.jump();c.advance(240);check(p.writes==2,"a fresh settled landing permits the next normal jump");
    c.set_enabled(false);const auto reads=p.reads;c.advance(260);check(p.reads==reads&&c.last_submission()==SuperJumpSubmission::Submitted,"disable stops monitoring and preserves last outcome");
    c.set_enabled(true);p.jump();c.advance(300);c.advance(320);check(p.writes==2,"enabling while airborne cannot boost");
    arm(c,p,400);p.state.airborne=true;p.state.jumping=false;c.advance(440);p.state.jumping=true;p.state.velocity.z=4;c.advance(460);check(p.writes==2,"ledge departure cannot turn into a late airborne boost");
    arm(c,p,500);p.jump();p.state.actor={5,6};c.advance(540);check(p.writes==2,"actor handoff never uses prior actor readiness");
    arm(c,p,600);p.jump();c.advance(640,false);const auto paused=p.reads;c.advance(660,false);check(p.reads==paused&&p.writes==2,"menu/input ownership suspends monitoring without writes");c.advance(680);check(p.writes==2,"closing menu midair requires another landing");
    arm(c,p,700);p.jump();c.advance(1100);check(p.writes==2,"long observation gap cannot reuse stale grounded state");
    arm(c,p,1200);p.jump();p.state.falling=true;c.advance(1240);check(p.writes==2,"falling state vetoes a boost despite jump flag");
    arm(c,p,1300);p.jump();p.state.velocity.z=-1;c.advance(1340);check(p.writes==2,"descending state is not a rising jump");
    for(unsigned kind=0;kind<4;++kind){arm(c,p,1400+kind*100);p.jump();p.state.frozen=kind==0;p.state.dead=kind==1;p.state.vehicle=kind==2;p.state.ragdoll=kind==3;c.advance(1440+kind*100);check(p.writes==2,"frozen dead seated and ragdoll actors cannot boost");p.state.frozen=p.state.dead=p.state.vehicle=p.state.ragdoll=false;}
    arm(c,p,1900);p.jump();p.result=SuperJumpSubmission::Unknown;c.advance(1940);c.advance(1960);check(p.writes==3&&c.last_submission()==SuperJumpSubmission::Unknown,"unknown setter is never retried within the jump");c.set_enabled(false);check(c.last_submission()==SuperJumpSubmission::Unknown,"unknown outcome survives disabling");
    c.set_enabled(true);arm(c,p,2000);p.jump();p.result=SuperJumpSubmission::NotSubmitted;c.advance(2040);c.advance(2060);check(p.writes==4&&c.last_submission()==SuperJumpSubmission::NotSubmitted,"known refusal spends the jump transition without retry");
    arm(c,p,2100);p.jump();p.throws=true;c.advance(2140);c.advance(2160);check(p.writes==5&&c.last_submission()==SuperJumpSubmission::Unknown,"throwing custom port remains one uncertain attempt");p.throws=false;
    arm(c,p,2200);p.jump();p.state.velocity.z=std::numeric_limits<float>::quiet_NaN();c.advance(2240);check(p.writes==5,"nonfinite velocity is refused");
    p.ground();c.advance(2300);const auto first=p.reads;c.advance(2310);check(p.reads==first,"polling is paced rather than per callback");
}
struct Native:NativePort {
    Entity actor{7,8};std::uint64_t model{9};Vec3 velocity{2,3,4},written{};bool airborne{true},jumping{true},falling{},frozen{},dead{},vehicle{},ragdoll{},getter_fault{},setter_fault{};unsigned calls{},writes{};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        ++calls;Slots out{};const std::vector<std::uint64_t>a(args);
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL"){if(getter_fault)throw std::runtime_error("getter fault");out[0]=model;}
        else if(name=="GET_VEHICLE_PED_IS_USING"){check(a.size()==3&&a[2]==0,"vehicle query shape preserved");if(vehicle)out[0]=77;}
        else if(name=="IS_ENTITY_IN_AIR")out[0]=airborne;
        else if(name=="IS_PED_JUMPING")out[0]=jumping;
        else if(name=="IS_PED_FALLING")out[0]=falling;
        else if(name=="_IS_ENTITY_FROZEN")out[0]=frozen;
        else if(name=="IS_ENTITY_DEAD")out[0]=dead;
        else if(name=="IS_PED_RAGDOLL")out[0]=ragdoll;
        else if(name=="GET_ENTITY_SPEED_VECTOR"){check(a.size()==3&&a[2]==0,"velocity getter requests world axes, not actor-local axes");std::memcpy(out.data(),&velocity,sizeof(velocity));}
        else if(name=="SET_ENTITY_VELOCITY"){++writes;check(a.size()==4&&a[0]==actor.lo&&a[1]==actor.hi,"velocity setter full Entity16 plus packedXYZ");written={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};if(setter_fault)throw std::runtime_error("setter outcome uncertain");}
        else throw std::runtime_error("unexpected native");
        return out;
    }
};
void native_tests(){
    Native n;SuperJumpQualification q{};NativeSuperJumpPort p(n,[&]{return q;});check(!p.current()&&n.calls==0,"missing qualification cannot monitor or mutate");
    q={11,true,true};auto s=p.current();check(s&&s->process==11&&s->airborne&&s->jumping,"exact current actor state is observed");
    n.velocity={5,6,4};check(p.boost(*s,12)==SuperJumpSubmission::Submitted&&n.written.x==5&&n.written.y==6&&n.written.z==12,"boost preserves fresh horizontal velocity and changes only boundedZ");
    const auto old=n.writes;check(p.boost(*s,100)==SuperJumpSubmission::NotSubmitted&&n.writes==old,"vertical speed bound checked before native reads/writes");
    q.process_token=12;check(p.boost(*s,12)==SuperJumpSubmission::NotSubmitted&&n.writes==old,"process handoff cannot use old snapshot");q.process_token=11;
    n.actor={99,100};check(p.boost(*s,12)==SuperJumpSubmission::NotSubmitted&&n.writes==old,"actor handoff cannot use old snapshot");n.actor=s->actor;
    n.falling=true;check(p.boost(*s,12)==SuperJumpSubmission::NotSubmitted&&n.writes==old,"late falling state prevents dispatch");n.falling=false;
    n.getter_fault=true;check(p.boost(*s,12)==SuperJumpSubmission::NotSubmitted&&n.writes==old,"getter failure is definitely unsubmitted");n.getter_fault=false;
    n.setter_fault=true;check(p.boost(*s,12)==SuperJumpSubmission::Unknown&&n.writes==old+1,"post-entry setter exception is explicitly uncertain");
    q.host_ready=false;const auto before=n.calls;check(!p.current()&&n.calls==before,"blocked host suspends all native reads");
}
}
int main(){try{controller_tests();native_tests();std::cout<<checks<<" super jump checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
