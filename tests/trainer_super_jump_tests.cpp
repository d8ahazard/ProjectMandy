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
    SuperJumpSubmission boost(const SuperJumpState& expected,float speed)override{++writes;check(super_jump_same(expected,state)&&speed==20.f,"one boost is bound to the current full actor and bounded speed");if(throws)throw std::runtime_error("uncertain setter");return result;}
    std::vector<std::pair<std::uint64_t,bool>> floats;bool float_sent{true};
    bool float_climb(Entity actor,bool on)override{floats.push_back({actor.lo,on});return float_sent;}
    void ground(){state.airborne=state.jumping=state.falling=false;state.velocity.z=0;}
    void jump(){state.airborne=state.jumping=true;state.falling=false;state.velocity.z=4;}
};
void arm(SuperJumpController& c,Port& p,std::uint64_t t){p.ground();c.advance(t);c.advance(t+20);}
void controller_tests(){
    Port p;SuperJumpController c(p);c.advance(0);check(!c.enabled()&&p.reads==0&&p.gates==0,"disabled controller performs zero monitoring");
    c.set_enabled(true);arm(c,p,0);c.set_enabled(true);p.state.jumping=true;c.advance(40);check(p.writes==0,"grounded anticipation is not a boost");p.jump();c.advance(60);check(p.writes==1&&c.last_submission()==SuperJumpSubmission::Submitted,"real grounded-to-rising jump submits once");
    p.state.velocity.z=20;for(auto t:{80,100,120,140})c.advance(t);check(p.writes==1&&c.last_takeoff().find("kept the boost")!=std::string::npos,"once the game carries the boost no further lift is sent");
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
    check(c.boosts()==4,"submitted and uncertain boosts are counted; a known refusal is not");
    Port g;SuperJumpController e(g);e.set_enabled(true);arm(e,g,0);g.state.jumping=true;g.state.velocity.z=0;e.advance(40);check(g.writes==0,"a jump flag without rising speed is still anticipation");
    g.state.velocity.z=4;e.advance(60);check(g.writes==1&&e.last_takeoff().find("requested")!=std::string::npos,"a rising jump boosts even while the in-air flag still reads false");
    e.advance(80);check(g.writes==2,"while the game keeps overwriting the jump, each update re-sends the lift");
    g.state.velocity.z=18;e.advance(100);check(g.writes==2&&e.last_takeoff().find("kept the boost")!=std::string::npos,"the lift stops as soon as the game carries it");
    Port h;SuperJumpController k(h);k.set_enabled(true);arm(k,h,0);h.jump();k.advance(40);
    for(std::uint64_t t=60;t<=580;t+=20)k.advance(t);check(h.writes>20&&!k.last_takeoff().empty()&&k.last_takeoff().find("Lift ended")==std::string::npos,"the lift is still re-sent past half a second, when the game often takes it");
    for(std::uint64_t t=600;t<=1100;t+=20)k.advance(t);
    check(h.writes>2&&h.writes<=52&&k.last_takeoff().find("after 1 s")!=std::string::npos,"an overwritten lift gives up after 1 s and reports its peak");
    const auto after=h.writes;for(std::uint64_t t=1120;t<=1200;t+=20)k.advance(t);check(h.writes==after,"a closed lift window sends nothing more");
    Port m;SuperJumpController l(m);l.set_enabled(true);arm(l,m,0);m.jump();l.advance(40);m.state.falling=true;m.state.velocity.z=-2;m.result=SuperJumpSubmission::NotSubmitted;l.advance(60);
    check(m.writes==2&&l.last_takeoff().find("refused")!=std::string::npos,"a refused lift ends the window without retrying");
    Port r;SuperJumpController rise(r);rise.set_enabled(true);rise.set_max_rise(1);arm(rise,r,0);r.jump();rise.advance(40,true,true);check(r.writes==1&&rise.rising(),"holding jump at a boosted takeoff starts hold-to-rise");
    r.state.velocity.z=20;for(std::uint64_t t=60;t<=200;t+=20)rise.advance(t,true,true);check(r.writes==9&&rise.rising(),"while jump is held the climb is re-sent every update even when the game already carries it");
    rise.advance(220,true,false);check(rise.rising()&&r.writes==10,"a brief input dropout does not end the climb");
    rise.advance(340,true,false);check(!rise.rising()&&r.writes==10&&rise.last_takeoff().find("released")!=std::string::npos,"letting go stops the climb and sends nothing more");
    for(std::uint64_t t=360;t<=420;t+=20)rise.advance(t,true,true);check(r.writes==10,"pressing jump again mid-air does not restart the climb");
    Port late;SuperJumpController lr(late);lr.set_enabled(true);lr.set_max_rise(1);arm(lr,late,0);late.jump();lr.advance(40,true,false);check(late.writes==1&&!lr.rising(),"a tap boosts without climbing");
    late.state.velocity.z=20;lr.advance(60,true,false);check(lr.last_takeoff().find("kept the boost")!=std::string::npos,"the accepted boost closes the lift window");
    lr.advance(80,true,true);check(lr.rising()&&late.writes==2,"a hold registered just after the boost still climbs");
    Port gone;SuperJumpController gr(gone);gr.set_enabled(true);gr.set_max_rise(1);arm(gr,gone,0);gone.jump();gr.advance(40,true,false);gone.ground();gr.advance(200,true,false);gr.advance(220,true,true);
    check(!gr.rising()&&gone.writes==1,"a hold that arrives after landing never relaunches a grounded player");
    Port slow;SuperJumpController sr(slow);sr.set_enabled(true);sr.set_max_rise(2);arm(sr,slow,0);slow.jump();sr.advance(40,true,false);for(std::uint64_t t=60;t<=1060;t+=20)sr.advance(t,true,false);sr.advance(1080,true,true);
    check(!sr.rising(),"a hold after the takeoff window does not start a climb");
    Port cap;SuperJumpController capped(cap);capped.set_enabled(true);capped.set_max_rise(.5f);arm(capped,cap,0);cap.jump();capped.advance(40,true,true);
    for(std::uint64_t t=60;t<=600;t+=20)capped.advance(t,true,true);check(!capped.rising()&&capped.last_takeoff().find("time limit")!=std::string::npos&&cap.writes<=27,"holding jump cannot climb past the time limit");
    Port off;SuperJumpController none(off);none.set_enabled(true);none.set_max_rise(0);arm(none,off,0);off.jump();none.advance(40,true,true);check(!none.rising(),"a zero limit turns hold-to-rise off");
    Port q;SuperJumpController d(q);d.set_enabled(true);arm(d,q,0);q.jump();q.state.jumping=false;d.advance(40);check(d.takeoffs()==1&&d.last_takeoff().find("jumping=no")!=std::string::npos,"a skipped takeoff records the flag that stopped it");
    d.advance(60);check(d.takeoffs()==1,"one takeoff is reported once, not every airborne sample");
    arm(d,q,100);q.jump();d.advance(140);check(d.takeoffs()==2&&d.last_takeoff().find("requested")!=std::string::npos,"a boosted takeoff is reported");
    q.ground();d.advance(200);check(d.last_takeoff().find("on landing")!=std::string::npos,"landing during the lift window ends it and reports the peak");
    q.jump();d.advance(220);check(d.takeoffs()==4&&d.last_takeoff().find("landing was confirmed")!=std::string::npos,"jumping again before two still ground checks is reported");
    c.set_speed(100);check(c.speed()==SuperJumpController::max_speed,"launch speed is clamped to the port bound");c.set_speed(20);
    using Floats=std::vector<std::pair<std::uint64_t,bool>>;
    Port f;SuperJumpController fl(f);fl.set_enabled(true);fl.set_max_rise(2);fl.set_float(true);arm(fl,f,0);f.jump();fl.advance(40,true,true);
    check(fl.rising()&&fl.floating()&&f.floats==Floats{{1,true}},"a held climb turns gravity off once for the launching actor");
    fl.advance(60,true,true);check(f.floats.size()==1,"gravity is not re-sent every climb update");
    for(std::uint64_t t=100;t<=560;t+=40)fl.advance(t,true,true);
    check(fl.rising()&&f.floats==Floats{{1,true},{1,true}},"a held climb restates gravity off after the game can have restored it");
    fl.advance(600,true,false);fl.advance(720,true,false);check(!fl.floating()&&f.floats==Floats{{1,true},{1,true},{1,false}},"letting go gives gravity back");
    Port fa;SuperJumpController fb(fa);fb.set_enabled(true);fb.set_max_rise(2);fb.set_float(true);arm(fb,fa,0);fa.jump();fb.advance(40,true,true);fa.state.actor={5,6};fb.advance(60,true,true);
    check(fa.floats==Floats{{1,true},{1,false}},"a character switch gives gravity back to the old body");
    Port fc;SuperJumpController fd(fc);fd.set_enabled(true);fd.set_max_rise(2);fd.set_float(true);arm(fd,fc,0);fc.jump();fd.advance(40,true,true);fd.set_float(false);
    check(!fd.floating()&&fd.rising()&&fc.floats==Floats{{1,true},{1,false}},"switching float off mid-climb gives gravity back and keeps climbing");
    Port fe;SuperJumpController ff(fe);ff.set_enabled(true);ff.set_max_rise(2);ff.set_float(true);arm(ff,fe,0);fe.jump();ff.advance(40,true,true);ff.set_enabled(false);
    check(fe.floats==Floats{{1,true},{1,false}},"disabling super jump gives gravity back");
    Port fg;fg.float_sent=false;SuperJumpController fh(fg);fh.set_enabled(true);fh.set_max_rise(2);fh.set_float(true);arm(fh,fg,0);fg.jump();fh.advance(40,true,true);fh.advance(60,true,false);
    check(!fh.floating()&&fg.floats.size()==1,"a gravity write that was never sent is not undone");
    Port blip;SuperJumpController bc(blip);bc.set_enabled(true);bc.set_max_rise(2);arm(bc,blip,0);blip.jump();bc.advance(40,true,true);
    for(std::uint64_t t=60;t<=300;t+=20)bc.advance(t,true,true);blip.ground();bc.advance(320,true,true);blip.jump();bc.advance(340,true,true);
    check(bc.rising(),"one still reading mid-climb is not a landing");
    blip.ground();for(std::uint64_t t=360;t<=480;t+=20)bc.advance(t,true,true);
    check(!bc.rising()&&bc.last_takeoff().find("on landing")!=std::string::npos,"a climb that stays still on the ground ends on landing");
    Port fi;SuperJumpController fj(fi);fj.set_enabled(true);fj.set_max_rise(2);arm(fj,fi,0);fi.jump();fj.advance(40,true,true);check(fi.floats.empty(),"float stays off unless chosen");
}
void landing_tests(){
    std::vector<bool> calls;LandingProtection guard([&](Entity,bool on){calls.push_back(on);return true;});
    SuperJumpState air{{1,2},3,4,{0,0,10}};air.airborne=air.jumping=true;auto ground=air;ground.airborne=ground.jumping=false;ground.velocity={};
    guard.begin(air,1000,false);check(guard.active()&&calls==std::vector<bool>{true},"a launch owns invincibility once");
    guard.begin(air,1100,false);check(calls.size()==1,"a dash during the same flight extends, not repeats, protection");
    guard.advance(air,1200,false);guard.advance(ground,1300,false);guard.advance(ground,1699,false);check(guard.active(),"protection holds until the player has been still for the settle time");
    auto bounced=ground;bounced.ragdoll=true;guard.advance(bounced,1700,false);guard.advance(ground,1800,false);guard.advance(ground,2199,false);check(guard.active(),"a landing ragdoll restarts the settle time");
    guard.advance(ground,2200,false);check(!guard.active()&&calls==std::vector<bool>{true,false},"landing releases what the launch set");
    calls.clear();guard.begin(air,3000,true);check(!guard.active()&&calls.empty(),"an already invincible player is never taken over or switched off");
    guard.begin(air,4000,false);guard.advance(ground,4100,true);guard.advance(ground,4600,true);check(!guard.active()&&calls==std::vector<bool>{true},"turning on trainer Invincible mid-flight keeps the player protected after landing");
    calls.clear();guard.begin(air,5000,false);auto other=air;other.actor={9,9};guard.advance(other,5100,false);check(!guard.active()&&calls==std::vector<bool>{true},"a new body is not written with the old body's release");
    calls.clear();guard.begin(air,6000,false);guard.advance(air,6000+LandingProtection::limit_ms,false);check(!guard.active()&&calls==std::vector<bool>{true,false},"protection cannot outlive its time limit");
    calls.clear();guard.begin(air,7000,false);guard.advance(std::nullopt,7100,false);check(guard.active(),"an unreadable state keeps protection instead of guessing");
    guard.advance(std::nullopt,7000+LandingProtection::limit_ms,false);check(!guard.active()&&calls==std::vector<bool>{true,false},"an unreadable state still ends at the time limit with a release");
    std::vector<bool> inv,steady;LandingProtection both([&](Entity,bool on){inv.push_back(on);return true;},[&](Entity,bool on){steady.push_back(on);return true;});
    both.begin(air,8000,true);check(both.active()&&inv.empty()&&steady==std::vector<bool>{true},"ragdoll is held off for the flight even when the trainer already makes the player invincible");
    both.advance(ground,8100,true);both.advance(ground,8500,true);check(!both.active()&&inv.empty()&&steady==std::vector<bool>{true,false},"landing restores ragdoll and leaves the trainer's invincibility alone");
    inv.clear();steady.clear();both.begin(air,9000,false);both.advance(ground,9100,false);both.advance(ground,9500,false);check(inv==std::vector<bool>{true,false}&&steady==std::vector<bool>{true,false},"an ordinary flight owns and returns both");
    Port rr;SuperJumpController held(rr);held.set_enabled(true);held.set_max_rise(2);arm(held,rr,0);rr.jump();held.advance(40,true,true);rr.ground();held.advance(60,true,true);held.advance(80,true,true);
    check(held.rising()&&rr.writes==3,"a grounded reading in the takeoff frames does not end the climb");
    held.advance(200,true,true);check(!held.rising()&&rr.writes==3&&held.last_takeoff().find("on landing")!=std::string::npos,"a real landing ends a held climb so Space cannot relaunch a grounded player");
    Port uu;SuperJumpController unsure(uu);unsure.set_enabled(true);unsure.set_max_rise(2);arm(unsure,uu,0);uu.jump();unsure.advance(40,true,true);uu.result=SuperJumpSubmission::Unknown;unsure.advance(60,true,true);unsure.advance(80,true,true);
    check(unsure.rising()&&uu.writes==3,"an isolated uncertain climb step is followed by the next one");
    unsure.advance(100,true,true);unsure.advance(120,true,true);check(!unsure.rising()&&uu.writes==4&&unsure.last_takeoff().find("unknown")!=std::string::npos,"consecutive uncertain climb steps stop the climb");
    Port ub;SuperJumpController blip(ub);blip.set_enabled(true);blip.set_max_rise(2);arm(blip,ub,0);ub.jump();blip.advance(40,true,true);
    for(std::uint64_t t=60;t<=400;t+=20){ub.result=t%60==0?SuperJumpSubmission::Unknown:SuperJumpSubmission::Submitted;blip.advance(t,true,true);}
    check(blip.rising(),"scattered uncertain steps do not end a held climb");
    LandingProtection refused([](Entity,bool){return false;});refused.begin(air,1,false);check(!refused.active(),"a refused setter is not owned");
}
struct Native:NativePort {
    Entity actor{7,8};std::uint64_t model{9};Vec3 velocity{2,3,4},written{};bool airborne{true},jumping{true},falling{},frozen{},dead{},vehicle{},ragdoll{},getter_fault{},setter_fault{},expect_nudge{};unsigned calls{},writes{},nudges{},tasks{},clears{},impulses{};Vec3 pushed{};float nudge_to{30.5f};std::vector<std::uint64_t> gravity;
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
        else if(name=="GET_ENTITY_COORDS"){const Vec3 at{10,20,30};std::memcpy(out.data(),&at,sizeof(at));}
        else if(name=="SET_ENTITY_COORDS_NO_OFFSET"){++nudges;check(a.size()==8&&a[0]==actor.lo&&std::abs(float_value(a[3])-nudge_to)<.001f&&a[4]==1,"takeoff lift raises the player in place by the expected step");}
        else if(name=="APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS"){++impulses;check(a.size()==9&&a[0]==actor.lo&&a[2]==1&&a[7]==1,"impulse uses the world-space mass-scaled type");pushed={float_value(a[3]),float_value(a[3]>>32),float_value(a[4])};}
        else if(name=="CLEAR_PED_TASKS_IMMEDIATELY"){++clears;check(a.size()==4&&a[0]==actor.lo&&a[2]==0&&a[3]==0,"task clear takes the full entity and two flags");}
        else if(name=="TASK_JUMP"){++tasks;check(a.size()==3&&a[0]==actor.lo&&a[2]==1,"jump task takes the full entity and its flag");}
        else if(name=="SET_PED_GRAVITY"){gravity.push_back(a.at(2));check(a.size()==3&&a[0]==actor.lo,"gravity takes the full entity and a flag");}
        else if(name=="SET_ENTITY_VELOCITY"){++writes;check(!expect_nudge||nudges==writes,"the lift precedes the velocity write");check(a.size()==4&&a[0]==actor.lo&&a[1]==actor.hi,"velocity setter full Entity16 plus packedXYZ");written={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};if(setter_fault)throw std::runtime_error("setter outcome uncertain");}
        else throw std::runtime_error("unexpected native");
        return out;
    }
    NativeCallState coords_state{NativeCallState::Returned},velocity_state{NativeCallState::Returned};
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        auto result=NativePort::checked_call(name,args);
        if(result.state==NativeCallState::Returned){if(name=="SET_ENTITY_COORDS_NO_OFFSET")result.state=coords_state;else if(name=="SET_ENTITY_VELOCITY")result.state=velocity_state;}
        return result;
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
    n.jumping=n.airborne=false;n.velocity={1,2,0};check(p.lift(*s,20)==SuperJumpSubmission::Submitted&&n.written.z==20&&n.written.x==1&&n.writes==old+1,"a follow-up lift needs neither the jump nor the in-air flag");
    n.falling=true;n.velocity.z=-1;check(p.lift(*s,20)==SuperJumpSubmission::NotSubmitted&&n.writes==old+1,"a descending fall is never lifted");
    check(p.lift(*s,100)==SuperJumpSubmission::NotSubmitted&&n.writes==old+1,"lift speed keeps the same bound");n.falling=false;n.jumping=n.airborne=true;n.velocity={5,6,4};
    n.setter_fault=true;check(p.boost(*s,12)==SuperJumpSubmission::Unknown&&n.writes==old+2,"post-entry setter exception is explicitly uncertain");
    n.setter_fault=false;Native lifted;lifted.velocity={1,2,0};SuperJumpQualification lq{11,true,true,true};NativeSuperJumpPort lp(lifted,[&]{return lq;},[]{return true;});const auto ls=lp.current();
    lifted.expect_nudge=true;check(ls&&lp.boost(*ls,20)==SuperJumpSubmission::Submitted&&lifted.nudges==1&&lifted.writes==1&&lifted.written.z==20&&!lp.lift_pending(),"on an owner tick an animated jump is lifted out of the animation, then boosted");
    bool owner=false;Native waiting;waiting.velocity={1,2,0};NativeSuperJumpPort wp(waiting,[&]{return lq;},[&]{return owner;});const auto ws=wp.current();
    check(ws&&wp.boost(*ws,20)==SuperJumpSubmission::Submitted&&waiting.nudges==0&&waiting.writes==1&&wp.lift_pending(),"off an owner tick the coordinate lift waits and only the speed is sent");
    waiting.jumping=waiting.airborne=false;check(wp.lift(*ws,20)==SuperJumpSubmission::Submitted&&waiting.nudges==0&&wp.lift_pending(),"the lift keeps waiting while no owner tick comes");
    owner=true;check(wp.lift(*ws,20)==SuperJumpSubmission::Submitted&&waiting.nudges==1&&!wp.lift_pending()&&wp.moves()==1&&wp.owner_ticks()==1,"the first owner tick sends the waiting lift once");
    check(wp.lift(*ws,20)==SuperJumpSubmission::Submitted&&waiting.nudges==1,"a sent lift is not repeated");
    Native high;high.velocity={1,2,0};NativeSuperJumpPort hp(high,[&]{return lq;},[]{return false;});hp.set_off_owner_moves(true);const auto hs=hp.current();high.expect_nudge=true;
    check(hs&&hp.boost(*hs,20)==SuperJumpSubmission::Submitted&&high.nudges==1&&!hp.lift_pending()&&hp.owner_ticks()==0,"high jump lifts at takeoff without waiting for an owner tick");
    Native climber;climber.airborne=true;NativeSuperJumpPort clp(climber,[&]{return lq;},[]{return true;});const auto cls=clp.current();
    climber.nudge_to=31.f;check(cls&&clp.climb(*cls,20,1000)==SuperJumpSubmission::Submitted&&climber.nudges==1,"an owner-tick climb step moves up by speed times a default step");
    climber.nudge_to=32.f;check(clp.climb(*cls,20,1100)==SuperJumpSubmission::Submitted&&climber.nudges==2,"the next step covers the time since the last move");
    climber.nudge_to=35.f;check(clp.climb(*cls,20,3000)==SuperJumpSubmission::Submitted&&climber.nudges==3,"a long gap moves at most a quarter second's distance");
    climber.coords_state=NativeCallState::Deferred;check(clp.climb(*cls,20,3050)==SuperJumpSubmission::Unknown&&climber.writes==3,"an abandoned move ends the step with no velocity stacked on it");
    Native running;running.velocity={3,4,0};SuperJumpQualification rq{11,true,true,false};NativeSuperJumpPort rp(running,[&]{return rq;});rp.set_forward(5);const auto rs=rp.current();
    check(rs&&rp.boost(*rs,20)==SuperJumpSubmission::Submitted&&std::abs(running.written.x-6)<.01f&&std::abs(running.written.y-8)<.01f&&running.written.z==20,"a running jump gains forward speed along its own direction");
    running.velocity={1.5f,2,0};check(rp.climb(*rs,20,0)==SuperJumpSubmission::Submitted&&std::abs(running.written.x-6)<.01f&&std::abs(running.written.y-8)<.01f&&running.written.z==20,"a held climb keeps the launch's run speed against air drag");
    running.velocity={9,12,0};check(rp.climb(*rs,20,0)==SuperJumpSubmission::Submitted&&std::abs(running.written.x-9)<.01f&&std::abs(running.written.y-12)<.01f,"a faster current run is kept rather than slowed to the launch speed");
    Native standing;standing.velocity={.2f,.1f,0};NativeSuperJumpPort sp(standing,[&]{return rq;});sp.set_forward(5);const auto ss=sp.current();
    check(ss&&sp.boost(*ss,20)==SuperJumpSubmission::Submitted&&std::abs(standing.written.x-.2f)<.01f&&std::abs(standing.written.y-.1f)<.01f,"a standing jump stays vertical");
    Native climbing;SuperJumpQualification cq{11,true,true,true};NativeSuperJumpPort cp(climbing,[&]{return cq;});const auto cs=cp.current();
    check(cs&&cp.climb(*cs,20,0)==SuperJumpSubmission::Submitted&&climbing.nudges==0&&climbing.writes==1&&climbing.written.z==20,"without owner ticks the climb writes velocity only");
    climbing.falling=true;climbing.velocity.z=-6;check(cp.climb(*cs,20,0)==SuperJumpSubmission::Submitted&&climbing.writes==2&&climbing.nudges==0,"the climb may push against a fall, unlike the takeoff lift");climbing.falling=false;
    check(cp.climb(*cs,100,0)==SuperJumpSubmission::NotSubmitted&&climbing.writes==2,"climb speed keeps the same bound");
    climbing.velocity_state=NativeCallState::Deferred;check(cp.climb(*cs,20,0)==SuperJumpSubmission::Unknown,"a deferred host call reads as unknown, not done");
    climbing.velocity_state=NativeCallState::NotSubmitted;check(cp.climb(*cs,20,0)==SuperJumpSubmission::NotSubmitted,"a host refusal reads as not submitted");climbing.velocity_state=NativeCallState::Returned;
    Native stalled;stalled.velocity={1,2,0};NativeSuperJumpPort stp(stalled,[&]{return lq;},[]{return true;});const auto sts=stp.current();stalled.coords_state=NativeCallState::Failed;
    check(sts&&stp.boost(*sts,20)==SuperJumpSubmission::Unknown&&stalled.nudges==1&&stalled.writes==0,"a takeoff lift the host abandoned gets no velocity write stacked on it");
    Native tasked;tasked.velocity={1,2,0};NativeSuperJumpPort tp(tasked,[&]{return lq;});tp.set_launch(NativeSuperJumpPort::Launch::Task);const auto ts=tp.current();
    check(ts&&tp.boost(*ts,20)==SuperJumpSubmission::Submitted&&tasked.tasks==1&&tasked.nudges==0&&tasked.writes==1,"the jump-task launch moves no coordinates");
    Native sped;sped.velocity={1,2,0};NativeSuperJumpPort spp(sped,[&]{return lq;});spp.set_launch(NativeSuperJumpPort::Launch::Speed);const auto sps=spp.current();
    check(sps&&spp.boost(*sps,20)==SuperJumpSubmission::Submitted&&sped.tasks==0&&sped.nudges==0&&sped.writes==1,"the speed-only launch sends the boost alone");
    Native cleared;cleared.velocity={1,2,0};NativeSuperJumpPort cpp(cleared,[&]{return lq;});cpp.set_launch(NativeSuperJumpPort::Launch::Clear);const auto ccs=cpp.current();
    check(ccs&&cpp.boost(*ccs,20)==SuperJumpSubmission::Submitted&&cleared.clears==1&&cleared.nudges==0&&cleared.writes==1,"the clear launch ends the jump task, then sends the boost, with no coordinate write");
    Native pushedn;pushedn.velocity={1,2,3};NativeSuperJumpPort ipp(pushedn,[&]{return lq;});ipp.set_launch(NativeSuperJumpPort::Launch::Impulse);const auto ips=ipp.current();
    check(ips&&ipp.boost(*ips,20)==SuperJumpSubmission::Submitted&&pushedn.impulses==1&&pushedn.writes==0&&pushedn.nudges==0&&std::abs(pushedn.pushed.z-17)<.01f,"the impulse launch adds only the missing upward speed and writes no velocity or coordinates");
    check(spp.float_climb(sps->actor,true)&&spp.float_climb(sps->actor,false)&&sped.gravity==std::vector<std::uint64_t>{0,1},"floating turns ped gravity off, then back on");
    q.host_ready=false;const auto before=n.calls;check(!p.current()&&n.calls==before,"blocked host suspends all native reads");
}
}
int main(){try{controller_tests();landing_tests();native_tests();std::cout<<checks<<" super jump checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
