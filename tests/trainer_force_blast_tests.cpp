#include "../src/trainer/force_blast_native.hpp"
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
namespace {
using namespace mandy;unsigned checks{};void check(bool v,const char* m){++checks;if(!v)throw std::runtime_error(m);}
struct Port:ForceBlastPort {
    SandboxSubject actor{{1,2},3,4,{0,0,0},false,false,false};SandboxView camera{{0,-2,1},{0,0,0},60};
    std::map<std::uint64_t,SandboxSubject> entities;std::array<std::vector<Entity>,3> refs;
    std::optional<SandboxSubject> priority;unsigned aim_wait{},aim_cancelled{};bool aiming{};
    bool ready{true},refuse{},unknown{},throws{},changed{},oversize{},read_fault{},view_fault{};unsigned scans{},writes{},allowed{},current_reads{},change_at{};std::vector<Entity> attempted;std::vector<Vec3> impulses;Vec3 velocity{};std::array<unsigned,3> caps{};
    bool coarse{},move_after_coarse{};unsigned coarse_reads{},full_reads{};std::uint64_t work{},coarse_cost{};
    std::string denied_reason;
    PhysicsPreparationState prep{PhysicsPreparationState::Ready};unsigned prep_calls{};
    std::map<std::uint64_t,std::uint64_t> ready_at,first_prepared;
    std::map<std::pair<std::uint64_t,std::uint64_t>,unsigned> polls;
    PhysicsPreparationResult prepare(const SandboxSubject& subject,std::uint64_t now,std::uint64_t)override{
        ++prep_calls;++polls[{subject.entity.lo,now}];first_prepared.emplace(subject.entity.lo,now);
        const auto i=ready_at.find(subject.entity.lo);
        return {i==ready_at.end()?prep:now>=i->second?PhysicsPreparationState::Ready:PhysicsPreparationState::Pending,"Waiting for finite NPC task"};
    }
    std::string reason()const override{return denied_reason;}
    std::string blocked()const override{return ready?"":"unqualified";}
    std::optional<SandboxSubject> current()override{auto result=actor;if(changed||(change_at&&++current_reads>=change_at))++result.model;return result;}
    std::optional<SandboxView> view()override{if(view_fault)throw std::runtime_error("camera unavailable");return camera;}
    std::optional<SandboxSubject> priority_target()override{aiming=aim_wait>0;if(aiming){--aim_wait;return {};}return priority;}
    bool priority_pending()const override{return aiming;}
    void cancel_priority()override{aiming=false;++aim_cancelled;}
    ForceBlastSample sample(unsigned kind,unsigned capacity)override{++scans;caps[kind]=capacity;auto list=refs[kind];if(oversize)list.resize(capacity+1);return {list,list.size()+100,true,true,{}};}
    std::map<std::uint64_t,float> extents;
    float extent(std::uint64_t model)override{const auto i=extents.find(model);return i==extents.end()?0.f:i->second;}
    ForceBlastPosition coarse_position(Entity e)override{if(!coarse)return {};++coarse_reads;work+=coarse_cost;const auto i=entities.find(e.lo);return {true,i==entities.end()?std::nullopt:std::optional<Vec3>{i->second.position},i==entities.end()?0.f:extent(i->second.model)};}
    std::optional<SandboxSubject> inspect(Entity e)override{++full_reads;if(move_after_coarse)entities[e.lo].position={0,-5,0};if(read_fault)throw std::runtime_error("entity observation unavailable");auto i=entities.find(e.lo);return i==entities.end()?std::nullopt:std::optional{i->second};}
    bool permitted(const SandboxSubject&)override{++allowed;return !refuse;}
    SandboxSubmission submit(const SandboxSubject&s,Vec3 v)override{++writes;attempted.push_back(s.entity);impulses.push_back(v);velocity=v;if(throws)throw std::runtime_error("uncertain native");return unknown?SandboxSubmission::Unknown:SandboxSubmission::Submitted;}
    void add(std::uint64_t key,Vec3 p,unsigned kind=0){Entity e{key,key+100};entities.emplace(key,SandboxSubject{e,key+200,4,p,false,false,kind==1});refs[kind].push_back(e);}
};
struct Native:NativePort {
    Entity player{1,2},target{10,20};bool mission{},network{},stat{},attached{},streaming{},frozen{},disabled{},seated{},throw_write{},vehicle{};unsigned writes{},physical{},exists_reads{},coordinate_reads{};bool coordinate_unavailable{};
    bool available(std::string_view name)const override{return !(coordinate_unavailable&&name=="GET_ENTITY_COORDS");}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        const std::vector<std::uint64_t>a(args);Slots out{};const bool actor=a.size()>=2&&a[0]==player.lo&&a[1]==player.hi;
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&player,sizeof(player));
        else if(name=="GET_ENTITY_MODEL")out[0]=actor?100:200;
        else if(name=="DOES_ENTITY_EXIST"){++exists_reads;check(a.size()==2,"coarse existence uses full entity GUID");out[0]=1;}
        else if(name=="GET_ENTITY_COORDS"){++coordinate_reads;check(a.size()==3&&a[2]==1,"coarse position preserves qualified three-cell getter");const Vec3 p=actor?Vec3{}:Vec3{0,5,0};std::memcpy(out.data(),&p,sizeof(p));}
        else if(name=="GET_VEHICLE_PED_IS_USING"&&actor&&seated)std::memcpy(out.data(),&target,sizeof(target));
        else if(name=="GET_FINAL_RENDERED_CAM_COORD"){const Vec3 p{0,-2,1};std::memcpy(out.data(),&p,sizeof(p));}
        else if(name=="GET_FINAL_RENDERED_CAM_FOV")out[0]=fslot(60);
        else if(name=="IS_ENTITY_A_VEHICLE")out[0]=!actor&&vehicle;
        else if(name=="IS_ENTITY_AN_OBJECT")out[0]=!actor&&!vehicle;
        else if(name=="IS_ENTITY_A_MISSION_ENTITY")out[0]=mission;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="IS_ENTITY_STATIC")out[0]=stat;
        else if(name=="IS_ENTITY_ATTACHED")out[0]=attached;
        else if(name=="IS_ENTITY_WAITING_FOR_WORLD_COLLISION")out[0]=streaming;
        else if(name=="_IS_ENTITY_FROZEN")out[0]=!actor&&frozen;
        else if(name=="GET_ENTITY_COLLISION_DISABLED")out[0]=!actor&&disabled;
        else if(name=="DOES_ENTITY_HAVE_PHYSICS")out[0]=1;
        else if(name=="APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS"){check(a.size()==9&&a[0]==target.lo&&a[1]==target.hi&&a[2]==1&&a[7]==1,"blast uses independently qualified world mass-scaled center impulse contract");++writes;if(throw_write)throw std::runtime_error("uncertain");}
        else if(name=="FREEZE_ENTITY_POSITION"||name=="SET_ENTITY_COLLISION")++physical;
        return out;
    }
};
int unblocked(){return 0;}bool bad_canary{};unsigned host_calls{};
int enumerate(std::uint32_t kind,Entity* out,int capacity){++host_calls;check(kind<3&&capacity>0&&capacity<=int(force_blast_sample_capacities[kind]),"host enumeration obeys supported kinds and capacities");for(int i=0;i<capacity;++i)out[i]={std::uint64_t(i+1),std::uint64_t(i+2)};if(bad_canary)out[capacity]={};return capacity+5;}
}
int main(){try{
    for(const bool coarse:{false,true}){
        Port p;p.coarse=coarse;p.add(30,{0,75,0},1);p.add(31,{0,75,0});p.add(32,{-40,-5,0},1);p.add(33,{-40,-5,0});
        p.extents[230]=20;p.extents[232]=10;ForceBlastController c(p);c.begin(0);c.advance(1);
        std::set<std::uint64_t> hit;for(const auto& e:p.attempted)hit.insert(e.lo);
        check(hit==std::set<std::uint64_t>{30,32},"large hulls are reached by their bounds beyond the origin radius and cone edge, small bodies are not");
    }
    {
        Port p;p.aim_wait=2;p.coarse=true;p.add(10,{0,5,0});p.add(20,{0,2300,0},1);p.add(30,{1,2300,0},1);
        p.priority=p.entities[20];ForceBlastController c(p);check(c.begin(0).ok,"cold blast starts its query");
        c.advance(20);check(!p.writes&&c.active(),"cold blast waits for its real hit before touching nearby entities");
        c.advance(40);check(p.writes==2&&p.attempted[0].lo==20&&p.attempted[1].lo==10,"async aimed entity goes first once, unrelated distant neighbours excluded");
        Port only;only.aim_wait=1;only.add(31,{0,8000,0},1);only.priority=only.entities[31];only.refs[1].clear();
        ForceBlastController d(only);d.begin(0);d.advance(80);check(only.writes==1&&only.attempted[0].lo==31,"direct sight can select a distant actor outside the sampled pool");
        Port slow;slow.aim_wait=100;slow.add(10,{0,4,0});ForceBlastController e(slow);e.begin(0);e.advance(651);
        check(slow.writes==1&&slow.aim_cancelled==1&&!e.active(),"hung target cannot veto the local blast");
        Port stale;stale.aim_wait=1;ForceBlastController f(stale);f.begin(0);f.cancel();check(stale.aim_cancelled==1&&!stale.writes,"cancel discards pending sight");
    }
    {
        Port p;p.coarse=true;p.add(10,{0,5,0});p.add(20,{0,-2000,0},1);p.priority=p.entities[20];ForceBlastController c(p);c.begin(0);c.advance(1);
        check(p.writes==2&&p.attempted[0].lo==20&&p.attempted[1].lo==10,"fresh distant priority precedes deduplicated local area without broadening ordinary radius or cone");
        for(unsigned changed=0;changed<3;++changed){Port stale;stale.add(20,{0,2000,0},1);stale.priority=stale.entities[20];ForceBlastController d(stale);d.begin(0);if(changed==0)++stale.entities[20].model;else if(changed==1)++stale.entities[20].entity.hi;else ++stale.entities[20].process;d.advance(1);check(stale.writes==0,"priority target requires fresh exact model GUID and process before preparation");}
    }
    {
        struct SharedPort:Port{std::uint64_t last{};PhysicsPreparationResult prepare(const SandboxSubject& s,std::uint64_t now,std::uint64_t correlation)override{
            if(correlation<=last)return {PhysicsPreparationState::Refused,"stale shared preparation correlation"};last=correlation;return Port::prepare(s,now,correlation);
        }} shared;
        shared.add(10,{0,5,0});ForceBlastController first(shared),second(shared);
        first.begin(0);first.advance(1);second.begin(2000);second.advance(2001);first.begin(4000);first.advance(4001);
        check(shared.writes==3&&shared.prep_calls==3,"alternating scanner instances use one strictly increasing preparation correlation domain");
        const auto saved=force_blast_correlation_sequence.exchange(UINT64_MAX);check(next_force_blast_correlation()==0&&next_force_blast_correlation()==0,"shared correlation allocator saturates and fails closed without wrapping zero or stale values");force_blast_correlation_sequence.store(saved);
    }
    {
        Port p;p.add(10,{-10,10,0});p.add(11,{10,10,0});ForceBlastController c(p,[&]{return p.work;});c.begin(0);c.advance(1);
        check(p.impulses.size()==2&&p.impulses[0].x<0&&p.impulses[1].x>0&&p.impulses[0].y>0&&p.impulses[1].y>0,"broad forward shockwave sends each target outward in its own horizontal direction");
        check(p.impulses[0].z==10&&std::sqrt(sandbox_distance(p.impulses[1],{}))<50.001f,"radial shockwave keeps lift and existing impulse bounds without new native calls");
    }
    {
        Port p;p.add(10,{0,59,0});p.add(11,{0,61,0});ForceBlastController c(p,[&]{return p.work;});check(c.begin(0).ok,"strong default blast accepts supported60m range");c.advance(1);
        check(p.writes==1&&p.attempted.front().lo==10&&p.velocity.y==45&&p.velocity.z==10,"default reaches distant59m target with stronger qualified impulse and rejects61m");
        ForceBlastConfig limit;limit.speed=50;limit.lift=12;Port tilted;tilted.camera.rotation={45,0,0};tilted.add(10,{0,8,8});ForceBlastController d(tilted,[&]{return tilted.work;});check(d.begin(0,limit).ok,"boundary speed and lift supported");d.advance(1);
        check(tilted.writes==1&&std::sqrt(sandbox_distance(tilted.velocity,{}))<=50.001f&&std::abs(tilted.velocity.z)<=50,"combined lift and pitch remain within magnitude50 and existing native component guard");
        ForceBlastConfig invalid;invalid.radius=60.1f;check(!c.begin(2000,invalid).ok,"range beyond documented60m bound refused");invalid={};invalid.maximum_targets=25;check(!c.begin(2000,invalid).ok,"target limit above24 refused");invalid={};invalid.speed=50.1f;check(!c.begin(2000,invalid).ok,"component-compatible configured speed above50 refused");
    }
    {
        Port p;p.coarse=true;for(unsigned i=0;i<400;++i)p.add(i+10,{0,-100,0});p.add(999,{0,5,0});
        ForceBlastController c(p,[&]{return p.work;});check(c.begin(0).ok,"far-heavy coarse discovery starts");c.advance(1);
        check(p.coarse_reads==64&&p.full_reads==0&&c.result().considered==64,"one tick filters at most64 far points without full inspection");
        for(unsigned tick=2;c.active();++tick)c.advance(tick);
        check(p.scans==3&&p.coarse_reads==401&&p.full_reads==1&&p.allowed==1&&p.writes==1,"far-heavy sample uses one full inspection and retains final eligibility exactly once");
        check(c.result().coarse_rejected==400&&c.result().fully_inspected==1,"coarse rejects and full work are accounted separately");
        Port limited;limited.coarse=true;limited.refuse=true;for(unsigned i=0;i<30;++i)limited.add(i+10,{0,5,0});ForceBlastController d(limited,[&]{return limited.work;});d.begin(0);d.advance(1);
        check(limited.full_reads==16&&limited.allowed==16&&limited.writes==0&&d.active(),"cheap prefilter does not increase16 final eligibility checks per tick");
        Port timed;timed.coarse=true;timed.coarse_cost=1000;for(unsigned i=0;i<30;++i)timed.add(i+10,{0,-100,0});ForceBlastController e(timed,[&]{return timed.work;});e.begin(0);e.advance(1);
        check(timed.coarse_reads==4&&e.result().budget_yields==1&&e.active(),"elapsed4ms budget yields between candidates before64-call limit");
        e.cancel();e.advance(2);check(timed.coarse_reads==4&&timed.scans==3,"cancelled discovery performs no reads or new pool enumeration");
        Port moved;moved.coarse=true;moved.move_after_coarse=true;moved.add(10,{0,5,0});ForceBlastController f(moved,[&]{return moved.work;});f.begin(0);f.advance(1);
        check(moved.full_reads==1&&moved.allowed==0&&moved.writes==0,"fresh full position rejects movement after an accepted coarse point");
    }
    {
        Port p;p.add(10,{0,5,0});p.prep=PhysicsPreparationState::Pending;ForceBlastController c(p);c.begin(0);c.advance(1);c.advance(100);
        check(c.active()&&p.writes==0&&c.result().considered==1,"pending NPC retains exact target without submitting force or recounting");
        p.prep=PhysicsPreparationState::Ready;c.advance(200);check(!c.active()&&p.writes==1&&c.result().outcomes.back().position_before_observed&&c.result().outcomes.back().position_before.y==5,"ready NPC gets one force and retained before position");
        Port timed;timed.add(10,{0,5,0});timed.prep=PhysicsPreparationState::Pending;ForceBlastController d(timed);d.begin(0);d.advance(1);d.advance(1001);check(!d.active()&&timed.writes==0&&d.result().skipped==1,"bounded NPC wait expires without force or task clearing");
        Port changed;changed.add(10,{0,5,0});changed.prep=PhysicsPreparationState::Pending;ForceBlastController e(changed);e.begin(0);e.advance(1);++changed.entities[10].model;e.advance(2);check(!e.active()&&changed.writes==0,"prepared target model handoff cannot receive force");
        Port uncertain;uncertain.add(10,{0,5,0});uncertain.prep=PhysicsPreparationState::Unknown;ForceBlastController f(uncertain);f.begin(0);f.advance(1);check(!f.active()&&f.result().unknown==1&&uncertain.writes==0,"uncertain NPC task stops without force or retry");
    }
    {
        Port p;p.add(10,{0,5,0});p.ready_at[10]=99999;
        p.add(11,{0,6,0},1);p.add(12,{0,7,0},2);ForceBlastController c(p);c.begin(0);c.advance(1);
        check(c.active()&&p.writes==2&&p.attempted[0].lo==11&&p.attempted[1].lo==12,"never-ready first NPC cannot block ready vehicle and prop in the same tick");
        check(p.prep_calls==3&&p.first_prepared.size()==3,"one tick starts at most three finite preparation intents");
        c.advance(1001);check(!c.active()&&p.writes==2&&c.result().skipped==1,"only the unresolved NPC times out at its original deadline");
        Port many;for(unsigned i=0;i<6;++i){many.add(i+20,{0,5+float(i),0});many.ready_at[i+20]=100;}
        ForceBlastController d(many);d.begin(0);d.advance(1);d.advance(2);
        check(many.first_prepared.size()==6&&many.writes==0,"multiple NPC preparations proceed concurrently instead of waiting on the first");
        d.advance(100);check(many.writes==3&&d.active(),"ready queue still caps one tick at three impulses");d.advance(101);
        check(many.writes==6&&!d.active()&&many.attempted.size()==6,"round-robin ready NPCs each receive exactly one impulse");
        bool once=true;for(const auto& [key,count]:many.polls){(void)key;once&=count==1;}
        check(once,"each pending target is polled at most once in any tick");
    }
    {
        Port p;p.prep=PhysicsPreparationState::Pending;for(unsigned i=0;i<30;++i)p.add(i+50,{0,5+float(i)*.1f,0});
        ForceBlastController c(p);c.begin(0);c.advance(1);check(p.first_prepared.size()==3,"new NPC task admission hard cap is three per tick");
        for(unsigned tick=2;tick<=20;++tick)c.advance(tick);
        check(c.active()&&p.first_prepared.size()==24&&c.result().considered==24&&p.writes==0,"concurrent pending queue is bounded to twenty-four exact identities");
        const auto calls=p.prep_calls;c.cancel();c.advance(30);
        check(p.prep_calls==calls&&c.result().cancelled&&c.result().unattempted==30&&c.result().outcomes.size()==24,"cancel accounts for pending and undiscovered targets without new tasks, impulses or retries");
        Port unknown;unknown.add(10,{0,5,0});unknown.ready_at[10]=99999;unknown.add(11,{0,6,0});unknown.prep=PhysicsPreparationState::Unknown;
        ForceBlastController d(unknown);d.begin(0);d.advance(1);const auto before=unknown.prep_calls;d.advance(2);
        check(!d.active()&&d.result().unknown==1&&unknown.writes==0&&unknown.prep_calls==before&&d.result().unattempted==1,"one uncertain task stops and accounts for other pending targets without resubmission");
    }
    {
        Port p;p.add(10,{0,5,0});p.refuse=true;p.denied_reason="entity is static";ForceBlastController c(p);c.begin(0);c.advance(1);
        check(c.result().outcomes.size()==1&&c.result().outcomes[0].reason=="entity is static"&&p.writes==0,"native rejection reason survives the blast outcome without another query");
        p.refuse=false;p.entities[10].frozen=true;ForceBlastController d(p);d.begin(2000);d.advance(2001);
        check(d.result().outcomes[0].reason=="entity is frozen","snapshot freeze rejection does not reuse stale adapter reason");
    }
    {
        Port p;p.view_fault=true;ForceBlastController c(p);check(!c.begin(0).ok&&!c.active()&&p.scans==0&&p.writes==0,"camera preparation exception is bounded before sampling or writing");
        p.view_fault=false;p.add(10,{0,5,0});p.add(11,{0,6,0});check(c.begin(1).ok,"an explicit new intent may retry failed read-only preparation");p.read_fault=true;c.advance(2);p.read_fault=false;c.advance(3);
        check(!c.active()&&c.result().cancelled&&p.writes==0&&c.result().submitted==0,"observation failure cancels the batch instead of silently resuming at the next candidate");
        check(c.result().skipped==1&&c.result().outcomes.size()==1&&c.result().outcomes[0].entity.lo==10,"failed pre-submit observation has an explicit per-item disposition");
    }
    {
        Port p;p.add(10,{0,5,0});p.add(11,{0,-5,0});p.add(12,{20,1,0});p.add(13,{0,65,0});p.refs[1].push_back(p.refs[0][0]);p.refs[2].push_back({});p.refs[0].push_back(p.actor.entity);
        ForceBlastController c(p);check(c.begin(0).ok&&p.caps==force_blast_sample_capacities,"blast samples only bounded proven SDK kinds");c.advance(1);while(c.active())c.advance(2);
        const auto&r=c.result();check(p.writes==1&&p.attempted[0].lo==10,"forward cone rejects behind, outside angle, beyond radius and player");
        check(r.sampled==7&&r.discovered==5&&r.considered==5&&r.submitted==1&&r.truncated,"counts retain nulls, duplicates, discovered references, outcomes and truncation");
        check(p.velocity.y==45&&p.velocity.z==10,"blast requests forward launch plus modest lift");check(!c.begin(100).ok&&p.scans==3,"cooldown rejects repeat without resampling persistent references");
    }
    {
        Port p;for(unsigned i=0;i<100;++i)p.add(i+10,{0,-5,0});p.add(999,{0,5,0});ForceBlastController c(p);c.begin(0);
        for(unsigned tick=1;c.active();++tick)c.advance(tick);
        check(p.writes==1&&p.attempted.front().lo==999&&c.result().considered==101,"nearby target beyond the former first64 prefix is considered without changing per-tick limits");
    }
    {
        Port p;for(unsigned i=0;i<30;++i)p.add(i+10,{0,5+float(i)*.1f,0},i%3);ForceBlastController c(p);c.begin(0);c.advance(1);check(p.writes==3&&c.active(),"per-tick velocity work is capped");for(unsigned i=2;c.active();++i)c.advance(i);
        check(p.writes==24&&c.result().target_limit&&c.result().unattempted==6,"one activation attempts at most twenty-four unique targets and exposes remaining candidates");
    }
    {
        Port p;p.add(10,{0,5,0});p.add(11,{0,6,0});p.unknown=true;ForceBlastController c(p);c.begin(0);c.advance(1);c.advance(2);
        check(!c.active()&&p.writes==1&&c.result().unknown==1&&c.result().unattempted==1,"uncertain velocity stops the batch without retrying or touching later targets");
    }
    {
        Port p;p.add(10,{0,5,0});p.throws=true;ForceBlastController c(p);c.begin(0);c.advance(1);check(!c.active()&&c.result().unknown==1&&p.writes==1,"exception after submission is treated as one uncertain outcome");
    }
    {
        Port p;p.add(10,{0,5,0});ForceBlastController c(p);c.begin(0);p.changed=true;c.advance(1);check(!c.active()&&c.result().cancelled&&p.writes==0,"actor handoff cancels before velocity");
        p.changed=false;c.begin(1500);c.cancel();c.advance(1501);check(p.writes==0&&c.result().cancelled,"explicit cancel never restarts a blast");
    }
    {
        Port p;p.add(10,{0,5,0});ForceBlastController c(p);p.change_at=3;c.begin(0);c.advance(1);
        check(!c.active()&&c.result().cancelled&&p.writes==0,"actor is checked again immediately before each individual velocity request");
        Port frozen;frozen.actor.frozen=true;ForceBlastController unavailable(frozen);check(!unavailable.begin(0).ok&&frozen.scans==0,"game-owned frozen player cannot start a blast or allocate sample references");
    }
    {
        Port p;p.add(10,{0,5,0});p.ready_at[10]=99999;
        p.add(11,{0,6,0},1);p.add(12,{0,7,0},2);ForceBlastController c(p);c.begin(0);c.advance(1);
        check(c.active()&&p.writes==2&&p.attempted[0].lo==11&&p.attempted[1].lo==12,"never-ready first NPC cannot block ready vehicle and prop in the same tick");
        check(p.prep_calls==3&&p.first_prepared.size()==3,"one tick starts at most three finite preparation intents");
        c.advance(1001);check(!c.active()&&p.writes==2&&c.result().skipped==1,"only the unresolved NPC times out at its original deadline");
        Port many;for(unsigned i=0;i<6;++i){many.add(i+20,{0,5+float(i),0});many.ready_at[i+20]=100;}
        ForceBlastController d(many);d.begin(0);d.advance(1);d.advance(2);
        check(many.first_prepared.size()==6&&many.writes==0,"multiple NPC preparations proceed concurrently instead of waiting on the first");
        d.advance(100);check(many.writes==3&&d.active(),"ready queue still caps one tick at three impulses");d.advance(101);
        check(many.writes==6&&!d.active()&&many.attempted.size()==6,"round-robin ready NPCs each receive exactly one impulse");
        bool once=true;for(const auto& [key,count]:many.polls){(void)key;once&=count==1;}
        check(once,"each pending target is polled at most once in any tick");
    }
    {
        Port p;p.prep=PhysicsPreparationState::Pending;for(unsigned i=0;i<30;++i)p.add(i+50,{0,5+float(i)*.1f,0});
        ForceBlastController c(p);c.begin(0);c.advance(1);check(p.first_prepared.size()==3,"new NPC task admission hard cap is three per tick");
        for(unsigned tick=2;tick<=20;++tick)c.advance(tick);
        check(c.active()&&p.first_prepared.size()==24&&c.result().considered==24&&p.writes==0,"concurrent pending queue is bounded to twenty-four exact identities");
        const auto calls=p.prep_calls;c.cancel();c.advance(30);
        check(p.prep_calls==calls&&c.result().cancelled&&c.result().unattempted==30&&c.result().outcomes.size()==24,"cancel accounts for pending and undiscovered targets without new tasks, impulses or retries");
        Port unknown;unknown.add(10,{0,5,0});unknown.ready_at[10]=99999;unknown.add(11,{0,6,0});unknown.prep=PhysicsPreparationState::Unknown;
        ForceBlastController d(unknown);d.begin(0);d.advance(1);const auto before=unknown.prep_calls;d.advance(2);
        check(!d.active()&&d.result().unknown==1&&unknown.writes==0&&unknown.prep_calls==before&&d.result().unattempted==1,"one uncertain task stops and accounts for other pending targets without resubmission");
    }
    {
        Port p;p.add(10,{0,5,0});p.refuse=true;ForceBlastController c(p);c.begin(0);c.advance(1);check(p.writes==0&&c.result().skipped==1,"ineligible local candidate is counted without a write");p.ready=false;check(!c.begin(2000).ok&&p.scans==3,"lost qualification blocks new enumeration");
    }
    {
        Port p;p.oversize=true;ForceBlastController c(p);c.begin(0);check(!c.active()&&p.writes==0&&c.result().truncated&&!c.result().complete,"malformed over-capacity sample is unavailable rather than a complete census");
        ForceBlastConfig bad;bad.speed=100;check(!c.begin(2000,bad).ok&&p.scans==3,"unsafe velocity settings are rejected before enumeration");
    }
    {
        Native native;HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;api.world_get_all=enumerate;SandboxQualification q{};q.process_token=5;q.entity_reads=q.pose=q.collision=q.velocity=q.world_targets=q.physics_targets=q.rendered_view=q.physics_impulse=true;
        NativeSandboxPort sandbox(native,&api,[&]{return q;},[](Entity){return false;});NativeForceBlastPort port(sandbox,&api,&native);
        const auto coarse=port.coarse_position(native.target);check(coarse.supported&&coarse.position&&coarse.position->y==5&&native.exists_reads==1&&native.coordinate_reads==1,"native prefilter uses only qualified existence and position reads");
        native.coordinate_unavailable=true;const auto unavailable=port.coarse_position(native.target);check(unavailable.supported&&!unavailable.position&&native.coordinate_reads==1,"missing qualified getter refuses coarse candidate without fallback native calls");native.coordinate_unavailable=false;
        NativeForceBlastPort legacy(sandbox,&api);check(!legacy.coarse_position(native.target).supported,"legacy adapter without read port preserves full-check fallback");
        const auto target=sandbox.inspect(native.target);check(target.has_value()&&port.permitted(*target),"blast requires dynamic local physics but not an unrelated camera-ray/freeze-start contract");
        native.mission=true;check(port.permitted(*target)&&native.writes==0,"blast permits local scripted targets without lifetime ownership changes");
        for(bool* flag:{&native.network,&native.stat,&native.attached,&native.streaming,&native.frozen,&native.disabled}){*flag=true;check(!port.permitted(*target),"network/static/attached/streaming/frozen/collision-disabled target is not blastable");*flag=false;}
        check(port.submit(*target,{0,20,5})==SandboxSubmission::Submitted&&native.writes==1&&native.physical==0,"local scripted target receives one impulse without freeze, collision or lifetime ownership changes");
        check(sandbox.acquire_target(*target),"short-lived blast lease was released after submission");check(!port.permitted(*target),"existing held target prevents another blast from stealing its lease");sandbox.release_manipulation(*target);
        check(port.submit(*target,{0,0,-90})==SandboxSubmission::NotSubmitted,"ordinary blast remains capped at50");
        check(port.submit_slam(*target,{0,0,-90})==SandboxSubmission::NotSubmitted,"nonvehicle Slam cannot use special vehicle bound");
        native.vehicle=true;const auto vehicle=sandbox.inspect(native.target);check(vehicle&&vehicle->vehicle,"vehicle exception requires freshly typed vehicle");
        check(port.submit_slam(*vehicle,{0,0,-90})==SandboxSubmission::Submitted,"verified downward vehicle Slam accepts90 through unchanged impulse contract");
        check(port.submit_slam(*vehicle,{0,0,90})==SandboxSubmission::NotSubmitted&&port.submit_slam(*vehicle,{90,0,-5})==SandboxSubmission::NotSubmitted,"special bound applies only to vertical downward Slam");
        sandbox.story_protection([](const SandboxSubject&){return std::string{"Canonical story occupant protected"};});
        check(port.submit_slam(*vehicle,{0,0,-90})==SandboxSubmission::NotSubmitted,"special vehicle Slam cannot bypass canonical story-occupant protection");sandbox.story_protection({});
        native.vehicle=false;check(port.submit_slam(*vehicle,{0,0,-90})==SandboxSubmission::NotSubmitted,"stale or forged vehicle flag cannot expand bound");
        native.network=true;check(port.submit_slam(*vehicle,{0,0,-45})==SandboxSubmission::NotSubmitted,"vehicle Slam retains network and story eligibility pipeline");native.network=false;
        native.throw_write=true;check(port.submit(*target,{0,20,5})==SandboxSubmission::Unknown,"entered native exception retains uncertain velocity outcome");native.throw_write=false;check(sandbox.acquire_target(*target),"uncertain one-shot also releases only its temporary manipulation lease");sandbox.release_manipulation(*target);
        const auto sample=port.sample(2,32);check(sample.available&&sample.entities.size()==32&&sample.population==37&&sample.truncated,"SDK total can exceed copied capacity without indexing beyond the sample");bad_canary=true;check(!port.sample(0,64).available,"host overrun sentinel rejects malformed enumeration");bad_canary=false;
        const auto expanded=port.sample(1,512);check(expanded.available&&expanded.entities.size()==512&&expanded.population==517&&expanded.truncated,"expanded sample preserves exact total/copy contract and bounded canary");
        check(!port.sample(1,513).available&&!port.sample(2,257).available,"per-kind hard capacities refuse larger callers before host enumeration");
        native.seated=true;ForceBlastController c(port);check(!c.begin(0).ok,"player vehicle occupancy blocks the on-foot blast");
    }
    {
        Port p; p.add(10,{0,2000,0});p.add(11,{0,5,0});ForceBlastController c(p);
        check(!c.begin_lightning({},1)&&!c.begin_lightning(p.actor.entity,1),"no contact with anonymous scenery or self");
        check(c.begin_lightning(p.entities[10].entity,1)&&!c.begin_lightning(p.entities[11].entity,2),"one contact at a time");
        c.advance(3);check(p.scans==0&&p.writes==1&&p.attempted[0].lo==10&&p.velocity.z==2,"no splash or distant retarget");
        check(c.begin_lightning(p.entities[10].entity,4),"second strike");
        ++p.entities[10].model;c.advance(5);check(!c.active()&&p.writes==1,"do not hit recycled entity");
        check(c.begin(6).ok&&!c.lightning_contact(),"strike does not consume the normal blast cooldown");
    }
    std::cout<<checks<<" force blast checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
