// SPDX-License-Identifier: GPL-3.0-or-later
// Original bounded lift/slam requests. Displacement is observed, not guaranteed.
#pragma once
#include "force_blast.hpp"
namespace mandy {
struct ForceSlamOutcome {
    Entity entity{};std::uint64_t model{};std::string state,reason;
    Vec3 position_before{};float observed_rise{};
    bool lift_requested{},lift_observed{},slam_requested{},unknown{};
};
struct ForceSlamResult {
    std::size_t sampled{},eligible{},lift_requested{},lift_observed{},slam_requested{},skipped{},unknown{},budget_yields{};
    bool complete{},cancelled{},truncated{};std::vector<ForceSlamOutcome> outcomes;
    std::string message{"No Force Slam requested"};
};
class ForceSlamController {
    class Collector final:public ForceBlastPort {
    public:
        explicit Collector(ForceBlastPort& port):port_(port){}
        std::vector<SandboxSubject> subjects;std::optional<SandboxSubject> priority;
        void reset(){subjects.clear();priority.reset();}
        std::string blocked()const override{return port_.blocked();}
        std::optional<SandboxSubject> current()override{return port_.current();}
        std::optional<SandboxView> view()override{return port_.view();}
        std::optional<SandboxSubject> priority_target()override{priority=port_.priority_target();return priority;}
        bool priority_pending()const override{return port_.priority_pending();}
        void cancel_priority()override{port_.cancel_priority();}
        ForceBlastSample sample(unsigned kind,unsigned capacity)override{return port_.sample(kind,capacity);}
        ForceBlastPosition coarse_position(Entity e)override{return port_.coarse_position(e);}
        std::optional<SandboxSubject> inspect(Entity e)override{return port_.inspect(e);}
        bool permitted(const SandboxSubject& s)override{return port_.permitted(s);}
        PhysicsPreparationResult prepare(const SandboxSubject&,std::uint64_t,std::uint64_t)override{
            // Discovery must not knock NPCs down while the remainder of an
            // area scan runs. The controller prepares only a target about to lift.
            return {PhysicsPreparationState::Ready,"Read-only Slam discovery"};
        }
        std::string reason()const override{return port_.reason();}
        SandboxSubmission submit(const SandboxSubject& s,Vec3)override{
            // Collection issues no impulse. Do not turn scanner bookkeeping
            // into evidence that an actual physical request was submitted.
            if(subjects.size()<24&&std::none_of(subjects.begin(),subjects.end(),[&](const auto& old){return sandbox_same(old.entity,s.entity);}))subjects.push_back(s);
            return SandboxSubmission::NotSubmitted;
        }
    private:ForceBlastPort& port_;
    };
public:
    using WorkClock=ForceBlastController::WorkClock;
    explicit ForceSlamController(ForceBlastPort& port,WorkClock work_clock={})
        :port_(port),work_clock_(work_clock?std::move(work_clock):WorkClock{[]{return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}}),collector_(port),scanner_(collector_,work_clock_){}
    ForceSlamController(const ForceSlamController&)=delete;
    ForceSlamController& operator=(const ForceSlamController&)=delete;
    bool active()const{return active_;}
    const ForceSlamResult& result()const{return result_;}
    SandboxResult begin(std::uint64_t now){
        if(active_)return {false,"Force Slam is already processing its original targets"};
        try{
            if(now>UINT64_MAX-8000)return {false,"Force Slam clock is outside supported bounds"};
            if(const auto why=port_.blocked();!why.empty())return {false,why};
            const auto actor=port_.current();
            if(!actor||!actor->entity||!actor->model||!actor->process||actor->frozen||actor->collision_disabled||!sandbox_position(actor->position))return {false,"A qualified current player is required"};
            collector_.reset();targets_.clear();result_={};actor_=*actor;collecting_=true;cursor_=0;scan_outcomes_=scan_skipped_=scan_yields_=collected_=0;
            const auto started=scanner_.begin(now,ForceBlastConfig{35.f,90.f,1.f,0.f,24,true});
            if(!started.ok){result_.message=started.message;return {false,result_.message};}
            correlation_=next_force_blast_correlation();if(!correlation_){scanner_.cancel();return {false,"Slam preparation correlation exhausted"};}
            active_=true;deadline_=now+8000;result_.message="Force Slam collecting a bounded 35m surrounding sample";
            if(!scanner_.active())finish_collection();
            return {true,result_.message};
        }catch(...){if(scanner_.active())scanner_.cancel();active_=false;result_.message="Force Slam preparation failed; no impulse repeated";return {false,result_.message};}
    }
    void cancel(){if(active_){result_.cancelled=true;finish("Force Slam cancelled; lifted bodies fall naturally, no extra setters");}}
    void advance(std::uint64_t now){
        if(!active_)return;
        try{
            if(now>=deadline_){result_.truncated=true;finish("Force Slam deadline reached; lifted bodies fall naturally");return;}
            if(const auto why=port_.blocked();!why.empty()){result_.cancelled=true;finish(why+"; no further impulses");return;}
            if(!actor_current()){result_.cancelled=true;finish("Player changed; no further Force Slam impulses");return;}
            const auto work_started=work_clock_();unsigned inspected{},writes{},new_preparations{};bool due_turn=true;
            std::array<bool,24> visited{};
            // Resume targets already waiting for physics BEFORE more discovery.
            // Newly admitted targets can lift in this same tick; collection never
            // starts a knockout or makes us wait for the whole area first.
            bool scanned=!collecting_;
            // Give due slams alternating priority alongside remaining lifts.
            // Observe each target at most once per tick and yield BETWEEN
            // targets: native calls themselves cannot be preempted.
            while(active_&&inspected<16&&writes<3){
                if(work_clock_()-work_started>=4000){++result_.budget_yields;break;}
                const auto index=choose(now,visited,due_turn);
                if(!index){
                    if(!scanned){scanned=true;scanner_.advance(now,work_started);sync_collection();if(!scanner_.active())finish_collection();if(!active_)return;continue;}
                    break;
                }
                visited[*index]=true;++inspected;
                auto& target=targets_[*index];auto& out=result_.outcomes[target.outcome];
                std::string reason;const auto subject=fresh(target,reason);
                if(!active_)return;
                if(!subject){skip(target,std::move(reason));continue;}
                if(!target.lifted&&!target.prepared){
                    if(!target.preparation_started&&new_preparations>=3)continue;
                    if(target.preparation_started&&now>=target.preparation_deadline){skip(target,"NPC preparation did not become ready; no knockout or lift was repeated");continue;}
                    if(!target.preparation_started){++new_preparations;target.preparation_started=true;target.preparation_deadline=now+1000;}
                    const auto prepared=port_.prepare(*subject,now,correlation_);
                    if(prepared.state==PhysicsPreparationState::Pending){out.state="preparing-lift";out.reason=prepared.message;continue;}
                    if(prepared.state==PhysicsPreparationState::Refused){skip(target,prepared.message);continue;}
                    if(prepared.state==PhysicsPreparationState::Unknown){out.unknown=true;out.state="preparation-unknown";out.reason=prepared.message;++result_.unknown;target.done=true;finish("Slam physics preparation is uncertain; no further requests");return;}
                    target.prepared=true;
                }
                if(target.lifted){
                    const auto rise=subject->position.z-target.origin.z;out.observed_rise=std::max(out.observed_rise,rise);
                    if(rise>=.25f&&!out.lift_observed){out.lift_observed=true;++result_.lift_observed;out.state="lift-observed";out.reason="Upward displacement observed; a six-metre rise is not guaranteed";}
                    if(now<target.lifted_at)continue;
                    if(now-target.lifted_at>=2500&&!out.lift_observed){skip(target,"No upward displacement observed within the lift window; no downward request");continue;}
                    if(!out.lift_observed||(now-target.lifted_at<1100&&rise<6.1f))continue;
                    if(rise<.25f){skip(target,"Body returned below the observed lift window; let it recover naturally");continue;}
                }
                // Recheck immediately before the adapter's own final preflight.
                const auto at_write=fresh(target,reason);if(!active_)return;
                if(!at_write){skip(target,std::move(reason));continue;}
                const bool down=target.lifted;
                if(down&&at_write->position.z-target.origin.z<.25f){skip(target,"Body returned before final downward preflight; no impulse sent");continue;}
                const Vec3 velocity=down?Vec3{0,0,at_write->vehicle?-90.f:-45.f}:Vec3{0,0,11.f};
                ++writes;auto submitted=SandboxSubmission::Unknown;
                try{submitted=down?port_.submit_slam(*at_write,velocity):port_.submit(*at_write,velocity);}catch(...){}
                if(submitted==SandboxSubmission::Unknown){out.unknown=true;out.state="unknown";out.reason=down?"Downward request outcome uncertain; never resend":"Lift request outcome uncertain; never resend";++result_.unknown;target.done=true;finish("Force Slam stopped after an uncertain request; no impulse repeated");return;}
                if(submitted==SandboxSubmission::NotSubmitted){skip(target,down?"Final adapter refused downward request":"Final adapter refused lift request");continue;}
                if(down){out.slam_requested=true;++result_.slam_requested;out.state="slam-requested";out.reason="One downward mass-scaled impulse requested; impact unverified";target.done=true;}
                else{target.lifted=true;target.lifted_at=now;target.origin=at_write->position;out.position_before=target.origin;out.lift_requested=true;++result_.lift_requested;out.state="lift-requested";out.reason="One upward mass-scaled impulse requested; height unverified";}
            }
            if(active_&&!scanned&&work_clock_()-work_started<4000){scanner_.advance(now,work_started);sync_collection();if(!scanner_.active())finish_collection();}
            if(active_&&!collecting_&&std::all_of(targets_.begin(),targets_.end(),[](const auto& t){return t.done;}))finish("Force Slam finished; requested impulses and observed displacement are reported separately",true);
        }catch(...){if(active_){result_.cancelled=true;finish("Force Slam observation failed; lifted bodies fall naturally, no retry");}}
    }
private:
    struct Target {SandboxSubject subject;std::size_t outcome;Vec3 origin;std::uint64_t lifted_at{};bool lifted{},done{},priority{},preparation_started{},prepared{};std::uint64_t preparation_deadline{};};
    ForceBlastPort& port_;WorkClock work_clock_;Collector collector_;ForceBlastController scanner_;ForceSlamResult result_;SandboxSubject actor_{};
    std::vector<Target> targets_;std::size_t cursor_{};bool active_{},collecting_{};std::uint64_t deadline_{},correlation_{};std::size_t scan_outcomes_{},scan_skipped_{},scan_yields_{},collected_{};
    static bool same(const SandboxSubject& a,const SandboxSubject& b){return sandbox_same(a.entity,b.entity)&&a.model==b.model&&a.process==b.process;}
    bool actor_current(){const auto actor=port_.current();return actor&&same(*actor,actor_)&&!actor->frozen&&!actor->collision_disabled&&sandbox_position(actor->position);}
    std::optional<SandboxSubject> fresh(const Target& target,std::string& reason){
        if(const auto why=port_.blocked();!why.empty()){result_.cancelled=true;finish(why+"; no further impulses");return {};}
        if(!actor_current()){result_.cancelled=true;finish("Player changed before Force Slam request; no further impulses");return {};}
        const auto subject=port_.inspect(target.subject.entity);
        if(!subject||!same(*subject,target.subject)||!sandbox_position(subject->position)||subject->frozen||subject->collision_disabled||sandbox_same(subject->entity,actor_.entity)){reason="Target identity or physics eligibility changed";return {};}
        if(!target.priority&&sandbox_distance(subject->position,actor_.position)>35.f*35.f){reason="Target moved beyond the bounded 35m area";return {};}
        if(!port_.permitted(*subject)){reason=port_.reason();if(reason.empty())reason="Target no longer permits local dynamic impulses";return {};}
        if(!actor_current()){result_.cancelled=true;finish("Player changed during Force Slam preflight; no further impulses");return {};}
        return subject;
    }
    std::optional<std::size_t> choose(std::uint64_t now,const std::array<bool,24>& visited,bool& due_turn){
        std::optional<std::size_t> due,lift,other;
        for(std::size_t step=0;step<targets_.size();++step){const auto i=(cursor_+step)%targets_.size();const auto& t=targets_[i];if(t.done||visited[i])continue;
            if(!t.lifted){if(!lift)lift=i;}else if(now>=t.lifted_at&&now-t.lifted_at>=1100){if(!due)due=i;}else if(!other)other=i;
        }
        const auto selected=due&&(due_turn||!lift)?due:lift?lift:other?other:due;
        if(selected){cursor_=(*selected+1)%targets_.size();due_turn=!due_turn;}return selected;
    }
    void sync_collection(){
        const auto& scan=scanner_.result();result_.sampled=scan.sampled;
        result_.skipped+=scan.skipped-scan_skipped_;scan_skipped_=scan.skipped;
        result_.budget_yields+=scan.budget_yields-scan_yields_;scan_yields_=scan.budget_yields;
        result_.truncated|=scan.truncated;
        for(;scan_outcomes_<scan.outcomes.size();++scan_outcomes_){const auto& entry=scan.outcomes[scan_outcomes_];if(entry.state=="not-submitted")continue;
            ForceSlamOutcome out{entry.entity,entry.model,entry.state,entry.reason};out.unknown=entry.state=="unknown"||entry.state=="preparation-unknown";if(out.unknown)++result_.unknown;result_.outcomes.push_back(std::move(out));
        }
        for(;collected_<collector_.subjects.size();++collected_){const auto& subject=collector_.subjects[collected_];const auto index=result_.outcomes.size();
            result_.outcomes.push_back({subject.entity,subject.model,"collected","Eligible bounded target; no physics preparation or impulse sent"});
            targets_.push_back({subject,index,subject.position,0,false,false,collector_.priority&&same(subject,*collector_.priority)});++result_.eligible;
        }
    }
    void finish_collection(){
        sync_collection();collecting_=false;
        if(scanner_.result().unknown){finish("Force Slam discovery outcome uncertain; no further requests");return;}
        if(scanner_.result().cancelled){result_.cancelled=true;finish("Force Slam collection cancelled; no further requests");return;}
        if(targets_.empty()){finish("No eligible dynamic targets in the bounded surrounding sample",true);return;}
        result_.message="Force Slam lifting prepared targets; downward requests require observed rise";
    }
    void skip(Target& target,std::string why){if(target.done)return;target.done=true;++result_.skipped;auto& out=result_.outcomes[target.outcome];out.state="skipped";out.reason=std::move(why);}
    void finish(std::string message,bool complete=false){
        if(scanner_.active())scanner_.cancel();sync_collection();
        for(auto& target:targets_)if(!target.done)skip(target,"No further impulse; any lifted body falls naturally");
        active_=false;result_.complete=complete&&!result_.unknown&&!result_.cancelled;result_.message=std::move(message);
    }
};
}
