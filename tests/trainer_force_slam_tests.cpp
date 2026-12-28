#include "../src/trainer/force_slam.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
namespace {
using namespace mandy;unsigned checks{};
void check(bool pass,const char* why){++checks;if(!pass)throw std::runtime_error(why);}
struct Port:ForceBlastPort {
    SandboxSubject actor{{1,2},3,4,{0,0,0},false,false,false};SandboxView camera{{0,-2,1},{0,0,0},60};
    std::map<std::uint64_t,SandboxSubject> entities;std::array<std::vector<Entity>,3> refs;
    std::optional<SandboxSubject> priority;
    bool ready=true,refuse=false,throw_submit=false;PhysicsPreparationState preparation{PhysicsPreparationState::Ready};
    SandboxSubmission up{SandboxSubmission::Submitted},down{SandboxSubmission::Submitted};
    unsigned samples{},preparations{},inspections{},permission_calls{},writes{};std::uint64_t work{},inspect_cost{};
    std::vector<std::pair<Entity,Vec3>> requests;std::function<void()> on_permission;
    std::string blocked()const override{return ready?"":"unqualified";}
    std::optional<SandboxSubject> current()override{return actor;}
    std::optional<SandboxView> view()override{return camera;}
    std::optional<SandboxSubject> priority_target()override{return priority;}
    ForceBlastSample sample(unsigned kind,unsigned capacity)override{++samples;check(capacity==force_blast_sample_capacities[kind],"bounded original sample capacities retained");return {refs[kind],refs[kind].size(),true,false,{}};}
    ForceBlastPosition coarse_position(Entity e)override{const auto found=entities.find(e.lo);return {true,found==entities.end()?std::nullopt:std::optional<Vec3>{found->second.position}};}
    std::optional<SandboxSubject> inspect(Entity e)override{++inspections;work+=inspect_cost;const auto found=entities.find(e.lo);return found==entities.end()?std::nullopt:std::optional<SandboxSubject>{found->second};}
    bool permitted(const SandboxSubject&)override{++permission_calls;if(on_permission)on_permission();return !refuse;}
    PhysicsPreparationResult prepare(const SandboxSubject&,std::uint64_t,std::uint64_t)override{++preparations;return {preparation,"Synthetic preparation"};}
    SandboxSubmission submit(const SandboxSubject& s,Vec3 velocity)override{++writes;requests.push_back({s.entity,velocity});if(throw_submit)throw std::runtime_error("uncertain synthetic request");return velocity.z>0?up:down;}
    void add(std::uint64_t key,Vec3 point,unsigned kind=0){Entity e{key,key+100};entities[key]={e,key+200,4,point,false,false,kind==1};refs[kind].push_back(e);}
};
void drain_discovery(ForceSlamController& c,std::uint64_t now=1){for(unsigned i=0;i<16&&c.active();++i)c.advance(now+i);}
void sphere_and_collection(){
    Port p;p.add(10,{0,5,0});p.add(11,{0,-5,0},1);p.add(12,{-5,0,0},2);p.add(13,{0,0,10});p.add(14,{0,36,0});p.add(15,{0,1,0});
    ForceSlamController c(p,[&]{return p.work;});check(c.begin(0).ok&&p.preparations==0,"begin/discovery does not knock bodies down");c.advance(1);
    check(c.result().eligible==3&&p.writes==3&&p.preparations==3,"first three bodies prepare and lift immediately without waiting for whole area");
    c.advance(2);check(c.result().eligible==4&&p.writes==4&&p.preparations==4,"remaining sphere targets lift as they are admitted, excluding too near/far");
    for(const auto& request:p.requests)check(request.second.z==11,"initial requests are upward only");
    c.cancel();const auto writes=p.writes;c.advance(5000);check(p.writes==writes&&c.result().cancelled,"cancel makes no compensating physics writes");
}
void pending_preparation(){
    Port p;for(unsigned i=0;i<9;++i)p.add(i+10,{0,5+float(i),0});p.preparation=PhysicsPreparationState::Pending;
    ForceSlamController c(p,[&]{return p.work;});c.begin(0);c.advance(1);
    check(p.preparations==3&&p.writes==0&&c.result().eligible==3,"discovery cannot prepare unseen bodies or write before readiness");
    p.preparation=PhysicsPreparationState::Ready;c.advance(2);
    check(p.writes==3&&c.result().lift_requested==3,"pending bodies lift on first ready poll before remaining area scanning");
    Port timeout;timeout.add(10,{0,5,0});timeout.preparation=PhysicsPreparationState::Pending;ForceSlamController t(timeout);t.begin(0);t.advance(1);const auto calls=timeout.preparations;t.advance(1001);
    check(timeout.writes==0&&timeout.preparations==calls&&!t.active(),"timed out prep cannot be resubmitted");
}
void observed_cycle(){
    Port p;p.add(10,{0,5,0});p.add(11,{0,6,0},1);ForceSlamController c(p);c.begin(0);c.advance(1);
    check(c.result().lift_requested==2&&c.result().lift_observed==0,"accepted lifts are not observed movement");
    p.entities[10].position.z=.5f;p.entities[11].position.z=.5f;c.advance(100);check(p.writes==2&&c.result().lift_observed==2,"rise observed before due downward phase");c.advance(1101);
    check(!c.active()&&c.result().slam_requested==2&&c.result().complete,"one downward request per risen body completes");
    bool person=false,vehicle=false;for(const auto& r:p.requests)if(r.second.z<0){person|=r.first.lo==10&&r.second.z==-45;vehicle|=r.first.lo==11&&r.second.z==-90;}
    check(person&&vehicle,"only verified vehicle receives stronger90 downward request; NPC retains45");const auto writes=p.writes;c.advance(2000);check(p.writes==writes,"complete impulses cannot repeat");
    Port high;high.add(20,{0,5,0});ForceSlamController peak(high);peak.begin(0);peak.advance(1);high.entities[20].position.z=6.2f;peak.advance(2);check(peak.result().slam_requested==1,"actual6.1m rise can end lift early");
}
void no_rise_and_deadline(){
    Port p;p.add(10,{0,5,0});ForceSlamController c(p);c.begin(0);c.advance(1);c.advance(1200);check(p.writes==1&&!c.result().lift_observed,"no observed rise never receives downward impulse");c.advance(2501);check(!c.active()&&p.writes==1&&c.result().skipped==1,"obstructed lift ends without resubmission");
    Port expired;expired.add(10,{0,5,0});ForceSlamController d(expired);d.begin(0);d.advance(1);d.advance(8000);check(!d.active()&&d.result().truncated&&expired.writes==1,"whole operation deadline prevents late impulse");
}
void cancellation_and_identity(){
    Port blocked;blocked.ready=false;ForceSlamController no(blocked);check(!no.begin(0).ok&&blocked.samples==0,"blocked operation cannot scan");
    Port empty;ForceSlamController none(empty);check(none.begin(0).ok&&!none.active()&&empty.writes==0,"empty sample finishes without claimed effect");
    Port changed;changed.add(10,{0,5,0});ForceSlamController actor(changed);actor.begin(0);++changed.actor.model;actor.advance(1);check(!actor.active()&&actor.result().cancelled&&changed.writes==0,"actor change before first tick cancels before preparation");
    for(unsigned field=0;field<4;++field){Port p;p.add(10,{0,5,0});ForceSlamController c(p);c.begin(0);c.advance(1);p.entities[10].position.z=2;
        if(field==0)++p.entities[10].entity.hi;else if(field==1)++p.entities[10].model;else if(field==2)++p.entities[10].process;else ++p.actor.process;
        c.advance(1200);check(!c.active()&&p.writes==1&&!c.result().slam_requested,"recycled target/process/current actor prevents downward action");}
    Port race;race.add(10,{0,5,0});ForceSlamController fresh(race);fresh.begin(0);race.on_permission=[&]{if(race.permission_calls==2)++race.entities[10].model;};fresh.advance(1);check(race.writes==0,"last exact read refuses identity changed during preflight");
    Port focus;focus.add(10,{0,5,0});ForceSlamController lost(focus);lost.begin(0);lost.advance(1);focus.ready=false;lost.advance(1200);check(!lost.active()&&focus.writes==1,"qualification loss sends no further impulses");
}
void uncertain_and_refused(){
    for(const bool down:{false,true}){Port p;p.add(10,{0,5,0});p.add(11,{1,6,0});if(!down)p.up=SandboxSubmission::Unknown;ForceSlamController c(p);c.begin(0);c.advance(1);if(down){p.down=SandboxSubmission::Unknown;p.entities[10].position.z=2;p.entities[11].position.z=2;c.advance(1200);}const auto writes=p.writes;c.advance(5000);check(!c.active()&&c.result().unknown==1&&p.writes==writes,"one unknown lift/down stops batch without resend");}
    Port thrown;thrown.add(10,{0,5,0});thrown.throw_submit=true;ForceSlamController exception(thrown);exception.begin(0);exception.advance(1);exception.advance(2);check(exception.result().unknown==1&&thrown.writes==1,"entered native exception is unknown not repeatable");
    Port denied;denied.add(10,{0,5,0});denied.up=SandboxSubmission::NotSubmitted;ForceSlamController refused(denied);refused.begin(0);refused.advance(1);check(!refused.active()&&!refused.result().lift_requested&&refused.result().skipped==1,"adapter refusal never claimed submitted");
    Port task;task.add(10,{0,5,0});task.add(11,{0,6,0});task.preparation=PhysicsPreparationState::Unknown;ForceSlamController prep(task);prep.begin(0);prep.advance(1);check(!prep.active()&&prep.result().unknown==1&&task.writes==0&&task.preparations==1,"unknown KO stops all preparation and impulses");
}
void budgets_and_interleave(){
    Port p;for(unsigned i=0;i<30;++i)p.add(i+10,{0,5+float(i)*.1f,0});p.refs[1].push_back(p.refs[0][0]);ForceSlamController c(p,[&]{return p.work;});c.begin(0);
    for(unsigned now=1;now<20;++now){const auto before=p.writes,preps=p.preparations;c.advance(now);check(p.writes-before<=3&&p.preparations-preps<=3,"per tick impulse and new-preparation cap retained");}
    check(c.result().eligible==24&&c.result().lift_requested==24,"dedup and cap retain24 exact bodies");
    Port timed;for(unsigned i=0;i<8;++i)timed.add(i+10,{0,5+float(i),0});timed.inspect_cost=2500;ForceSlamController budget(timed,[&]{return timed.work;});budget.begin(0);budget.advance(1);check(timed.writes==0&&timed.preparations==0&&budget.result().budget_yields>=1,"scan exhausting shared4ms budget cannot then knock down a body this tick");
    Port turns;for(unsigned i=0;i<6;++i)turns.add(i+10,{0,5+float(i),0});ForceSlamController interleave(turns);interleave.begin(0);interleave.advance(1);turns.preparation=PhysicsPreparationState::Pending;interleave.advance(500);turns.preparation=PhysicsPreparationState::Ready;for(unsigned i=0;i<3;++i)turns.entities[i+10].position.z=2;const auto before=turns.writes;interleave.advance(1200);bool up=false,down=false;for(std::size_t i=before;i<turns.requests.size();++i){up|=turns.requests[i].second.z>0;down|=turns.requests[i].second.z<0;}check(turns.writes-before==3&&up&&down,"due slams interleave with newly found lifts");
}
void distant_priority(){
    Port p;p.add(10,{0,5,0});p.add(20,{0,-2000,100},1);p.priority=p.entities[20];ForceSlamController c(p);c.begin(0);c.advance(1);check(c.result().eligible==2&&p.requests.front().first.lo==20&&p.writes==2,"captured far priority precedes bounded local sample");p.entities[20].position.z+=6.2f;p.entities[10].position.z+=6.2f;c.advance(2);check(c.result().slam_requested==2,"exact far target uses same observed-rise rule");
    Port changed;changed.add(20,{0,2000,0},1);changed.priority=changed.entities[20];ForceSlamController reject(changed);reject.begin(0);++changed.entities[20].model;reject.advance(1);check(changed.writes==0&&!reject.result().eligible,"changed priority model never borrows distant authority");
}
}
int main(){try{sphere_and_collection();pending_preparation();observed_cycle();no_rise_and_deadline();cancellation_and_identity();uncertain_and_refused();budgets_and_interleave();distant_priority();std::cout<<checks<<" Force Slam CPU checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
