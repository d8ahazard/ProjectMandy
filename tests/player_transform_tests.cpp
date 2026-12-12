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
        Entity actor{1,2},candidate{21,22};Vec3 candidate_position{};bool setter_available{},apply_move{true};unsigned moves{},old_actor_writes{},position_reads{},pairs{};
        std::string failed_read;NativeCallState failure_state{NativeCallState::Failed},move_state{NativeCallState::Returned};std::function<void()> on_move;
        bool available(std::string_view name)const override{return name!="SET_ENTITY_COORDS_NO_OFFSET"||setter_available;}
        NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            auto result=NativePort::checked_call(name,args);if(name==failed_read)result.state=failure_state;if(name=="SET_ENTITY_COORDS_NO_OFFSET")result.state=move_state;return result;
        }
        Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            const std::vector<std::uint64_t>a(args);Slots out{};
            if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
            else if(name=="GET_PLAYER_INDEX")out[0]=5;
            else if(name=="DOES_ENTITY_EXIST")out[0]=1;
            else if(name=="GET_ENTITY_MODEL")out[0]=a[0]==actor.lo&&a[1]==actor.hi?4:7;
            else if(name=="SET_ENTITY_NO_COLLISION_ENTITY"){
                ++pairs;check(a.size()==5&&a[0]==candidate.lo&&a[1]==candidate.hi&&a[2]==actor.lo&&a[3]==actor.hi&&a[4]==1,
                    "candidate alignment uses exact full-GUID pair and temporary true only, never persistent false");
            }
            else if(name=="GET_ENTITY_COORDS"){++position_reads;std::memcpy(out.data(),&candidate_position,sizeof(candidate_position));}
            else if(name=="SET_ENTITY_COORDS_NO_OFFSET"){
                ++moves;if(a[0]==actor.lo&&a[1]==actor.hi)++old_actor_writes;
                check(a.size()==8&&a[0]==candidate.lo&&a[1]==candidate.hi&&a[4]==1&&a[5]==0&&a[6]==0&&float_value(a[7])==-1.f,"one correction uses exact eight-cell root-pose contract, existing option bits and owned full GUID");
                if(apply_move)candidate_position={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};
                if(on_move)on_move();
            }else throw std::runtime_error("unexpected candidate native");
            return out;
        }
    }p;
    PlayerTransformQualification q{};q.process_verified=q.observation_verified=true;q.process_token=3;std::uint64_t clock{};
    NativePlayerCandidatePose align(p,[&]{return q;},[&]{return clock;});PlayerTransformSnapshot current{{1,2},3,4,5,0,{20,21,22},23,100,true,true};
    check(align.prepare(current,p.candidate,7,0).state==PlayerCandidatePoseState::Refused&&p.moves==0,"read-only pose checks preserve existing exact qualification gate");
    q.motion_verified=true;p.candidate_position=current.position;
    check(align.prepare(current,p.candidate,7,1).state==PlayerCandidatePoseState::Pending&&p.moves==0,"matching creation pose begins confirmation without requiring or calling setter");
    align.reset();p.setter_available=true;p.position_reads=0;
    check(align.prepare(current,p.candidate,7,1).state==PlayerCandidatePoseState::Pending&&p.moves==0,"matching pose never invokes available coordinate setter");
    check(align.prepare(current,p.candidate,7,2).state==PlayerCandidatePoseState::Pending,"two matching readbacks cannot authorize handoff");
    const auto ready=align.prepare(current,p.candidate,7,3);check(ready.state==PlayerCandidatePoseState::Ready&&ready.anchor.position.x==20&&p.moves==0&&p.position_reads==3,"three fresh read-only observations confirm pose with zero writes to either actor");
    align.reset();p.candidate_position.x+=2;const auto mismatch=align.prepare(current,p.candidate,7,4);
    check(mismatch.state==PlayerCandidatePoseState::Pending&&p.moves==0&&mismatch.message.find("candidate=(22.000,21.000,22.000)")!=std::string::npos&&mismatch.message.find("delta_m=2.000")!=std::string::npos,"position mismatch waits bounded settling and reports actual coordinates and distance");p.candidate_position=current.position;
    for(const auto name:{"DOES_ENTITY_EXIST","GET_ENTITY_MODEL","PLAYER_PED_ID","GET_PLAYER_INDEX","GET_ENTITY_COORDS"}){
        align.reset();p.failed_read=name;check(align.prepare(current,p.candidate,7,5).state==PlayerCandidatePoseState::Refused&&p.moves==0,"failed identity or position native cannot advance pose confirmation despite usable return slots");
    }
    p.failed_read.clear();
    align.reset();align.prepare(current,p.candidate,7,7);auto moved=current;moved.position.x+=2;
    check(align.prepare(moved,p.candidate,7,8).state==PlayerCandidatePoseState::Refused&&p.moves==0,"one-metre player-anchor guard refuses without repositioning");
    align.reset();align.prepare(current,p.candidate,7,7);moved=current;moved.position.x+=.75f;
    check(align.prepare(moved,p.candidate,7,8).state==PlayerCandidatePoseState::Pending&&p.moves==0,"half-metre mismatch remains pending without loosening readiness tolerance");
    align.reset();align.prepare(current,p.candidate,7,9);check(align.prepare(current,p.candidate,7,1509).state==PlayerCandidatePoseState::Refused,"candidate alignment has bounded deadline");
    align.reset();check(align.prepare(current,current.actor,7,1510).state==PlayerCandidatePoseState::Refused&&p.old_actor_writes==0,"existing story/current actor can never be repositioned");
    align.reset();align.prepare(current,p.candidate,7,1511);p.actor.lo++;
    check(align.prepare(current,p.candidate,7,1512).state==PlayerCandidatePoseState::Refused&&p.moves==0,"fresh player identity changes block handoff without coordinate mutation");p.actor=current.actor;
    const auto mismatch_at=[&](std::uint64_t now){clock=now;p.candidate_position={current.position.x+2,current.position.y,current.position.z};};
    align.reset();mismatch_at(2000);align.prepare(current,p.candidate,7,2000);align.prepare(current,p.candidate,7,2001);align.prepare(current,p.candidate,7,2002);
    check(p.moves==0,"motion and available setter never authorize correction without exact temporary collision-pair qualification");
    q.candidate_move_verified=true;align.reset();mismatch_at(2500);const auto prior_pairs=p.pairs;
    align.prepare(current,p.candidate,7,2500);align.prepare(current,p.candidate,7,2501);align.prepare(current,p.candidate,7,2502);
    check(p.moves==0&&p.pairs==prior_pairs,"bounded navigation alone cannot repair an overlapping candidate without proven temporary pair qualification");
    q.candidate_move_verified=false;q.candidate_pair_verified=true;align.reset();mismatch_at(3000);align.prepare(current,p.candidate,7,3000);align.prepare(current,p.candidate,7,3001);
    check(p.moves==0,"correction waits three stable initialization observations");
    const auto correction=align.prepare(current,p.candidate,7,3002);
    check(correction.state==PlayerCandidatePoseState::Pending&&p.moves==1&&correction.message.find("stage=coordinate-returned")!=std::string::npos&&align.cleanup_ready(),"exact root correction requires its motion proof, not legacy nine-cell qualification");
    check(align.prepare(current,p.candidate,7,3003).state==PlayerCandidatePoseState::Pending&&align.prepare(current,p.candidate,7,3004).state==PlayerCandidatePoseState::Pending&&align.prepare(current,p.candidate,7,3005).state==PlayerCandidatePoseState::Ready&&p.moves==1&&p.old_actor_writes==0,"three post-correction observations authorize handoff without old actor writes or repeat");
    align.reset();mismatch_at(4000);p.apply_move=false;p.move_state=NativeCallState::NotSubmitted;
    align.prepare(current,p.candidate,7,4000);align.prepare(current,p.candidate,7,4001);const auto denied=align.prepare(current,p.candidate,7,4002);
    check(denied.state==PlayerCandidatePoseState::Refused&&p.moves==2&&align.cleanup_ready(),"not-submitted correction is terminal and permits safe owned cleanup");
    align.reset();mismatch_at(5000);p.move_state=NativeCallState::Deferred;p.on_move=[&]{clock=6000;};
    align.prepare(current,p.candidate,7,5000);align.prepare(current,p.candidate,7,5001);align.prepare(current,p.candidate,7,5002);
    check(p.moves==3&&!align.cleanup_ready(),"Deferred root-pose move is unknown and retains candidate ownership");
    p.candidate_position=current.position;clock=9499;
    check(align.prepare(current,p.candidate,7,9499).state==PlayerCandidatePoseState::Unknown&&!align.cleanup_ready()&&p.moves==3,"matching coordinates cannot authorize a nonreturned root-pose operation");
    q.candidate_move_verified=true;clock=9500;check(!align.cleanup_ready(),"legacy nine-cell deferred qualification cannot authorize root-pose cleanup");
    check(align.prepare(current,p.candidate,7,20000).state==PlayerCandidatePoseState::Unknown&&!align.cleanup_ready()&&p.moves==3,"no borrowed3500ms or arbitrary wall-clock expiry permits handoff deletion or replay");
    p.on_move={};align.reset();mismatch_at(12000);p.move_state=NativeCallState::Failed;
    align.prepare(current,p.candidate,7,12000);align.prepare(current,p.candidate,7,12001);const auto unknown=align.prepare(current,p.candidate,7,12002);
    p.candidate_position=current.position;clock=20000;
    check(unknown.state==PlayerCandidatePoseState::Unknown&&align.prepare(current,p.candidate,7,20000).state==PlayerCandidatePoseState::Unknown&&!align.cleanup_ready()&&p.moves==4,"unknown correction never permits replay, handoff or unsafe cancellation even with matching later coordinates");
    align.reset();mismatch_at(21000);p.move_state=NativeCallState::Returned;p.apply_move=false;
    align.prepare(current,p.candidate,7,21000);align.prepare(current,p.candidate,7,21001);align.prepare(current,p.candidate,7,21002);
    check(align.prepare(current,p.candidate,7,22502).state==PlayerCandidatePoseState::Refused&&p.moves==5&&align.cleanup_ready(),"returned correction without strict readback times out, never repeats, cleanup safe");
}
void candidate_pose_cleanup_ownership(){
    RecreationFake f;auto h=f.hooks();bool safe{};
    h.prepare_candidate_pose=[](const auto&,Entity,auto,auto){return PlayerCandidatePoseResult{PlayerCandidatePoseState::Unknown,{},"synthetic uncertain coordinate correction"};};
    h.candidate_pose_cleanup_ready=[&]{return safe;};PlayerRecreationAdapter adapter(h);PlayerTransformController c(adapter.hooks());
    c.begin({7,700},0);for(unsigned i=0;i<9;++i)f.tick(c,i*100);
    c.cancel(901);f.tick(c,1000);f.tick(c,1100);
    check(c.active()&&f.deletes==0&&f.handoffs==0,"outer cancellation cannot delete candidate retained by uncertain coordinate operation");
    safe=true;for(unsigned i=12;i<18;++i)f.tick(c,i*100);
    check(!c.active()&&f.deletes==1&&f.handoffs==0&&c.result().resources_released,"acknowledged safe candidate cleanup completes existing cancellation without another creation or handoff");
}
void candidate_temporary_pair(){
    struct Port final:NativePort{
        Entity actor{1,2},candidate{21,22};Vec3 point{20,21,22.881f};
        unsigned pairs{},moves{},persistent_calls{},freeze_calls{};bool refreshed{},suppressed{};
        NativeCallState pair_status{NativeCallState::Returned};
        bool available(std::string_view)const override{return true;}
        NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            auto out=NativePort::checked_call(name,args);if(name=="SET_ENTITY_NO_COLLISION_ENTITY")out.state=pair_status;return out;
        }
        Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            const std::vector<std::uint64_t>a(args);Slots out{};
            if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
            else if(name=="GET_PLAYER_INDEX")out[0]=5;
            else if(name=="DOES_ENTITY_EXIST")out[0]=1;
            else if(name=="GET_ENTITY_MODEL")out[0]=a[0]==actor.lo&&a[1]==actor.hi?4:7;
            else if(name=="GET_ENTITY_COORDS")std::memcpy(out.data(),&point,sizeof(point));
            else if(name=="SET_ENTITY_NO_COLLISION_ENTITY"){
                ++pairs;if(a.size()==5&&a[4]==0)++persistent_calls;
                check(a.size()==5&&a[0]==candidate.lo&&a[1]==candidate.hi&&a[2]==actor.lo&&a[3]==actor.hi&&a[4]==1,
                    "only the owned candidate/current-player full GUIDs receive temporary pair flagtrue");
                refreshed=suppressed=true;
            }else if(name=="SET_ENTITY_COORDS_NO_OFFSET"){
                ++moves;check(suppressed,"one candidate correction follows temporary collision-pair acquisition");
                check(a.size()==8&&a[0]==candidate.lo&&a[1]==candidate.hi&&a[4]==1&&a[5]==0&&a[6]==0&&float_value(a[7])==-1.f,"candidate root repair never uses the radius-adding nine-cell setter or repositions the story player");
                point={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};
            }else if(name=="FREEZE_ENTITY_POSITION"||name=="SET_ENTITY_COLLISION")++freeze_calls;
            else throw std::runtime_error("unexpected candidate pair native");
            return out;
        }
        // Invented engine fixture models the independently fingerprinted
        // flag2 consumer: retain+clear refreshed, remove when not refreshed.
        void update(){if(!refreshed)suppressed=false;refreshed=false;}
    }p;
    PlayerTransformQualification q{};q.process_verified=q.observation_verified=q.motion_verified=q.candidate_move_verified=q.candidate_pair_verified=true;q.process_token=3;
    std::uint64_t clock{};NativePlayerCandidatePose align(p,[&]{return q;},[&]{return clock;});
    PlayerTransformSnapshot current{{1,2},3,4,5,0,{20,21,22},23,100,true,true};
    for(unsigned tick=0;tick<3;++tick){clock=tick*100;p.update();check(align.prepare(current,p.candidate,7,clock).state==PlayerCandidatePoseState::Pending,"temporary pair renews while candidate settles");}
    check(p.moves==1&&p.pairs==3&&p.point.z==current.position.z&&p.point.x==current.position.x&&p.point.y==current.position.y,
        "stable candidate with matching XY and model-radius Z error receives exactly one unmodified root-position correction");
    PlayerCandidatePoseResult ready;
    for(unsigned tick=3;tick<6;++tick){clock=tick*100;p.update();ready=align.prepare(current,p.candidate,7,clock);}
    check(ready.state==PlayerCandidatePoseState::Ready&&p.moves==1&&p.pairs==6,"strict three fresh pose reads authorize handoff after one correction");
    const auto count=p.pairs;p.update();p.update();
    check(!p.suppressed&&!p.refreshed,"temporary pair expires after an unrefreshed engine update without a restoration setter");
    current.actor=p.candidate;
    check(align.prepare(current,p.candidate,7,600).state==PlayerCandidatePoseState::Refused&&p.pairs==count,
        "completed alignment never renews pair on the newly handed-off player");
    check(p.persistent_calls==0&&p.freeze_calls==0&&align.cleanup_ready(),"normal completion owns no persistent collision or freeze state");

    current.actor=p.actor;align.reset();p.point=current.position;p.pair_status=NativeCallState::Failed;clock=1000;
    const auto uncertain=align.prepare(current,p.candidate,7,clock);const auto attempts=p.pairs;
    check(uncertain.state==PlayerCandidatePoseState::Unknown&&!align.cleanup_ready(),"unknown pair invocation retains candidate lifetime; no guessed cleanup");
    check(align.prepare(current,p.candidate,7,1100).state==PlayerCandidatePoseState::Unknown&&p.pairs==attempts,
        "unknown temporary request is not renewed or replayed and cannot authorize handoff");
    p.update();p.update();check(!p.suppressed,"unknown fixture's actual temporary effect still self-expires; readback is not deletion authority");

    align.reset();p.pair_status=NativeCallState::Returned;p.point=current.position;clock=2000;
    align.prepare(current,p.candidate,7,clock);const auto before_handoff=p.pairs;auto changed=current;changed.model^=1;
    check(align.prepare(changed,p.candidate,7,2100).state==PlayerCandidatePoseState::Refused&&p.pairs==before_handoff,
        "fresh player model disagreement refuses before any new pair request");
    p.update();p.update();check(!p.suppressed&&align.cleanup_ready(),"failed pre-handoff validation needs no persistent-state restoration");

    align.reset();p.point=current.position;clock=3000;align.prepare(current,p.candidate,7,clock);const auto before_expiry=p.pairs;
    check(align.prepare(current,p.candidate,7,4500).state==PlayerCandidatePoseState::Refused&&p.pairs==before_expiry,
        "expired alignment deadline prevents further pair refresh or native mutation");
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
void scheduled_refusal_reconciliation(){
    Fake f;bool refused=false;auto hooks=f.hooks();hooks.submission_refused=[&]{return refused;};PlayerTransformController c(hooks);
    c.begin({7,800},0);c.advance(1);refused=true;c.advance(2);check(!c.active()&&!c.result().ok&&!c.result().submitted&&f.submits==1&&f.releases==1,"explicit scheduler no-invocation refusal releases only the unadopted candidate");
    Fake g;auto h=g.hooks();h.submission_refused=[]{return true;};PlayerTransformController conflicting(h);conflicting.begin({7,801},0);conflicting.advance(1);g.changed();conflicting.advance(2);
    check(conflicting.active()&&g.releases==0&&g.submits==1,"contradictory current actor cannot turn a refusal receipt into deletion authority");
}
void scheduled_handoff_client(){
    using State=PlayerHandoffScheduleState;unsigned submitted{},polled{};bool ready=true,throw_submit=false;PlayerHandoffScheduleReceipt answer;
    auto receipt=[&](const PlayerHandoffScheduleRequest& r,State state){PlayerHandoffScheduleReceipt x;x.process_token=r.process_token;x.correlation=r.correlation;x.state=state;return x;};
    PlayerHandoffScheduleClient client({[&]{return ready;},[&](const auto& r)->std::optional<PlayerHandoffScheduleReceipt>{++submitted;if(throw_submit)throw std::runtime_error("uncertain enqueue");return receipt(r,State::Pending);},[&](auto process,auto correlation)->std::optional<PlayerHandoffScheduleReceipt>{++polled;check(process==3&&correlation==answer.correlation-1,"poll retains original captured process/correlation");return answer;}});
    PlayerHandoffScheduleRequest request;request.process_token=3;request.correlation=10;request.expected_actor={1,2};request.expected_model=4;request.expected_index=5;request.target={7,8};request.target_model=9;
    check(sizeof(request)==96&&offsetof(PlayerHandoffScheduleRequest,target_persona)==92,"explicit target-persona occupies former padding without ABI size drift");
    auto invalid=request;invalid.target_persona=123;check(!client.submit(invalid)&&submitted==0,"arbitrary target persona cannot bypass owned-candidate pose checks");
    ready=false;check(!client.submit(request)&&!submitted,"missing scheduler capability never invokes enqueue");ready=true;
    check(client.submit(request)&&submitted==1&&client.pending()&&client.receipt().state==State::Pending,"enqueue submits exactly once and remains pending");
    answer=receipt(request,State::Returned);answer.correlation++;answer.value=1;client.poll();check(client.pending(),"another correlation cannot satisfy the captured handoff");
    request.correlation++;check(!client.submit(request)&&submitted==1,"pending operation prevents any second submission");
    // Use an independent host for late completion and unknown transport cases.
    unsigned sends{},reads{};std::optional<PlayerHandoffScheduleReceipt> next;
    PlayerHandoffScheduleClient late({[]{return true;},[&](const auto&)->std::optional<PlayerHandoffScheduleReceipt>{++sends;throw std::runtime_error("reply lost after queueing");},[&](auto,auto)->std::optional<PlayerHandoffScheduleReceipt>{++reads;return next;}});
    check(late.submit(request)&&late.receipt().state==State::Unknown&&late.pending(),"lost enqueue reply is unknown, never permission to resend");
    auto newer=request;newer.correlation++;check(!late.submit(newer)&&sends==1,"unknown outcome prohibits even a new-correlation replay");
    next=receipt(request,State::Returned);next->value=2;late.poll();check(late.pending(),"malformed boolean outcome cannot complete");
    next->value=1;late.poll();check(!late.pending()&&late.receipt().state==State::Returned&&sends==1&&reads==2,"late exact receipt completes by polling only");
    check(!late.submit(request)&&!late.submit(PlayerHandoffScheduleRequest{})&&sends==1,"completed and malformed correlations never replay");
    unsigned refusals{};PlayerHandoffScheduleClient refuse({[]{return true;},[&](const auto& r)->std::optional<PlayerHandoffScheduleReceipt>{++refusals;return receipt(r,State::Refused);},[](auto,auto){return std::optional<PlayerHandoffScheduleReceipt>{};}});
    check(refuse.submit(request)&&!refuse.pending()&&refuse.receipt().state==State::Refused,"explicit not-invoked refusal is terminal");check(!refuse.submit(request)&&refuse.submit(newer)&&refusals==2,"refusal cannot replay but allows later independent operation");
    check(next_player_handoff_correlation(1000)<next_player_handoff_correlation(1000),"shared process correlations strictly increase within one clock tick");
}
void original_body_native_identity(){
    struct Port:NativePort{
        Entity player{1,2},persistent{81,82},registered{1,2};bool exists{true},registered_pointer{true};std::uint64_t model{44},hp{100};std::uint32_t persona{0xd058819fu};unsigned mutations{};
        bool available(std::string_view)const override{return true;}
        bool checked_calls_available()const override{return true;}
        NativeCallResult checked_call(std::string_view n,std::initializer_list<std::uint64_t> a)override{NativeCallResult r;r.values=call(n,a);r.state=NativeCallState::Returned;return r;}
        Slots call(std::string_view n,std::initializer_list<std::uint64_t>)override{Slots r{};
            if(n=="PLAYER_PED_ID")std::memcpy(r.data(),&player,sizeof(player));
            else if(n=="GET_PLAYER_INDEX")r[0]=5;
            else if(n=="VI_GET_PLAYER_CHARACTER_HASH"||n=="VI_GET_PERSCHAR_CHARACTER_HASH")r[0]=persona;
            else if(n=="VI_GET_PERSISTENT_CHARACTER")std::memcpy(r.data(),&persistent,sizeof(persistent));
            else if(n=="_GET_PERSCHAR_PED_INDEX")std::memcpy(r.data(),&registered,sizeof(registered));
            else if(n=="_IS_PERSISTENT_CHARACTER_VALID"||n=="IS_ENTITY_A_PED")r[0]=1;
            else if(n=="DOES_ENTITY_EXIST")r[0]=exists;
            else if(n=="GET_ENTITY_MODEL")r[0]=model;
            else if(n=="GET_ENTITY_HEALTH")r[0]=hp;
            else if(n=="GET_ENTITY_COORDS"){Vec3 pos{1,2,3};std::memcpy(r.data(),&pos,sizeof(pos));}
            else if(n=="GET_ENTITY_HEADING")r[0]=fslot(0);
            else if(n=="GET_VEHICLE_PED_IS_USING"){}
            else {++mutations;throw std::runtime_error("No game mutation allowed in anchor qualification fixture");}
            return r;
        }
    }port;
    HostApi api{};api.is_blocked=[](){return 0;};api.entity_ptr=[](const Entity*)->void*{return reinterpret_cast<void*>(0x12340000);};
    PlayerTransformQualification q{};q.process_verified=q.observation_verified=q.story_identity_verified=true;q.process_token=3;
    NativePlayerRecreationPort native(&api,port,{},[]{return 0ull;},[&]{return q;},[]{return SpawnHostQualification{};});auto hooks=native.hooks();
    check(!hooks.request_model(99)&&native.original_player().has_value(),"read-only canonical anchor is captured even though unqualified creation refuses mutation");
    check(native.original_available()&&native.original_player()->persona==0xd058819fu&&port.mutations==0,"canonical registration binds first fullGUID/model/persona without mutation");
    port.registered.hi=99;check(!native.original_available(),"persistent registration cannot retarget return to a duplicate same-model actor");port.registered.hi=2;
    port.persistent.hi=99;check(!native.original_available(),"persistent reference generation cannot change");port.persistent.hi=82;
    port.model=45;check(!native.original_available(),"original model identity cannot silently refresh");port.model=44;
    port.hp=0;check(!native.original_available(),"dead original cannot authorize return");port.hp=100;
    q.story_identity_verified=false;check(!native.original_available(),"fresh story contract qualification required every time");q.story_identity_verified=true;
    port.exists=false;check(!native.original_available(),"retired original is refused, never recreated");port.exists=true;
    check(native.original_available()&&port.mutations==0,"restored exact evidence may be observed again without an operation replay");
}
void exact_original_body_return(){
    Fake f;f.snapshot.persona=0;const PlayerTransformSnapshot original{{71,72},3,44,5,0xd058819fu,{100,200,20},13,100,true,true};
    bool valid=true,player=true,throw_submit=false;unsigned returned{},validated{};auto hooks=f.hooks();
    hooks.validate_existing=[&](const auto& target){++validated;return valid&&target.actor.lo==71&&target.actor.hi==72&&target.model==44&&target.persona==0xd058819fu;};
    hooks.submit_existing=[&](const auto& before,const auto& target){check(before.actor.lo==1&&target.actor.lo==71,"return captures current actor and exact original GUID");++returned;if(throw_submit)throw std::runtime_error("uncertain");return PlayerTransformSubmission::Attempted;};
    hooks.confirm_existing=[&](const auto& target,const auto& current){return valid&&player&&current.actor.lo==target.actor.lo&&current.actor.hi==target.actor.hi&&current.persona==target.persona;};
    PlayerTransformController c(hooks);check(c.begin_return_existing(original,700,0),"canonical existing body return begins");
    check(c.active()&&c.returning_existing()&&f.requests==0,"same motion owner; return streams or creates nothing");
    c.advance(1,false);check(returned==0,"shared permission gates return submission");c.advance(2);check(returned==1&&c.result().submitted,"one existing body handoff");
    c.advance(40000);check(c.active()&&returned==1,"unknown late current actor cannot replay return");
    f.snapshot=original;f.snapshot.persona=0;c.advance(40001);check(c.active()&&!c.result().agreeing_reads,"matching model without canonical persona cannot confirm");
    f.snapshot=original;player=false;c.advance(40002);check(!c.result().agreeing_reads,"current PLAYER_PED_ID alone is insufficient without player predicate");player=true;
    c.advance(40003);c.advance(40004);check(c.active(),"return requires three exact fresh reads");c.advance(40005);
    check(c.result().ok&&c.result().story_identity_preserved&&c.result().confirmed_model==44&&returned==1,"return confirms exact original body and canonical persona");
    check(f.requests==0&&f.releases==0&&f.submits==0&&validated>0,"return never borrows creation/streaming/deletion authority");
    check(!c.begin_return_existing(original,700,40006),"completed return correlation cannot replay");
    check(c.begin_return_existing(original,701,40007),"already-original body still verifies without handoff");complete(c,40008);check(c.result().ok&&!c.result().submitted&&returned==1,"no-op return never claims a submitted mutation");
    valid=false;check(!c.begin_return_existing(original,702,40012),"retired or replaced canonical body cannot be recreated by restore");valid=true;
    f.snapshot={{1,2},3,4,5,0,{10,11,12},13,100,true,true};
    throw_submit=true;check(c.begin_return_existing(original,703,40013),"uncertain fixture starts");c.advance(40014);check(c.active()&&returned==2,"unknown handoff retains exactly one invocation");c.cancel(40015);f.snapshot=original;complete(c,40016);check(!c.active()&&!c.result().ok&&c.result().story_identity_preserved&&returned==2,"cancelled uncertain return can reconcile exact original without resend");
    auto wrong=original;wrong.process_token=99;check(!c.begin_return_existing(wrong,704,40020),"another process cannot borrow original body");wrong=original;wrong.persona=0;check(!c.begin_return_existing(wrong,705,40021),"persona-less model is not canonical original");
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
int main(){try{scheduled_refusal_reconciliation();scheduled_handoff_client();original_body_native_identity();exact_original_body_return();success();pending();cancellation();handoff_and_observation();release_and_uncertain();gate_and_noop();native_adapter();recreation_owner_callback_window();recreation();recreation_permission_and_diagnostics();repeated_recreation_transactions();optional_candidate_kind();deferred_continuation();owned_persona_completion();animal_camera_completion();fresh_candidate_pose();candidate_pose_cleanup_ownership();candidate_temporary_pair();reanchor_before_handoff();std::cout<<checks<<" player transform checks passed\n";return 0;}catch(std::exception const& e){std::cerr<<e.what()<<'\n';return 1;}}
