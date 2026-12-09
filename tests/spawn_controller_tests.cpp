// Invented host/task fixtures only; no target memory, natives, files or game.
#include "../src/features/spawn_host_adapter.hpp"
#include <iostream>
#include <stdexcept>
namespace {
unsigned checks{};void check(bool okay,const char* why){++checks;if(!okay)throw std::runtime_error(why);}
struct Fake {
    mandy::SpawnOwner owner{{1,2},3,4};bool owner_pulse{};bool loaded{true},owner_ready{true},done{true},alive{true},unpin_ok{true},release_ok{true},model_matches{true};
    unsigned owner_checks{},loaded_reads{},submissions{},pins{},unpins{},releases{},deletes{};mandy::SpawnSubmission disposition{mandy::SpawnSubmission::Submitted};bool pin_ok{true};
    mandy::SpawnHooks hooks(){return {
        [](auto){return std::string{};},[this](){return std::optional{owner};},[](auto){return true;},[this](auto){++loaded_reads;return loaded;},
        [this](auto){++releases;return release_ok;},[this](){++owner_checks;const bool ready=owner_ready;if(owner_pulse)owner_ready=false;return ready;},
        [this](auto const&,auto& task){++submissions;task=9;return disposition;},[this](auto,auto& pin){++pins;pin=pin_ok?10:0;return pin_ok;},
        [this](auto){return done?mandy::SpawnTaskResult{mandy::SpawnTaskState::Success,{11,12}}:mandy::SpawnTaskResult{};},
        [this](auto entity,auto model){return model_matches&&alive&&entity.lo==11&&entity.hi==12&&model==13;},[this](auto){return alive;},
        [this](auto){++deletes;alive=false;return true;},[this](auto){++unpins;return unpin_ok;}};}
};
mandy::SpawnRequest request(){return {mandy::SpawnKind::Ped,13,14,{1,2,3},4};}
void success(){Fake f;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"request begins");check(!c.begin(request(),0),"one outstanding action");
    c.advance(0);c.advance(100);check(c.busy(),"three agreeing entity/model reads are required");c.advance(200);
    check(!c.busy()&&c.result().ok&&c.result().resources_released,"confirmed success releases own pin/model");check(f.submissions==1&&f.pins==1&&f.unpins==1&&f.releases==1,"exactly one creation and balanced resource calls");
    check(!c.begin(request(),300),"same completed correlation cannot be resent");}
void owner_and_timeout(){Fake f;f.owner_ready=false;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"owner-wait begins");c.advance(0);c.advance(100);check(f.submissions==0,"no creation on an ineligible owner tick");f.owner_ready=true;f.done=false;c.advance(200);c.advance(40000);
    check(c.busy()&&c.result().pending&&f.submissions==1&&f.unpins==0&&f.releases==0,"timeout preserves the original pinned operation without retry");f.done=true;c.advance(40100);c.advance(40200);c.advance(40300);check(c.result().ok&&f.submissions==1,"original late completion can reconcile");}
void one_shot_owner_callback_survives_throttle(){
    Fake f;f.owner_ready=false;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"owner callback regression starts");c.advance(0);
    check(c.result().phase=="waiting-owner-tick"&&f.owner_checks==1&&f.loaded_reads==1,"ordinary callback requests eligible owner before100ms throttle");
    c.advance(8);check(f.submissions==0&&f.loaded_reads==1,"ordinary ineligible callback keeps expensive work throttled");
    f.owner_ready=true;f.owner_pulse=true;c.advance(16);
    check(f.submissions==1&&f.pins==1&&f.owner_checks==3,"one-shot eligible16ms callback submits once despite100ms deadline and observes eligibility only once");
    c.advance(17);c.advance(50);check(f.submissions==1&&f.owner_checks==3,"submitted task cannot use owner fast path to resubmit or bypass observation throttle");
    c.advance(116);c.advance(216);check(c.result().ok&&c.result().resources_released,"same task confirms and releases normally after owner callback");
    auto second=request();second.correlation=15;f.owner.player={21,22};f.owner.model=23;f.owner_ready=false;
    check(c.begin(second,300),"second model request binds new current actor");c.advance(300);f.owner_ready=true;c.advance(316);
    c.advance(416);c.advance(516);check(f.submissions==2&&c.result().ok&&f.releases==2,"repeated actor/model operation survives a second one-shot callback without duplicate creation");
    Fake changed;changed.owner_ready=false;mandy::SpawnController d(changed.hooks());d.begin(request(),0);d.advance(0);changed.owner_ready=true;changed.owner.player={31,32};d.advance(16);
    check(changed.submissions==0&&!d.busy()&&d.result().resources_released,"eligible callback cannot bypass exact captured actor guard");
    Fake revoked;revoked.owner_ready=false;mandy::SpawnController e(revoked.hooks());e.begin(request(),0);e.advance(0);revoked.owner_ready=true;e.advance(16,false);
    check(revoked.submissions==0&&revoked.owner_checks==1,"reconciliation permission cannot consume owner callback or start a task");
    Fake cancelled;cancelled.owner_ready=false;mandy::SpawnController g(cancelled.hooks());g.begin(request(),0);g.advance(0);g.cancel();cancelled.owner_ready=true;g.advance(16);g.advance(100);
    check(cancelled.submissions==0&&!g.busy()&&cancelled.releases==1,"cancellation inside callback window releases model without acquisition");
}
void handoff_cleanup(){Fake f;f.done=false;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"handoff setup");c.advance(0);f.owner.player={21,22};f.done=true;
    c.advance(100);c.advance(200);c.advance(300);c.advance(400);
    check(!c.busy()&&!c.result().ok&&c.result().resources_released,"actor handoff cleans only correlated creation");check(f.deletes==1&&f.submissions==1&&f.unpins==1,"cleanup is submitted once and observed absent three times");}
