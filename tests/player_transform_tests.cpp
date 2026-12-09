// Invented models/entities only. No game fixtures or bindings.
#include "../src/trainer/player_transform.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Fake {
    PlayerTransformSnapshot snapshot{{1,2},3,4,5,6,{10,11,12},13,100,true,true};
    bool available{true},loaded{true},release_ok{true},observe_ok{true},throw_submit{};
    unsigned requests{},submits{},releases{},observations{};
    PlayerTransformSubmission disposition{PlayerTransformSubmission::Attempted};
    PlayerTransformHooks hooks(){return {
        [this](){return available?std::string{}:"Unqualified process";},
        [this]()->std::optional<PlayerTransformSnapshot>{++observations;if(!observe_ok)return {};return snapshot;},
        [this](auto){++requests;return true;},[this](auto){return loaded;},
        [this](auto){++releases;return release_ok;},
        [this](auto const& player,auto model){check(player.player_index==5&&model==7,"setter uses captured player and exact full model");++submits;
            if(throw_submit)throw std::runtime_error("uncertain host result");return disposition;}};}
    void changed(){snapshot.actor={21,22};snapshot.model=7;}
};
void complete(PlayerTransformController& c,std::uint64_t now){c.advance(now);c.advance(now+1);c.advance(now+2);}
void success(){Fake f;PlayerTransformController c(f.hooks());check(!c.active(),"idle by default");
    c.advance(0);check(f.observations==0,"idle controller does no work");check(c.begin({7,1},0),"begin model transformation");
    check(!c.begin({8,2},0),"one outstanding request");c.advance(1);check(f.submits==1,"setter submitted exactly once");
    f.changed();c.advance(2);c.advance(3);check(c.active(),"three current-ped observations required");c.advance(4);
    check(c.result().ok&&c.result().model_changed&&!c.active()&&c.result().resources_released,"confirmed actor/model releases streaming lease");
    check(c.result().current_actor.lo==21&&c.result().original_model==4&&c.result().confirmed_model==7,"new actor reacquired; original model retained for explicit restore");
    check(!c.result().physical_controls_verified,"model readback never fabricates movement acceptance");
    check(f.requests==1&&f.submits==1&&f.releases==1,"balanced one-shot request and release");
    check(!c.begin({7,1},5),"completed correlation not resent");}
void pending(){Fake f;PlayerTransformController c(f.hooks());c.begin({7,2},0);c.advance(1);c.advance(40000);c.cancel(40001);c.recover(40002);
    check(c.active()&&c.result().submitted&&f.submits==1&&f.releases==0,"unconsumed queue retains correlation and lease without retry or rollback");
    check(c.result().message.find("keep playing")!=std::string::npos,"pending action does not pretend to freeze player");
    f.changed();complete(c,40003);check(!c.active()&&c.result().model_changed&&!c.result().ok&&c.result().cancel_requested,"late cancelled request reconciles actual model instead of retrying");}
void cancellation(){Fake f;f.loaded=false;PlayerTransformController c(f.hooks());check(c.begin({7,3},0),"streaming request");c.cancel(1);
    check(!c.active()&&f.submits==0&&f.releases==1,"pre-submit cancellation releases only model lease");
    Fake g;PlayerTransformController d(g.hooks());d.begin({7,4},0);d.advance(1,false);check(g.submits==0,"busy integration prevents submission");
    d.advance(30001,false);check(!d.active()&&g.releases==1&&g.submits==0,"unsubmitted deadline releases owned model");}
void handoff_and_observation(){Fake f;PlayerTransformController c(f.hooks());c.begin({7,5},0);f.snapshot.actor={40,41};c.advance(1);
    check(!c.active()&&f.submits==0,"actor handoff before submission aborts safely");
    Fake g;PlayerTransformController d(g.hooks());d.begin({7,6},0);d.advance(1);g.changed();g.snapshot.persona=123;complete(d,2);
    check(d.active()&&g.releases==0&&g.submits==1,"logical persona handoff cannot confirm or resend old request");
    check(d.result().after.model==7&&d.result().after.persona==123&&d.result().confirmed_model==0,"fresh physical observation survives logical mismatch without false confirmation");
    g.snapshot.persona=6;g.snapshot.gameplay_camera=false;d.advance(5);d.advance(6);check(d.active(),"new camera mode requires three agreeing reads");
    g.snapshot.gameplay_camera=true;d.advance(8);g.observe_ok=false;d.advance(9);g.observe_ok=true;d.advance(10);d.advance(11);check(d.active(),"unavailable read resets agreement");d.advance(12);check(d.result().ok,"three new stable reads after unavailable observer");}
