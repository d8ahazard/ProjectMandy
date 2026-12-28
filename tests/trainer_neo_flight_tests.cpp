#include "../src/trainer/neo_flight.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool yes,const char*why){++checks;if(!yes)throw std::runtime_error(why);}
struct Port:NeoFlightPort {
    SuperJumpState state{{1,2},3,4,{0,0,2},true,false,true};
    std::optional<Vec3> forward{Vec3{0,1,0}};Vec3 at{10,20,30};float above{20};bool owner{},follow{true},throws{};
    std::vector<bool> gravity_writes;std::vector<Vec3> drives,places;
    SuperJumpSubmission answer{SuperJumpSubmission::Submitted},gravity_answer{SuperJumpSubmission::Submitted},place_answer{SuperJumpSubmission::Submitted};
    std::optional<SuperJumpState> current()override{if(throws)throw std::runtime_error("read");return state;}
    std::optional<Vec3> camera_forward()override{return forward;}
    std::optional<Vec3> position(Entity)override{return at;}
    std::optional<float> height(Entity)override{return above;}
    SuperJumpSubmission gravity(Entity actor,bool on)override{check(actor.lo==1&&actor.hi==2,"gravity binds the flying actor");gravity_writes.push_back(on);return gravity_answer;}
    SuperJumpSubmission drive(const SuperJumpState& s,Vec3 v)override{check(super_jump_same(s,state),"drive binds the flying actor");drives.push_back(v);return answer;}
    bool owner_tick()override{return owner;}
    unsigned holds{},poses{};
    void hold_locomotion()override{++holds;}
    void pose(Entity actor)override{check(actor.lo==1&&actor.hi==2,"pose binds the flying actor");++poses;}
    SuperJumpSubmission place(Entity actor,Vec3 to)override{check(actor.lo==1&&actor.hi==2,"placement binds the flying actor");places.push_back(to);if(follow&&place_answer==SuperJumpSubmission::Submitted)at=to;return place_answer;}
};
void fly(NeoFlightController& c,std::uint64_t& t,std::uint64_t until,NeoFlightInput input,Port& p,bool owner_every_other=true){
    for(;t<=until;t+=10){p.owner=owner_every_other&&(t/10)%2==1;c.advance(t,true,input);}p.owner=false;
}
void double_press(){
    Port p;NeoFlightController c(p);
    check(!c.press(0,true)&&!c.press(100,true)&&!c.flying(),"off ignores presses");
    c.set_enabled(true);
    check(!c.press(1000,true)&&!c.flying(),"one press does not fly");
    check(!c.press(1500,true)&&!c.flying(),"presses further apart than the window do not fly");
    check(c.press(1700,true)&&c.flying()&&c.starts()==1,"a quick double press in the air starts flight");
    check(p.gravity_writes.size()==1&&!p.gravity_writes[0],"flight turns gravity off once");
    check(!c.press(1800,true),"a third press starts a new pair");
    check(c.press(1900,true)&&!c.flying(),"a second double press ends flight");
    check(p.gravity_writes.size()==2&&p.gravity_writes[1],"ending flight restores gravity");
    check(!c.press(3000,false)&&!c.press(3100,false)&&!c.flying(),"a double press on the ground does not fly");
    check(c.press(0,true)==false&&c.press(50,true)&&c.flying(),"a first press at clock zero still counts");
}
void steering(){
    Port p;NeoFlightController c(p);c.set_enabled(true);c.set_speed(20);
    c.press(0,true);c.press(100,true);check(c.flying(),"flying");std::uint64_t t=110;
    fly(c,t,3000,{1,0,false,false,false},p);
    const auto last=p.drives.back();check(last.y>19&&last.y<=20.01f&&std::abs(last.x)<.01f,"forward velocity follows the camera at the set speed");
    check(!p.places.empty()&&c.placements()==p.places.size(),"owner callbacks place the player");
    check(p.at.y>20+40&&p.at.y<20+62,"placements carry the player forward about the steered distance");
    p.forward=Vec3{0,.3f,.95f};fly(c,t,6000,{1,0,false,false,false},p);check(p.drives.back().z>15&&p.at.z>60,"looking well up flies up");
    p.forward=Vec3{0,.95f,-.3f};const float before=p.at.z;fly(c,t,7000,{1,0,false,false,false},p);
    check(std::abs(p.drives.back().z)<.5f&&p.drives.back().y>19&&p.at.z>before-2,"the chase camera's slight downward tilt flies level");
    p.forward=Vec3{0,1,0};fly(c,t,9000,{0,1,false,false,false},p);check(p.drives.back().x>13&&std::abs(p.drives.back().y)<.5f,"stick right strafes right of the camera");
    fly(c,t,12000,{},p);const auto hover=p.at;fly(c,t,13000,{},p);
    check(std::hypot(p.at.x-hover.x,p.at.y-hover.y,p.at.z-hover.z)<.2f,"no input hovers in place");
    fly(c,t,16000,{0,0,true,false,false},p);check(p.drives.back().z>7.9f,"holding jump rises");
    fly(c,t,19000,{1,0,false,false,true},p);check(p.drives.back().y>49,"sprint boosts");
}
void owner_safety(){
    Port p;NeoFlightController c(p);c.set_enabled(true);
    c.press(0,true);c.press(100,true);std::uint64_t t=110;
    fly(c,t,2000,{1,0,false,false,false},p,false);check(p.places.empty(),"no position write outside owner callbacks");
    check(!p.drives.empty(),"velocity is still written between owner callbacks");
    p.follow=false;fly(c,t,4000,{1,0,false,false,false},p);
    check(c.flying(),"a blocked player keeps flying");
    check(c.note().find("blocked")!=std::string::npos,"the flight report counts blocked steps");
    const auto& g=p.places.back();check(std::hypot(g.x-p.at.x,g.y-p.at.y,g.z-p.at.z)<=NeoFlightController::max_lag+1,"the goal never runs far ahead of a blocked player");
    p.follow=true;p.place_answer=SuperJumpSubmission::Unknown;p.owner=true;c.advance(t+=10,true,{});
    check(!c.flying()&&p.gravity_writes.back(),"an uncertain placement stops flight and restores gravity");
    p.place_answer=SuperJumpSubmission::NotSubmitted;c.press(t+=1000,true);c.press(t+=50,true);p.owner=true;c.advance(t+=10,true,{});
    check(c.flying(),"a refused placement is not fatal");
}
void body_state(){
    Port p;NeoFlightController c(p);c.set_enabled(true);
    c.press(0,true);c.press(100,true);check(c.flying()&&p.poses==1,"takeoff sets the flight pose once");
    std::uint64_t t=110;fly(c,t,2110,{1,0,false,false,false},p);
    check(p.holds>=200&&p.poses==1,"the game's own locomotion is held on every callback while flying");
    const auto offs=std::count(p.gravity_writes.begin(),p.gravity_writes.end(),false);check(offs>=4&&offs<=6,"gravity stays off by restating it twice a second");
    p.state.ragdoll=true;c.advance(t+=30,true,{});check(!c.flying()&&p.gravity_writes.back(),"a knocked-down player ends flight at once and gets gravity back");
    const auto holds=p.holds;c.advance(t+=30,true,{});check(p.holds==holds,"locomotion is released once flight ends");
    p.state.ragdoll=false;c.press(t+=1000,true);c.press(t+=50,true);p.gravity_answer=SuperJumpSubmission::Unknown;fly(c,t,t+600,{},p);
    check(!c.flying(),"an uncertain gravity restatement ends flight");
}
void takeoff_and_landing(){
    Port p;p.above=.3f;NeoFlightController c(p);c.set_enabled(true);
    c.press(0,false);check(c.press(100,true)&&c.flying(),"a double press at jump height flies");
    std::uint64_t t=110;fly(c,t,300,{},p);check(p.drives.back().z>11,"takeoff thrusts upward without input");
    fly(c,t,500,{0,0,false,true,false},p);check(c.flying(),"no landing before clearing the ground");
    p.above=3;fly(c,t,1500,{},p);p.above=1;fly(c,t,2500,{0,0,false,true,false},p);check(!c.flying()&&p.gravity_writes.back(),"after clearing the ground, sinking near it lands");
    p.above=.3f;c.press(t+=1000,true);c.press(t+=50,true);check(c.flying(),"fly again");
    fly(c,t,t+3000,{},p,false);check(!c.flying()&&c.message().find("could not leave")!=std::string::npos,"a flight that never clears the ground ends");
    p.above=20;c.press(t+=1000,true);c.press(t+=50,true);p.state.actor={9,9};c.advance(t+=30,true,{});check(!c.flying()&&p.gravity_writes.back(),"a changed player ends flight");
    p.state.actor={1,2};c.press(t+=1000,true);c.press(t+=50,true);p.state.frozen=true;const auto held=p.places.size();fly(c,t,t+6000,{},p);
    check(c.flying()&&p.places.size()>held,"a frozen player (pause) keeps flight and position");
    p.state.frozen=false;p.state.velocity.z=200;fly(c,t,t+1500,{},p);check(c.flying(),"a briefly unreadable player keeps flight");
    fly(c,t,t+1000,{},p);check(!c.flying()&&p.gravity_writes.back(),"a player unavailable for two seconds ends flight");
    p.state.velocity.z=2;c.press(t+=1000,true);c.press(t+=50,true);p.state.dead=true;c.advance(t+=30,true,{});check(!c.flying(),"death ends flight at once");
    p.state.dead=false;check(c.toggle(t+=100)&&c.flying(),"toggle starts flight without a double press");
    check(c.toggle(t+=100)&&!c.flying(),"toggle ends flight");
    c.press(t+=1000,true);c.press(t+=50,true);p.answer=SuperJumpSubmission::Unknown;c.advance(t+=30,true,{});check(!c.flying(),"an uncertain velocity write stops");
    p.answer=SuperJumpSubmission::Submitted;c.press(t+=1000,true);c.press(t+=50,true);p.throws=true;c.advance(t+=30,true,{});check(!c.flying()&&p.gravity_writes.back(),"a failed read restores gravity");
    p.throws=false;p.gravity_answer=SuperJumpSubmission::NotSubmitted;c.press(t+=1000,true);check(!c.press(t+=50,true)&&!c.flying(),"refused gravity write does not fly");
    p.gravity_answer=SuperJumpSubmission::Submitted;c.press(t+=1000,true);c.press(t+=50,true);c.set_enabled(false);check(!c.flying()&&p.gravity_writes.back(),"turning flight off lands");
}
void carried(){
    Port p;NeoFlightController c(p);
    check(c.carry(0,{3,0,20})&&c.carrying()&&c.flying(),"a carry starts the mover even with flight switched off");
    std::uint64_t t=10;fly(c,t,1500,{0,-1,false,true,false},p);
    check(p.drives.back().z>19&&p.drives.back().x>2.9f&&std::abs(p.drives.back().y)<.1f,"a carry holds its own velocity and ignores the stick");
    check(p.at.z>30+20&&!p.places.empty(),"owner placements carry the player up");
    check(!c.carry(t,{0,0,-4})||c.carrying(),"a carry can be retargeted");
    c.end_carry("jump released");check(!c.flying()&&p.gravity_writes.back()&&c.note().find("jump released")!=std::string::npos,"ending a carry lands the player with gravity back");
    c.set_enabled(true);c.press(t+=1000,true);c.press(t+=50,true);check(c.flying()&&!c.carrying()&&!c.carry(t,{0,0,20}),"a carry never takes over the player's own flight");
    c.press(t+=1000,true);c.press(t+=50,true);check(!c.flying(),"flight ends");
    check(c.carry(t+=100,{0,0,20}),"carry again");c.press(t+=1000,true);check(c.press(t+=50,true)&&c.flying()&&!c.carrying(),"a double press during a carry takes over as normal flight");
    c.press(t+=1000,true);c.press(t+=50,true);
    p.above=6;check(c.carry(t+=100,{0,0,-4})&&c.carrying(),"a landing carry starts above the ground");
    fly(c,t,t+800,{},p);check(c.carrying()&&p.drives.back().z<-2,"the landing carry descends at walking pace");
    p.above=1;fly(c,t,t+100,{},p);check(!c.flying()&&p.gravity_writes.back(),"the landing carry hands back near the ground");
    c.set_enabled(false);check(c.carry(t+=100,{0,0,20}),"carry while off");c.set_enabled(true);c.set_enabled(false);check(c.carrying(),"switching flight off does not drop a carry");
}
}
int main(){
    try{double_press();steering();owner_safety();body_state();takeoff_and_landing();carried();}
    catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
    std::cout<<checks<<" Neo flight checks passed\n";return 0;
}