void cancellation_readback_is_separate(){Fake f;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"cancellation readback setup");c.advance(0);c.advance(100);c.cancel();f.alive=false;c.advance(200);c.advance(300);check(c.busy(),"present/model reads cannot count as absent cleanup reads");c.advance(400);check(!c.busy()&&c.result().resources_released,"three new absent reads confirm already-destroyed entity cleanup");}
void pin_and_cleanup_failures(){Fake f;f.pin_ok=false;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"pin-failure setup");c.advance(0);c.advance(50000);c.cancel();c.advance(50100);check(c.busy()&&c.result().pending&&f.submissions==1&&f.releases==0,"unpin-able submitted task never permits resend or unsafe cleanup");
    Fake g;g.unpin_ok=false;mandy::SpawnController d(g.hooks());check(d.begin(request(),0),"unpin setup");d.advance(0);d.advance(100);d.advance(200);check(d.busy()&&d.result().pending,"failed resource release remains pending");g.unpin_ok=true;g.release_ok=false;d.advance(300);check(d.busy()&&g.submissions==1,"failed model release does not restart creation");g.release_ok=true;d.advance(400);check(!d.busy()&&d.result().resources_released&&g.submissions==1,"resource-only retry reconciles cleanup");}
void invalid_and_cancel(){Fake f;auto hooks=f.hooks();hooks.blocker=[](auto){return std::string("Core is unqualified");};mandy::SpawnController c(hooks);check(!c.begin(request(),0)&&f.submissions==0,"missing qualification is actionable, not a pretend functioning action");
    auto bad=request();bad.position.x=1e20f;mandy::SpawnController d(f.hooks());check(!d.begin(bad,0),"unsafe placement cannot reach the engine");f.loaded=false;check(d.begin(request(),0),"cancel setup");d.cancel();d.advance(0);check(!d.busy()&&f.submissions==0&&f.releases==1,"pre-submit cancel releases model without actor writes");}
void reconciliation_without_submission(){Fake f;f.done=false;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"reconciliation setup");
    c.advance(0,false);check(f.submissions==0&&!c.submitted(),"observation permission cannot start creation");
    c.advance(100);check(f.submissions==1&&c.submitted(),"explicit permission submits once");
    f.done=true;c.advance(200,false);c.advance(300,false);c.advance(400,false);
    check(!c.busy()&&c.result().ok&&f.unpins==1&&f.releases==1&&f.submissions==1,"existing task finishes and releases without permission to create again");
    Fake cancelled;cancelled.done=false;mandy::SpawnController d(cancelled.hooks());d.begin(request(),0);d.advance(0);d.cancel();cancelled.done=true;
    for(unsigned i=1;i<6;++i)d.advance(i*100,false);
    check(!d.busy()&&d.result().resources_released&&cancelled.deletes==1&&cancelled.submissions==1,"cancelled original task cleanup continues without submission authority");}
