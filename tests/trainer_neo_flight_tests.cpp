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
void gesture_tests(){
    using E=FlightGesture::Event;
    FlightGesture g;Port p;
    auto step=[&](std::uint64_t now,bool held,bool allowed=true){return g.update(now,held,allowed,false,true,true,p.state);};
    check(step(10,true)==E::None&&step(90,false)==E::None,"wait for a second tap");
    check(step(376,false)==E::Dash&&step(390,false)==E::None,"a single tap dashes once");
    check(step(500,true)==E::None&&step(570,false)==E::None&&step(670,true)==E::Toggle,"double tap flies");
    check(step(710,false)==E::None&&step(990,false)==E::None,"the flight tap cannot also dash");
    check(step(1100,true)==E::None&&step(1300,true)==E::Rise&&step(11100,true)==E::Rise,"holding climbs beyond the old time limit");
    check(step(11101,false)==E::None&&step(11401,false)==E::None,"release never dashes");
    step(12000,true);step(12100,false);step(12150,false,false);
    check(step(12400,false)==E::None,"menu cancels pending tap");
    step(12500,true);step(12560,false);p.state.model++;
    check(step(12801,false)==E::None,"changed player cannot receive pending dash");
    p.state.airborne=p.state.falling=p.state.jumping=false;
    step(13000,true);step(13050,false);p.state.airborne=true;
    check(step(13400,false)==E::None,"normal takeoff never dashes on release");
    p.state.airborne=true;
    check(step(14100,true)==E::None&&step(14278,false)==E::None&&step(14436,true)==E::Toggle,"delayed second tap still takes over");
    FlightPose stable;
    for(int i=0;i<600;++i){
        stable.step(i<200?Vec3{0,18,0}:i<400?Vec3{18,0,0}:Vec3{},{1,0,0},.05f,1,true);
        check(std::abs(stable.angles.x)<=.381f&&std::abs(stable.angles.y)<=.096f,"relaxed pose bounds pitch and bank");
        if(i==199)check(stable.hand({},1).y<-.3f&&stable.angles.x<-.30f,"relaxed cruise leans with trailing hands");
    }
    check(stable.angles.x<-.08f&&stable.angles.x>-.13f&&std::abs(stable.angles.y)<.015f&&std::abs(stable.angles.z+1.570796f)<.01f,"hover settles with relaxed shoulders");
    check(stable.hand({},1).z<-.36f&&stable.hand({},-1).z<-.36f,"hands hang below the hips");
    for(int i=0;i<2500;++i){
        stable.observe_pitch(i<20?0.f:stable.angles.x);
        stable.step({0,18,0},{0,1,0},.05f,1,true);
        if(i>40)check(std::abs(stable.angles.x+.085f)<.001f,"motor conflict cannot alternate lean or restart it");
    }
    FlightPose pose;pose.angles.z=3.12f;
    pose.step({.1f,-18,0},{0,-1,0},.05f);
    check(std::abs(pose.angles.z)>3.f,"turn through pi uses shortest arc");
    for(int i=0;i<40;++i)pose.step({0,18,0},{0,1,0},.03f);
    check(pose.angles.x< -1.f&&std::abs(pose.angles.z)<.01f,"cruise leans forward and faces travel");
    check(pose.hand({},-1).x<0&&pose.hand({},1).x>0&&pose.hand({},1).y<0,"both arms trail on their own side");
    pose.step({18,0,0},{1,0,0},.05f);
    check(pose.angles.y>.01f&&pose.angles.z<0,"bank into a turn");
    for(int i=0;i<40;++i)pose.step({},{1,0,0},.03f);
    check(pose.angles.x<-.21f&&pose.angles.x>-.29f&&std::abs(pose.angles.y)<.075f&&pose.reach>.5f,"hover keeps shoulders forward and arms active");
    check(pose.hand({},1).y<-.24f&&pose.hand({},-1).y>.24f&&pose.hand({},1).z<-.22f&&std::abs(pose.hand({},1).y)<.34f,"hands follow the new facing in hover");
    for(int i=0;i<30;++i)pose.step({0,0,-2},{1,0,0},.03f,0.f);
    check(std::abs(pose.angles.x)<.01f&&pose.reach<.01f,"landing levels the body before handoff");
    NeoFlightController c(p);c.set_enabled(true);c.toggle(10);
    check(c.dash(20)&&!c.dash(60)&&c.dashes()==1,"in-flight dash is a single burst");
    std::uint64_t now=20;fly(c,now,300,{},p);const auto start=p.at;
    fly(c,now,900,{.07f,-.01f,false,false,false},p);
    check(start.y>24&&start.y==p.at.y&&start.x==p.at.x,"dash brakes immediately into drift-free hover with pad noise");
    check(c.gesture_toggle(1000)&&!c.flying(),"double tap exits from hover");
}
void hover_landing(){
    Port p;NeoFlightController c(p);c.set_enabled(true);check(c.toggle(10),"start hover");
    std::uint64_t now=20;fly(c,now,300,{},p);
    check(c.hovering(),"idle flight is a hover");
    const auto at=p.at;float peak=at.z,trough=at.z;
    for(int i=0;i<650;++i){
        p.owner=i%2==0;c.advance(now,true,{});now+=20;
        peak=std::max(peak,p.at.z);trough=std::min(trough,p.at.z);
        check(p.at.x==at.x&&p.at.y==at.y&&std::abs(p.at.z-at.z)<.13f,"hover has no accumulating drift");
    }
    check(peak-trough>.1f&&peak-trough<.13f,"bounded floating motion");
    p.owner=true;c.advance(now,true,{},true);
    const auto aim=p.at;
    for(int i=0;i<40;++i)c.advance(now+=30,true,{},true);
    check(!c.hovering()&&p.at.z==aim.z,"aiming overrides floating motion");
    check(NeoFlightController::brake_height(40)>NeoFlightController::brake_height(10),"faster falls brake earlier");
    c.stop("test");p.above=17.f;check(c.carry(now,{7,0,-18}),"start descending");
    const auto ground=p.at.z-p.above;
    float min_h=p.above;
    for(int i=0;i<200&&c.flying();++i){
        p.owner=true;p.above=p.at.z-ground;c.advance(now+=40,true,{});
        min_h=std::min(min_h,p.at.z-ground);
        if(p.above<3.f&&c.flying()){
            check(c.approach_weight()<.35f,"flare before landing");
            check(std::abs(p.drives.back().z)<4.3f,"brake near ground");
        }
    }
    check(!c.flying()&&p.gravity_writes.back()&&min_h>=NeoFlightController::land_height,"descent hands back without clipping");
    check(p.drives.back().x==0&&p.drives.back().z> -1.f,"handoff has no slide or drop impulse");
    p.above=2.9f;check(c.toggle(now+=10)&&c.dash(now+=10),"low dash");
    p.above=.9f;
    check(c.gesture_toggle(now+=10)&&!c.flying()&&p.gravity_writes.back(),"double tap releases flight at the ground");
    check(p.drives.back().x==0&&p.drives.back().y==0&&p.drives.back().z==0,"never push down through a newly streamed floor");
    FlightPose pose;pose.angles.z=3.1f;
    for(int i=0;i<100;++i){
        const auto prev=pose.angles;
        pose.step({i%2?.15f:-.15f,18,0},{0,1,0},.05f);
        check(std::abs(FlightPose::wrap(prev.z-pose.angles.z))<=.251f&&std::abs(prev.x-pose.angles.x)<.18f,"body angles stay bounded during a reversal");
    }
}
void blocked_visual(){
    struct Blocked:Port{
        Vec3 visual{};
        void orient(const SuperJumpState&,Vec3 v,Vec3,std::uint64_t,float,bool)override{visual=v;}
    } p;
    NeoFlightController c(p);c.set_enabled(true);p.above=31.f;
    check(c.toggle(10),"start blocked cruise");
    std::uint64_t now=20;fly(c,now,800,{1,0},p);
    p.follow=false;p.owner=true;
    bool bridged=false;
    for(int i=0;i<12;++i){
        c.advance(now+=40,true,{1,0});
        if(p.drives.back().y==0&&p.visual.y>1.5f){bridged=true;break;}
    }
    check(bridged,"blocked movement preserves visual cruise only");
    c.advance(now+=10,true,{});
    check(p.visual.y==0&&c.hovering(),"release immediately switches pose to hover");
}
void pose_cadence(){
    struct Trace:Port{
        unsigned movements{},aims{};
        void orient(const SuperJumpState&,Vec3,Vec3,std::uint64_t,float,bool aiming)override{
            if(aiming)++aims;else ++movements;
        }
    } trace;
    NeoFlightController c(trace);c.set_enabled(true);
    check(c.toggle(100),"start cadence test");trace.owner=true;
    c.advance(110,true,{1,0});c.advance(115,true,{1,0});
    check(trace.movements==2&&trace.places.size()==2,"every owner placement refreshes the pose");
    c.advance(120,true,{},true);
    check(trace.aims==1&&trace.places.size()==2,"aim refreshes pose without placement");
    trace.owner=false;c.advance(130,true,{},true);
    check(trace.aims==1,"no non-owner rotation while aiming");
    trace.owner=true;trace.state.model++;c.advance(135,true,{},true);
    check(trace.aims==1,"no aim pose on a changed character");
    struct Body:SuperJumpPort{
        SuperJumpState state{{1,2},3,4,{0,0,2},true,false,true};
        std::string blocked()const override{return {};}
        std::optional<SuperJumpState> current()override{return state;}
        SuperJumpSubmission boost(const SuperJumpState&,float)override{return SuperJumpSubmission::NotSubmitted;}
    } body;
    struct Native:NativePort{
        Slots angles{};std::uint64_t frame{1};unsigned unexpected{},hands{};
        bool available(std::string_view)const override{return true;}
        Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            if(name=="GET_FRAME_COUNT")return {frame};
            if(name=="SET_IK_TARGET"){++hands;return {};}
            if(name=="GET_ENTITY_COORDS")return {xy_slot({50,40,30}),fslot(30)};
            if(name=="GET_ENTITY_ROTATION")return angles;
            if(name=="SET_ENTITY_ROTATION"){angles[0]=args.begin()[2];angles[1]=args.begin()[3];return {};}
            ++unexpected;throw std::runtime_error("unexpected cadence call");
        }
    } native;
    NativeNeoFlightPort port(native,body,[](){return std::optional<Vec3>{{0,1,0}};},[](){return true;});
    port.set_mode(3);port.configure_pose(true,false);
    port.orient(body.state,{0,18,0},{},100,1,false);
    const auto original=native.angles;
    port.sample_before_place(body.state);native.angles[0]=xy_slot({1,0,0});
    port.orient(body.state,{0,18,0},{},105,1,false);
    check(port.rotations()==2&&port.pose_counts().reapplied==1&&native.angles[0]==original[0],"restore pitch without a second integration");
    native.angles[0]=xy_slot({1,0,0});port.sample_before_place(body.state);
    port.orient(body.state,{0,18,0},{},144,1,false);
    port.orient(body.state,{},{},150,1,true);
    const auto stats=port.pose_counts();
    check(stats.samples==2&&stats.between_resets==1&&stats.placement_resets==1,"classify reset timing separately");
    check(stats.max_gap_ms==39&&stats.aim_writes==1&&stats.write_misses==0,"measure cadence and aiming refreshes");
    const auto owner_pose=native.angles;
    native.angles[0]=xy_slot({1,0,0});port.refresh_pose(body.state,151);
    check(port.pose_counts().script_samples==0,"no unqualified script refresh");
    port.configure_pose(true,false,true);port.refresh_pose(body.state,152);
    check(native.angles==owner_pose&&port.pose_counts().script_repairs==1,"measured reset restores cached pose");
    native.angles[0]=xy_slot({1,0,0});port.refresh_pose(body.state,153);
    check(port.pose_counts().script_samples==1&&native.angles!=owner_pose,"same frame cannot repeat a repair");
    ++native.frame;native.angles=owner_pose;port.refresh_pose(body.state,164);
    check(port.pose_counts().script_samples==2&&port.pose_counts().script_repairs==1,"no rotation write if still aligned");
    ++native.frame;const auto original_body=body.state;body.state.frozen=true;port.refresh_pose(original_body,168);
    ++native.frame;body.state=original_body;++body.state.model;port.refresh_pose(original_body,170);
    ++native.frame;body.state=original_body;port.refresh_pose(original_body,700);
    check(port.pose_counts().script_samples==2,"no frozen, changed or stale actor repairs");
    // Exercise a sustained reset on each between-owner frame for over two minutes.
    for(std::uint64_t t=1000;t<125000;t+=50){
        port.orient(body.state,{0,18,0},{},t,1,false);
        native.angles[0]=xy_slot({1,0,0});++native.frame;port.refresh_pose(body.state,t+25);
    }
    check(port.pose_counts().script_repairs==2481&&native.unexpected==0,"script-only corrections stay bounded and never place, move or restart tasks");
    port.release_pose();++native.frame;port.refresh_pose(body.state,125010);
    check(port.pose_counts().script_repairs==2481,"no stale writes after release");
    NativeNeoFlightPort soft(native,body,[](){return std::optional<Vec3>{{0,1,0}};},[](){return true;});
    soft.set_mode(4);soft.configure_pose(true,true,true);
    soft.orient(body.state,{0,18,0},{},130000,1,false);
    const auto count=native.hands;
    ++native.frame;soft.refresh_pose(body.state,130055);soft.refresh_pose(body.state,130056);
    check(native.hands==count+2&&soft.rotations()==1,"only the hands follow between placements once per frame");
    soft.configure_pose(true,false,true);++native.frame;soft.refresh_pose(body.state,130110);
    check(native.hands==count+2,"a power gesture owns both hands");
    soft.configure_pose(true,true,true);++native.frame;soft.refresh_pose(body.state,130500);
    check(native.hands==count+2&&native.unexpected==0,"no stale IK after an owner gap");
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
void reticle_hover(){
    Port p;NeoFlightController c(p);c.set_enabled(true);c.toggle(100);
    std::uint64_t now=120;fly(c,now,1200,{1,0,false,false,true},p);
    const auto from=p.at;p.owner=true;const auto before=p.places.size();
    for(;now<1700;now+=25)c.advance(now,true,{1,0,false,false,true},true);
    check(c.flying()&&from.y==p.at.y&&p.drives.back().y==0,"flight brakes before a reticle query can drift off target");
    check(p.places.size()==before,"reticle aim yields coordinate placement before travel checks the frozen flag");
    c.stop("travel took over");const auto count=p.places.size();c.advance(now,true,{});
    check(p.places.size()==count&&p.gravity_writes.back(),"travel cannot be snapped back to the pre-teleport goal");
}
void floor_clearance(){
    Port p;NeoFlightController c(p);p.above=1.f;
    check(!c.carry(0,{0,0,-4})&&!c.flying()&&p.gravity_writes.empty(),"near-floor descent cannot acquire flight or takeoff thrust");
    p.above=6;check(c.carry(100,{0,0,-4}),"safe landing approach");
    c.advance(120,true,{});c.advance(370,true,{});p.above=1.8f;p.owner=true;c.advance(371,true,{});
    check(!c.flying()&&p.places.empty()&&p.gravity_writes.back(),"queued step crossing the floor margin is rejected even between throttled updates");
    p.above=6;check(c.carry(500,{0,0,-4}),"fresh descent");
    p.above=.2f;c.advance(501,true,{});
    check(!c.flying()&&p.places.empty()&&p.gravity_writes.back(),"sudden terrain rise hands back before placement");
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
void ballistic_release(){
    Port p;p.above=100.f;NeoFlightController c(p);c.set_enabled(true);
    check(c.carry(0,{4,0,20}),"start running jump");
    std::uint64_t now=10;fly(c,now,5400,{},p);
    const auto at=p.at;
    c.coast();check(c.coasting(),"long hold becomes ballistic on release");
    fly(c,now,6400,{},p);
    check(p.drives.back().z>9.8f&&p.drives.back().z<10.5f&&p.at.x>at.x+3.8f,"ascent loses speed naturally and keeps running momentum");
    fly(c,now,7440,{},p);
    check(c.coasting()&&std::abs(p.drives.back().z)<.4f&&std::abs(p.at.z-at.z-20.39f)<.5f,"20 m/s launch reaches physical apex");
    fly(c,now,8200,{},p);
    check(!c.flying()&&p.drives.back().z< -3.9f&&p.gravity_writes.back(),"hand off after downward motion begins");
    check(c.carry(now,{0,0,16}),"second jump");
    fly(c,now,9100,{},p);c.coast();
    check(c.dash(now)&&c.coasting(),"dash does not turn coast into flight");
    fly(c,now,9280,{},p);
    check(p.drives.back().z>13&&p.drives.back().y>25,"dash keeps upward momentum");
    check(c.gesture_toggle(now)&&c.flying()&&!c.carrying(),"flight can take over before apex");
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
    try{blocked_visual();pose_cadence();hover_landing();ballistic_release();gesture_tests();double_press();steering();owner_safety();body_state();reticle_hover();floor_clearance();takeoff_and_landing();carried();}
    catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
    std::cout<<checks<<" Neo flight checks passed\n";return 0;
}