void release_and_uncertain(){Fake f;f.release_ok=false;PlayerTransformController c(f.hooks());c.begin({7,7},0);c.advance(1);f.changed();complete(c,2);
    check(c.active()&&c.result().model_changed&&!c.result().resources_released,"release failure keeps resources pending");
    f.release_ok=true;c.recover(5);check(!c.active()&&f.submits==1,"resource retry cannot repeat setter");
    Fake g;g.throw_submit=true;PlayerTransformController d(g.hooks());d.begin({7,8},0);d.advance(1);d.advance(2);d.cancel(3);
    check(d.active()&&d.result().submitted&&g.submits==1,"exception after host submission is uncertain, never retryable");
    g.changed();complete(d,4);check(!d.active()&&g.releases==1,"uncertain submission can reconcile through actual current model");}
void gate_and_noop(){Fake f;f.available=false;PlayerTransformController c(f.hooks());check(!c.begin({7,9},0)&&f.requests==0,"unqualified adapter cannot request assets");
    f.available=true;check(c.begin({4,10},0)&&c.result().ok&&!c.active()&&f.requests==0,"already-current model is a no-op");
    check(!c.begin({0,11},0),"zero model rejected");}
void native_adapter(){
    struct Port final:NativePort {
        Entity actor{1,2};std::uint64_t model{4};bool change_on_ready{},seated{},camera{true};unsigned sets{},requests{},releases{},camera_reads{};
        std::vector<std::string> writes;
        bool available(std::string_view)const override{return true;}
        Slots call(std::string_view name,std::initializer_list<std::uint64_t> arguments)override{
            const std::vector<std::uint64_t> a(arguments);Slots out{};
            if(name=="GET_PLAYER_INDEX")return {5};
            if(name=="PLAYER_PED_ID"){std::memcpy(out.data(),&actor,sizeof(actor));return out;}
            if(name=="GET_VEHICLE_PED_IS_USING"){check(a.size()==3&&a[2]==0,"vehicle predicate preserves its three-cell contract");if(seated)return {30,31};return {};}
            if(name=="DOES_ENTITY_EXIST"||name=="IS_MODEL_VALID"||name=="IS_MODEL_A_PED")return {1};
            if(name=="VI_GET_PLAYER_CHARACTER_HASH")return {6};
            if(name=="GET_ENTITY_MODEL")return {model};
            if(name=="GET_ENTITY_COORDS"){Vec3 pos{1,2,3};std::memcpy(out.data(),&pos,sizeof(pos));return out;}
            if(name=="GET_ENTITY_HEADING")return {fslot(1)};
            if(name=="GET_ENTITY_HEALTH")return {100};
            if(name=="IS_GAMEPLAY_CAM_RENDERING"){++camera_reads;return {camera?1ull:0ull};}
            if(name=="HAS_MODEL_LOADED"){if(change_on_ready)actor={81,82};return {1};}
            if(name=="REQUEST_MODEL"){++requests;check(a.size()==2,"request keeps explicit second boolean");writes.emplace_back(name);return {};}
            if(name=="SET_MODEL_AS_NO_LONGER_NEEDED"){++releases;writes.emplace_back(name);return {};}
            if(name=="SET_PLAYER_MODEL"){++sets;check(a.size()==3&&a[0]==5&&a[1]==0x1122334455667788ull&&a[2]==0,"player setter preserves full64 model and exact three cells");model=a[1];actor={21,22};writes.emplace_back(name);return {};}
            throw std::runtime_error("Unexpected native call");
        }
    }native;
    HostApi api{};api.is_blocked=[](){return 0;};
    PlayerTransformQualification q{true,true,true,true,11};
    NativePlayerTransformPort adapter(&api,native,[&](){return q;});PlayerTransformController c(adapter.hooks());
    check(c.begin({0x1122334455667788ull,91},0),"qualified adapter begins");c.advance(1);complete(c,2);
    check(c.result().ok&&native.requests==1&&native.sets==1&&native.releases==1,"native adapter balances only its streaming request");
    check(native.writes==std::vector<std::string>{"REQUEST_MODEL","SET_PLAYER_MODEL","SET_MODEL_AS_NO_LONGER_NEEDED"},"transform never freezes, suppresses input, spawns or writes actor state");
    native.model=4;native.actor={1,2};native.change_on_ready=true;PlayerTransformController d(adapter.hooks());d.begin({0x1122334455667788ull,92},0);d.advance(1);
    check(!d.active()&&!d.result().submitted&&native.sets==1,"adapter rechecks current actor immediately before setter");
    native.change_on_ready=false;native.actor={1,2};q.camera_verified=false;native.camera_reads=0;PlayerTransformController e(adapter.hooks());e.begin({0x1122334455667788ull,93},0);
    check(native.camera_reads==0,"unqualified optional camera is never invoked");
    q.process_token=12;e.advance(1);check(e.active()&&native.releases==2,"old process streaming ownership is never released in a new process");
    q.process_token=11;e.cancel(2);check(!e.active(),"return to original process permits pre-submit resource cleanup");
    native.seated=true;PlayerTransformController seated(adapter.hooks());check(!seated.begin({0x1122334455667788ull,94},0),"on-foot guard rejects seated current player");
    native.seated=false;q.setter_verified=false;
    check(adapter.snapshot().has_value()&&adapter.observation_blocker().empty(),"snapshot authority is independent of the dormant model queue");
    check(!adapter.blocker().empty()&&adapter.hooks().submit(*adapter.snapshot(),0x1122334455667788ull)==PlayerTransformSubmission::Refused&&native.sets==1,"observation-only authority cannot dispatch the legacy setter");
    q.observation_verified=false;check(!adapter.snapshot(),"snapshot still requires its own qualified observation contracts");
}
struct RecreationFake {
    PlayerTransformSnapshot snapshot{{1,2},3,4,5,6,{10,11,12},13,100,true,true};
    Entity created{21,22};std::uint64_t now{};bool exists{true},loaded{true},qualified{true},throw_handoff{},reject_handoff{};
    SpawnTaskState task_state{SpawnTaskState::Success};unsigned requests{},creates{},pins{},unpins{},releases{},deletes{},handoffs{};
    SpawnHooks creation(){return {
        [this](SpawnKind){return qualified?std::string{}:"Unqualified creation";},
        [this]()->std::optional<SpawnOwner>{return SpawnOwner{snapshot.actor,snapshot.model,snapshot.process_token};},
        [this](auto){++requests;return true;},[this](auto){return loaded;},[this](auto){++releases;return true;},
        [](){return true;},[this](const SpawnRequest& r,std::uint64_t& task){check(r.kind==SpawnKind::Ped&&r.model==7&&r.position.x==10&&r.heading==13,"replacement creation uses captured exact model and player pose");++creates;task=100;return SpawnSubmission::Submitted;},
        [this](auto,std::uint64_t& pin){++pins;pin=101;return true;},
        [this](auto){return SpawnTaskResult{task_state,task_state==SpawnTaskState::Success?created:Entity{}};},
        [this](Entity e,auto model){return exists&&e.lo==created.lo&&e.hi==created.hi&&model==7;},
        [this](Entity e){return exists&&e.lo==created.lo&&e.hi==created.hi;},
        [this](Entity e){check(e.lo==created.lo&&e.hi==created.hi,"only addon-created replacement can be deleted");++deletes;exists=false;return true;},
        [this](auto){++unpins;return true;}
    };}
    PlayerRecreationHooks hooks(){return {
        [this](){return qualified?std::string{}:"Unqualified process";},
        [this]()->std::optional<PlayerTransformSnapshot>{return snapshot;},creation(),
        [this](const PlayerTransformSnapshot& before,Entity e){
            check(before.actor.lo==1&&before.model==4&&before.player_index==5&&e.lo==created.lo,"handoff retains exact original player and prepared actor");++handoffs;
            if(throw_handoff)throw std::runtime_error("uncertain handoff");
            if(reject_handoff)return PlayerTransformSubmission::Refused;
            snapshot.actor=created;snapshot.model=7;return PlayerTransformSubmission::Attempted;
        },[this](){return now;}
    };}
    void tick(PlayerTransformController& c,std::uint64_t value){now=value;c.advance(now);}
};
void recreation_owner_callback_window(){
    RecreationFake f;auto hooks=f.hooks();bool eligible=false;unsigned owner_checks{};
    hooks.creation.owner_tick=[&](){++owner_checks;const bool ready=eligible;eligible=false;return ready;};
    PlayerRecreationAdapter adapter(hooks);PlayerTransformController c(adapter.hooks());
    check(c.begin({7,209},0),"full recreation owner-callback regression begins");f.tick(c,0);
    check(f.creates==0&&adapter.status().creation_phase=="waiting-owner-tick","outer preparation requests exact eligible owner callback");
    eligible=true;f.tick(c,16);check(f.creates==1&&owner_checks==2,"outer model preparation forwards one-shot16ms callback without dropping it under creation throttle");
    f.tick(c,17);check(f.creates==1,"immediate ordinary callback does not repeat original creation");
    for(unsigned tick=1;tick<=6;++tick)f.tick(c,16+tick*100);
    check(c.result().ok&&c.result().resources_released&&f.handoffs==1&&f.creates==1&&f.unpins==1&&f.releases==1,"callback-window recreation completes and balances task/model references exactly once");
}
void recreation(){
    RecreationFake f;PlayerRecreationAdapter adapter(f.hooks());PlayerTransformController c(adapter.hooks());
    check(c.begin({7,201},0),"begin actual actor recreation");
    for(unsigned tick=1;tick<=6;++tick)f.tick(c,tick*100);
    check(c.result().ok&&c.result().model_changed&&!c.active(),"recreation confirms current player after original handoff");
    check(f.creates==1&&f.handoffs==1&&f.requests==1&&f.releases==1&&f.pins==1&&f.unpins==1,"one creation and handoff, balanced model and task resources");
    check(f.deletes==0,"transferred player is never routed to temporary cleanup; old game actor never deleted");
    check(!c.result().physical_controls_verified,"recreation still requires live movement acceptance");
    RecreationFake cancelled;cancelled.task_state=SpawnTaskState::Pending;PlayerRecreationAdapter ca(cancelled.hooks());PlayerTransformController cc(ca.hooks());
    cc.begin({7,202},0);cancelled.tick(cc,100);cc.cancel(101);check(cc.active(),"cancel waits for submitted creation to reconcile");
    cancelled.task_state=SpawnTaskState::Success;
    for(unsigned tick=2;tick<=7;++tick)cancelled.tick(cc,tick*100);
    check(!cc.active()&&cancelled.deletes==1&&cancelled.handoffs==0&&cancelled.releases==1&&cancelled.unpins==1,"cancelled creation deletes only owned actor and balances resources");
    RecreationFake rejected;rejected.reject_handoff=true;PlayerRecreationAdapter ra(rejected.hooks());PlayerTransformController rc(ra.hooks());rc.begin({7,203},0);
    for(unsigned tick=1;tick<=7;++tick)rejected.tick(rc,tick*100);
    check(!rc.active()&&!rc.result().ok&&rejected.deletes==1&&rejected.handoffs==1,"refused synchronous handoff cleans the temporary actor without retry");
    RecreationFake uncertain;uncertain.throw_handoff=true;PlayerRecreationAdapter ua(uncertain.hooks());PlayerTransformController uc(ua.hooks());uc.begin({7,204},0);
    for(unsigned tick=1;tick<=7;++tick)uncertain.tick(uc,tick*100);
    uc.cancel(800);uc.recover(900);
    check(uc.active()&&uc.result().submitted&&uncertain.handoffs==1&&uncertain.deletes==0,"uncertain transfer never resends or deletes a possible player");
    uncertain.snapshot.actor=uncertain.created;uncertain.snapshot.model=7;
    for(unsigned tick=10;tick<=12;++tick)uncertain.tick(uc,tick*100);
    check(!uc.active()&&uc.result().model_changed&&uncertain.deletes==0,"late confirmed handoff safely relinquishes the created actor");
    RecreationFake failed;failed.task_state=SpawnTaskState::Failed;PlayerRecreationAdapter fa(failed.hooks());PlayerTransformController fc(fa.hooks());fc.begin({7,205},0);
    for(unsigned tick=1;tick<=3;++tick)failed.tick(fc,tick*100);
    check(!fc.active()&&!fc.result().ok&&failed.handoffs==0&&failed.deletes==0&&failed.releases==1,"failed creation never invokes handoff");
    RecreationFake ready;PlayerRecreationAdapter pa(ready.hooks());auto hooks=pa.hooks();check(hooks.request_model(7),"direct preparation starts");
    for(unsigned tick=1;tick<=3;++tick){ready.now=tick*100;hooks.model_ready(7);}
    check(pa.prepared_actor().lo==ready.created.lo,"prepared actor retained before handoff");
    bool released=false;for(unsigned tick=4;tick<=8;++tick){ready.now=tick*100;released=hooks.release_model(7)||released;}
    check(released&&ready.deletes==1&&ready.handoffs==0,"cancel after preparation but before handoff deletes owned actor once");
    RecreationFake moved;PlayerRecreationAdapter ma(moved.hooks());PlayerTransformController mc(ma.hooks());mc.begin({7,206},0);moved.snapshot.position.x+=2;
    for(unsigned tick=1;tick<=8;++tick)moved.tick(mc,tick*100);
    check(!mc.active()&&!mc.result().ok&&moved.handoffs==0&&moved.deletes==1,"player pose drift refuses handoff and cleans only the owned temporary actor");
}
void repeated_recreation_transactions(){
    RecreationFake f;std::uint64_t selected=7;bool exact=true;
    auto hooks=f.hooks();
    hooks.creation.submit=[&](const SpawnRequest& r,std::uint64_t& task){check(r.model==selected&&r.position.x==f.snapshot.position.x,"repeat captures current pose and full requested model");++f.creates;task=100+f.creates;return SpawnSubmission::Submitted;};
    hooks.creation.matches=[&](Entity e,auto model){return exact&&f.exists&&e.lo==f.created.lo&&e.hi==f.created.hi&&model==selected;};
    hooks.handoff=[&](const PlayerTransformSnapshot& before,Entity candidate){check(before.actor.lo==f.snapshot.actor.lo&&before.model==f.snapshot.model&&candidate.lo==f.created.lo,"repeat handoff uses fresh current actor, not first story actor");++f.handoffs;f.snapshot.actor=candidate;f.snapshot.model=selected;return PlayerTransformSubmission::Attempted;};
    PlayerRecreationAdapter adapter(hooks);PlayerTransformController c(adapter.hooks());
    const std::uint64_t models[]{7,9,4,7,9,4};
    for(unsigned cycle=0;cycle<6;++cycle){
        selected=models[cycle];f.created={100+cycle,200+cycle};f.snapshot.position.x+=1;
        check(c.begin({selected,700+cycle},f.now),"next model transaction starts without addon restart");
        for(unsigned i=0;i<7;++i)f.tick(c,f.now+100);
        check(c.result().ok&&!c.active()&&c.result().resources_released&&c.result().confirmed_model==selected,"repeated transaction confirms and releases before next selection");
        check(!adapter.status().prepared&&!adapter.prepared_actor(),"transferred actor authority relinquished after each handoff");
    }
    check(f.handoffs==6&&f.creates==6&&f.pins==6&&f.unpins==6&&f.requests==6&&f.releases==6&&f.deletes==0,"repeat swaps balance references without deleting former game-owned players");
    selected=8;f.created={300,301};exact=false;check(c.begin({selected,800},f.now),"mismatched model preparation starts once");
    for(unsigned i=0;i<6;++i)f.tick(c,f.now+100);
    check(!c.active()&&!c.result().ok&&c.result().resources_released&&f.deletes==0&&adapter.status().creation_resources_released,"quarantined creation cannot strand outer transformation cleanup");
    exact=true;selected=9;f.created={400,401};check(c.begin({selected,801},f.now),"clean later transaction remains available after quarantined failure");
    for(unsigned i=0;i<7;++i)f.tick(c,f.now+100);
    check(c.result().ok&&f.handoffs==7&&f.creates==8&&f.unpins==8&&f.releases==8&&f.deletes==0,"later exact model succeeds once without touching quarantined world entity");
}
void recreation_permission_and_diagnostics(){
    RecreationFake f;f.task_state=SpawnTaskState::Pending;PlayerRecreationAdapter adapter(f.hooks());PlayerTransformController c(adapter.hooks());
    check(c.begin({7,301},0),"permission reconciliation begins");f.tick(c,100);
    check(adapter.status().creation_submitted&&f.creates==1,"internal status exposes actual submitted task");
    f.task_state=SpawnTaskState::Success;
    for(unsigned i=2;i<=4;++i){f.now=i*100;c.advance(f.now,false);}
    const auto status=adapter.status();
    check(!status.creation_busy&&status.creation_resources_released&&f.releases==1&&f.unpins==1,"lease loss still reconciles existing creation resources");
    check(f.handoffs==0&&c.active()&&!c.result().submitted,"read-only reconciliation cannot hand off the player");
    const auto before=f.creates;adapter.status();check(f.creates==before&&f.handoffs==0,"diagnostic accessor does no work");
    f.now=500;check(c.continue_pending(f.now),"explicit same-intent continuation accepted");
    f.tick(c,600);f.tick(c,700);f.tick(c,800);
    check(c.result().ok&&f.creates==1&&f.handoffs==1&&c.result().correlation==301,"same correlation completes once without a second creation");
    check(!c.continue_pending(900),"completed correlation cannot continue or resend");
    RecreationFake moved;PlayerRecreationAdapter ma(moved.hooks());PlayerTransformController mc(ma.hooks());mc.begin({7,302},0);moved.snapshot.position.x+=2;
    for(unsigned i=1;i<=8;++i)moved.tick(mc,i*100);
    check(ma.status().handoff_stage=="pose-moved"&&ma.status().pose_drift_squared==4,"exact pose refusal remains observable after cleanup");
    check(mc.result().message.find("one metre")!=std::string::npos&&moved.handoffs==0,"specific refusal reaches controller result");
    RecreationFake expired;PlayerRecreationAdapter ea(expired.hooks());PlayerTransformController ec(ea.hooks());ec.begin({7,303},0);
    expired.now=30001;ec.continue_pending(expired.now);
    check(!ec.active()&&expired.creates==0&&expired.handoffs==0,"explicit continuation never resets the original preparation deadline");
}
void optional_candidate_kind(){
    struct Port final:NativePort{
        bool present{true},ped{true};unsigned calls{};
        bool available(std::string_view name)const override{return present&&name=="IS_ENTITY_A_PED";}
        Slots call(std::string_view name,std::initializer_list<std::uint64_t> cells)override{
            check(name=="IS_ENTITY_A_PED"&&std::vector<std::uint64_t>(cells)==std::vector<std::uint64_t>{1,2},"kind predicate receives exact two GUID cells");++calls;return {ped?1ull:0ull};}
    }port;
    auto kind=observe_player_candidate_kind(port,{1,2},false);check(!kind.observed&&port.calls==0,"no unqualified kind predicate call");
    kind=observe_player_candidate_kind(port,{1,2},true);check(kind.observed&&kind.is_ped&&port.calls==1,"qualified predicate observes exact candidate");
    port.ped=false;kind=observe_player_candidate_kind(port,{1,2},true);check(kind.observed&&!kind.is_ped,"negative kind read remains a negative result");
    port.present=false;kind=observe_player_candidate_kind(port,{1,2},true);check(!kind.observed&&port.calls==2,"missing optional binding cannot fake observed kind");
}
void deferred_continuation(){
    Fake f;PlayerTransformController c(f.hooks());check(!c.request_continuation(0),"idle continuation refused without hooks");
    c.begin({7,401},0);const auto observations=f.observations,requests=f.requests,releases=f.releases;
    check(c.request_continuation(100)&&c.continuation_requested(),"UI records accepted continuation intent");
    check(c.request_continuation(200)&&f.observations==observations&&f.requests==requests&&f.releases==releases&&f.submits==0,"repeated intent performs no reads, preparation, release or mutation");
    c.advance(201,false);check(c.continuation_requested()&&f.submits==0,"deferred intent does not bypass gameplay permission");
    c.advance(202,true);check(!c.continuation_requested()&&f.submits==1&&c.result().correlation==401,"normal owning tick consumes intent and submits original correlation once");
    check(c.request_continuation(203),"submitted correlation may request observation continuation");c.advance(204,true);check(f.submits==1,"continuation cannot resend attempted handoff");
    check(!c.request_continuation(30202),"submission deadline is not extended by continuation requests");
    Fake cancelled;cancelled.release_ok=false;PlayerTransformController d(cancelled.hooks());d.begin({7,402},0);d.request_continuation(1);d.cancel(2);
    check(!d.continuation_requested()&&!d.request_continuation(3)&&d.active(),"cancellation/releasing clears and refuses deferred continuation");
    Fake expired;PlayerTransformController e(expired.hooks());e.begin({7,403},0);check(!e.request_continuation(30000)&&expired.submits==0,"preparation deadline checked without advancing controller");
}
void fresh_candidate_pose(){
    struct Port:NativePort{
        Entity actor{1,2},candidate{21,22};Vec3 candidate_position{};bool fault{};unsigned moves{},old_actor_writes{};std::vector<std::uint64_t> cells;
        bool available(std::string_view)const override{return true;}
        Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            const std::vector<std::uint64_t>a(args);Slots out{};
            if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
            else if(name=="GET_PLAYER_INDEX")out[0]=5;
            else if(name=="DOES_ENTITY_EXIST")out[0]=1;
            else if(name=="GET_ENTITY_MODEL")out[0]=7;
            else if(name=="GET_ENTITY_COORDS")std::memcpy(out.data(),&candidate_position,sizeof(candidate_position));
            else if(name=="SET_ENTITY_COORDS_NO_OFFSET"){
                ++moves;if(a[0]==actor.lo&&a[1]==actor.hi)++old_actor_writes;cells=a;
                if(fault)throw std::runtime_error("uncertain alignment");
                candidate_position={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};
            }else throw std::runtime_error("unexpected candidate native");
            return out;
        }
    }p;
    PlayerTransformQualification q{};q.process_verified=q.observation_verified=true;q.process_token=3;
    NativePlayerCandidatePose align(p,[&]{return q;});PlayerTransformSnapshot current{{1,2},3,4,5,0,{20,21,22},23,100,true,true};
    check(align.prepare(current,p.candidate,7,0).state==PlayerCandidatePoseState::Refused&&p.moves==0,"candidate relocation requires exact motion proof");
    q.motion_verified=true;check(align.prepare(current,p.candidate,7,1).state==PlayerCandidatePoseState::Pending&&p.moves==1,"candidate anchors once at fresh current position");
    check(p.cells==std::vector<std::uint64_t>{21,22,xy_slot(current.position),fslot(22),1,0,0,fslot(-1.f)}&&p.old_actor_writes==0,"only exact owned candidate receives qualified eight-cell no-offset movement");
    check(align.prepare(current,p.candidate,7,2).state==PlayerCandidatePoseState::Pending&&align.prepare(current,p.candidate,7,3).state==PlayerCandidatePoseState::Pending,"candidate alignment needs three fresh readbacks");
    const auto ready=align.prepare(current,p.candidate,7,4);check(ready.state==PlayerCandidatePoseState::Ready&&ready.anchor.position.x==20&&p.moves==1,"verified fresh anchor returned without a second coordinate write");
    align.reset();p.fault=true;check(align.prepare(current,p.candidate,7,5).state==PlayerCandidatePoseState::Unknown,"candidate setter exception retains uncertain result");p.fault=false;
    check(align.prepare(current,p.candidate,7,6).state==PlayerCandidatePoseState::Unknown&&p.moves==2,"uncertain alignment is never resent");
    align.reset();align.prepare(current,p.candidate,7,7);auto moved=current;moved.position.x+=2;
    check(align.prepare(moved,p.candidate,7,8).state==PlayerCandidatePoseState::Refused,"one-metre guard remains relative to fresh verified anchor");
    align.reset();align.prepare(current,p.candidate,7,9);check(align.prepare(current,p.candidate,7,1509).state==PlayerCandidatePoseState::Refused,"candidate alignment has bounded deadline");
    align.reset();check(align.prepare(current,current.actor,7,1510).state==PlayerCandidatePoseState::Refused&&p.old_actor_writes==0,"existing story/current actor can never be repositioned");
}
void reanchor_before_handoff(){
    RecreationFake f;unsigned alignments{};auto h=f.hooks();
    h.prepare_candidate_pose=[&](const auto& current,Entity candidate,auto model,auto){++alignments;check(candidate.lo==f.created.lo&&model==7,"reanchor hook receives exact created candidate");return PlayerCandidatePoseResult{alignments<3?PlayerCandidatePoseState::Pending:PlayerCandidatePoseState::Ready,current,"synthetic position confirmation"};};
    PlayerRecreationAdapter adapter(h);PlayerTransformController c(adapter.hooks());c.begin({7,690},0);f.snapshot.position.x+=2;
    for(unsigned i=1;i<=10;++i)f.tick(c,i*100);
    check(c.result().ok&&f.handoffs==1&&f.creates==1&&alignments==3,"fresh verified candidate anchor handles player settling without loosening original pose guard");
}
void animal_camera_completion(){
    Fake f;f.snapshot.persona=0;auto h=f.hooks();h.owned_confirmation_required=true;
    h.confirm_owned_player=[](auto const& before,auto const& after,auto model){return before.process_token==after.process_token&&before.player_index==after.player_index&&after.actor.lo==21&&after.actor.hi==22&&after.model==model;};
    PlayerTransformController c(h);c.begin({7,601},0);c.advance(1);f.changed();f.snapshot.gameplay_camera=false;
    c.advance(2);f.snapshot.gameplay_camera=true;c.advance(3);f.snapshot.gameplay_camera=false;c.advance(4);c.advance(5);
    check(c.active(),"changing animal camera cannot count as three agreeing states");c.advance(6);
    check(c.result().ok&&c.result().owned_player_confirmed&&c.result().agreeing_reads==3&&!c.result().camera_matches_before,"stable controlled animal completes with its own camera mode");
    check(!c.result().story_identity_preserved&&!c.result().physical_controls_verified&&f.submits==1,"zero persona and physical attack/movement remain unverified");
}
void owned_persona_completion(){
    Fake f;bool qualified=true,positive_handoff=true,player=true;auto hooks=f.hooks();hooks.owned_confirmation_required=true;
    hooks.confirm_owned_player=[&](auto const& before,auto const& current,auto model){return qualified&&positive_handoff&&player&&before.process_token==current.process_token&&current.player_index==before.player_index&&current.actor.lo==21&&current.actor.hi==22&&current.model==model;};
    PlayerTransformController c(hooks);c.begin({7,501},0);c.advance(1);f.changed();f.snapshot.persona=0;
    c.advance(2);f.snapshot.persona=8;c.advance(3);f.snapshot.persona=0;c.advance(4);c.advance(5);
    check(c.active(),"persona observations must agree three times for exact owned actor");c.advance(6);
    check(c.result().ok&&!c.active()&&c.result().persona_changed&&!c.result().story_identity_preserved&&f.submits==1,"positive owned physical recreation completes with stable zero persona without claiming story preservation");
    Fake unrelated;auto h=unrelated.hooks();h.owned_confirmation_required=true;h.confirm_owned_player=hooks.confirm_owned_player;PlayerTransformController d(h);d.begin({7,502},0);d.advance(1);unrelated.changed();unrelated.snapshot.actor={31,32};unrelated.snapshot.persona=0;complete(d,2);
    check(d.active()&&!d.result().model_changed,"unrelated actor cannot borrow prepared actor authority");
    unrelated.snapshot.actor={21,22};qualified=false;complete(d,5);check(d.active(),"missing player predicate qualification cannot authorize persona change");qualified=true;positive_handoff=false;complete(d,8);check(d.active(),"uncertain or zero handoff result cannot authorize persona change");positive_handoff=true;player=false;complete(d,11);check(d.active(),"non-player candidate cannot complete recreation");player=true;unrelated.snapshot.gameplay_camera=false;d.advance(14);d.advance(15);check(d.active(),"owned player completion requires stable new camera state");
    unrelated.snapshot.gameplay_camera=true;complete(d,17);check(d.result().ok&&unrelated.submits==1,"same original operation reconciles once when exact guards become true");
}
}
int main(){try{success();pending();cancellation();handoff_and_observation();release_and_uncertain();gate_and_noop();native_adapter();recreation_owner_callback_window();recreation();recreation_permission_and_diagnostics();repeated_recreation_transactions();optional_candidate_kind();deferred_continuation();owned_persona_completion();animal_camera_completion();fresh_candidate_pose();reanchor_before_handoff();std::cout<<checks<<" player transform checks passed\n";return 0;}catch(std::exception const& e){std::cerr<<e.what()<<'\n';return 1;}}