void completed_mismatch_is_terminal(){
    Fake f;f.model_matches=false;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"mismatch setup");
    c.advance(0);c.advance(100);check(c.busy()&&f.unpins==0,"mismatch requires three fresh observations");c.advance(200);
    check(!c.busy()&&!c.result().ok&&c.result().entity_quarantined&&c.result().resources_released,"completed mismatch is terminal and releases owned references");
    check(f.alive&&f.deletes==0&&f.submissions==1&&f.unpins==1&&f.releases==1,"mismatched world entity is not deleted or recreated");
    Fake g;g.model_matches=false;g.unpin_ok=false;mandy::SpawnController d(g.hooks());d.begin(request(),0);d.advance(0);d.cancel();d.advance(100);d.advance(200);
    check(d.busy()&&d.result().pending&&d.result().entity_quarantined&&g.deletes==0,"cancelled mismatch retains only unresolved owned pin cleanup");
    g.unpin_ok=true;d.advance(300);check(!d.busy()&&!d.result().ok&&g.deletes==0&&g.submissions==1&&g.releases==1,"cancelled mismatch releases references without deleting returned entity");
    Fake h;h.model_matches=false;mandy::SpawnController e(h.hooks());e.begin(request(),0);e.advance(0);e.advance(100);h.model_matches=true;e.advance(200);e.advance(300);e.advance(400);
    check(e.result().ok&&!e.result().entity_quarantined&&h.submissions==1,"transient mismatch can resolve to three exact model reads");
}
void completed_absence_is_terminal(){
    Fake f;f.alive=false;mandy::SpawnController c(f.hooks());check(c.begin(request(),0),"completed absence setup");
    c.advance(0);c.advance(100);check(c.busy()&&f.unpins==0,"completed absence requires three fresh reads");c.advance(200);
    check(!c.busy()&&!c.result().ok&&c.result().resources_released&&!c.result().entity_quarantined,"completed absent entity releases only owned references");
    check(f.deletes==0&&f.submissions==1&&f.unpins==1&&f.releases==1,"completed absence never deletes or recreates an entity");
    Fake g;g.alive=false;mandy::SpawnController d(g.hooks());d.begin(request(),0);d.advance(0);d.advance(100);g.alive=true;d.advance(200);d.advance(300);d.advance(400);
    check(d.result().ok&&g.submissions==1,"brief absent result may resolve before terminal absence");
}
void separate_creation_task_types(){
    struct Port final:mandy::NativePort{
        bool available(std::string_view)const override{return true;}
        mandy::Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{throw std::runtime_error("Qualification must not execute natives");}
    }port;
    mandy::HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=[](){return 0;};api.game_build=[](){return 1794606036u;};
    api.script_function_call=[](std::uint32_t,std::uint32_t,const std::uint64_t*,std::uint32_t,std::uint64_t*,std::uint32_t){return 0;};
    api.script_object_pin=[](std::uint64_t,std::uint64_t*){return 0;};api.script_object_unpin=[](std::uint64_t){return 0;};
    api.script_native_task=[](std::uint64_t,std::uint64_t,const std::uint64_t*,std::uint32_t,std::uint64_t*){return 0;};
    api.script_task_is_completed=[](std::uint64_t,std::int32_t*){return 0;};api.script_owner_tick=[](){return 0;};
    mandy::SpawnHostQualification q{true,true,true,1,0x30000};
    mandy::HostSpawnAdapter adapter(&api,port,[](std::uint64_t,void*,std::size_t){return false;},[&](){return q;});
    check(!adapter.blocker(mandy::SpawnKind::Ped).empty(),"Legacy vehicle Task pointer cannot authorize ped creation");
    check(!adapter.blocker(mandy::SpawnKind::Object).empty(),"Legacy vehicle Task pointer cannot authorize object creation");
    q.ped_task_type=0x40000;
    check(adapter.blocker(mandy::SpawnKind::Ped).empty(),"Exact ped Task metadata enables its own qualified path");
    check(!adapter.blocker(mandy::SpawnKind::Object).empty(),"Ped Task metadata cannot authorize object creation");
    q.object_task_type=0x50000;
    check(adapter.blocker(mandy::SpawnKind::Object).empty(),"Exact object Task metadata enables its own qualified path");
}
}
int main(){try{success();owner_and_timeout();one_shot_owner_callback_survives_throttle();handoff_cleanup();cancellation_readback_is_separate();pin_and_cleanup_failures();invalid_and_cancel();reconciliation_without_submission();separate_creation_task_types();completed_mismatch_is_terminal();completed_absence_is_terminal();std::cout<<checks<<" spawn controller checks passed\n";return 0;}catch(std::exception const&e){std::cerr<<e.what()<<'\n';return 1;}}
