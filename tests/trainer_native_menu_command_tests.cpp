// Production transport and model adapter, synthetic inputs only. No game/host.
#include "../src/trainer/native_menu_command.hpp"
#include "../src/trainer/trainer_model.hpp"
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
NativeMenuCommandV1 request(std::uint64_t id,NativeMenuOp op=NativeMenuOp::Activate,std::string_view page="root",std::string_view row="character",std::uint32_t kind=0){
    NativeMenuCommandV1 out;out.size=sizeof(out);out.version=1;out.id=id;out.operation=static_cast<std::uint32_t>(op);out.expected_kind=kind;
    native_view_detail::identity(out.page,page);if(!row.empty())native_view_detail::identity(out.row_id,row);return out;
}
NativeMenuCommandReplyV1 reply(NativeMenuCommands& queue,std::uint64_t id=0){NativeMenuCommandReplyV1 out;check(queue.read(id,out)==1,"correlated cached reply available");return out;}
void bounds(){
    NativeMenuCommands queue;auto q=request(1);check(queue.submit(q)==0,"not ready does not enqueue");queue.ready();
    auto invalid=q;invalid.size--;check(queue.submit(invalid)==-1,"exact request size required");
    invalid=q;invalid.version=2;check(queue.submit(invalid)==-1,"version checked");
    invalid=q;invalid.id=0;check(queue.submit(invalid)==-1,"positive correlation required");
    invalid=q;invalid.reserved=1;check(queue.submit(invalid)==-1,"reserved bytes cannot encode hidden flags");
    invalid=q;invalid.page.fill('x');check(queue.submit(invalid)==-1,"bounded NUL page required");
    invalid=q;invalid.row_id.fill('x');check(queue.submit(invalid)==-1,"bounded NUL row required");
    invalid=q;invalid.page[0]=0;check(queue.submit(invalid)==-1,"nonempty page required");
    invalid=q;invalid.page[0]='\n';check(queue.submit(invalid)==-1,"control identifiers rejected");
    invalid=q;invalid.page[0]=static_cast<char>(0xc0);check(queue.submit(invalid)==-1,"invalid UTF8 rejected");
    invalid=q;invalid.operation=7;check(queue.submit(invalid)==-1,"unknown op rejected");
    invalid=q;invalid.expected_kind=5;check(queue.submit(invalid)==-1,"unknown kind rejected");
    invalid=q;invalid.number=std::numeric_limits<double>::quiet_NaN();check(queue.submit(invalid)==-1,"NaN rejected");
    invalid=q;invalid.number=std::numeric_limits<double>::infinity();check(queue.submit(invalid)==-1,"infinite numeric value rejected");
    invalid=q;invalid.number=1;check(queue.submit(invalid)==-1,"unused numeric payload rejected");
    invalid=q;invalid.delta=1;check(queue.submit(invalid)==-1,"unused delta rejected");
    invalid=request(1,NativeMenuOp::Move,"root","",native_command_no_kind);invalid.delta=2;check(queue.submit(invalid)==-1,"move cannot encode an unbounded iteration");
    invalid=request(1,NativeMenuOp::Back,"root","character",native_command_no_kind);check(queue.submit(invalid)==-1,"back cannot smuggle row identity");
    invalid=request(1,NativeMenuOp::Number,"character","replacement.model",2);check(queue.submit(invalid)==-1,"numeric op requires exact numeric kind");
    check(queue.submit(q)==1,"valid request accepted after rejected inputs");
}
void correlation(){
    NativeMenuCommands queue;queue.ready();auto first=request(100);check(queue.submit(first)==1,"first queued");
    first.page[20]='x';check(queue.submit(first)==1,"trailing bytes canonicalized for deduplication");
    auto changed=first;changed.row_id[0]='x';check(queue.submit(changed)==-1,"same id different command rejected");
    check(queue.submit(request(101))==0,"one request in flight");NativeMenuCommandV1 taken;
    check(queue.take(taken)&&taken.id==100,"script receives original correlation");check(!queue.take(taken),"take does not execute twice");
    for(unsigned i=0;i<100;++i)check(reply(queue,100).state==static_cast<unsigned>(NativeCommandState::Dispatching),"waiting never invents a timeout completion");
    queue.dispatched(99,{true,true,"wrong"});check(reply(queue).state==static_cast<unsigned>(NativeCommandState::Dispatching),"wrong correlation cannot complete");
    queue.dispatched(100,{true,true,"navigation"});auto r=reply(queue,100);
    check(r.outcome==static_cast<unsigned>(NativeCommandOutcome::ModelApplied)&&(r.flags&NativeCommandModelApplied)&&!(r.flags&NativeCommandReadbackVerified),"navigation success is model state only");
    check(queue.submit(first)==1&&!queue.take(taken),"identical completed command acknowledged without resend");
    check(queue.submit(request(99))==-1,"old id rejected");check(queue.submit(request(101))==1,"next id permitted after transport completion");
    check(queue.read(100,r)==0,"only bounded latest receipt retained");
}
void owned_receipts(){
    NativeMenuCommands queue;queue.ready();NativeMenuCommandV1 taken;check(queue.submit(request(1))==1&&queue.take(taken),"owned job starts once");
    queue.dispatched(1,{true,false,"accepted"},true,NativeCommandOwner::Feature,"owner-A");
    auto r=reply(queue);check(r.state==static_cast<unsigned>(NativeCommandState::OwnedPending)&&(r.flags&NativeCommandMutationPending)&&!(r.flags&NativeCommandReadbackVerified),"accepted job awaits exact owned readback");
    queue.complete_owned(NativeCommandOwner::Wardrobe,"owner-A",true,true,"other subsystem");
    queue.complete_owned(NativeCommandOwner::Feature,"owner-B",true,true,"another actor/job");
    check(reply(queue).state==static_cast<unsigned>(NativeCommandState::OwnedPending),"job and subsystem must both match; no actor retarget");
    queue.complete_owned(NativeCommandOwner::Feature,"owner-A",true,false,"cleanup held");
    r=reply(queue);check((r.flags&NativeCommandCleanupPending)&&!(r.flags&NativeCommandReadbackVerified)&&queue.submit(request(2))==0,"held resources prevent terminal verification and new submission");
    queue.complete_owned(NativeCommandOwner::Feature,"owner-A",true,true,"readback and release confirmed");
    r=reply(queue);check(r.outcome==static_cast<unsigned>(NativeCommandOutcome::OwnedReadback)&&(r.flags&NativeCommandReadbackVerified)&&!(r.flags&(NativeCommandCleanupPending|NativeCommandMutationPending)),"matched readback plus release completes owned operation");
    check(queue.submit(request(2))==1&&queue.take(taken),"next owned job");queue.dispatched(2,{true,false,"submitted"},true,NativeCommandOwner::Wardrobe,"wardrobe-B");
    queue.complete_owned(NativeCommandOwner::Wardrobe,"wardrobe-B",false,true,"actor changed; ownership drained");r=reply(queue);
    check(r.outcome==static_cast<unsigned>(NativeCommandOutcome::Unconfirmed)&&!(r.flags&NativeCommandReadbackVerified),"actor handoff failure never becomes success");
    check(queue.submit(request(3))==1&&queue.take(taken),"synchronous acceptance");queue.dispatched(3,{true,false,"backend accepted"});r=reply(queue);
    check(r.state==static_cast<unsigned>(NativeCommandState::Terminal)&&r.outcome==static_cast<unsigned>(NativeCommandOutcome::AcceptedOnly)&&!(r.flags&NativeCommandReadbackVerified),"synchronous accepted-only does not invent effect verification");
    check(queue.submit(request(4))==1&&queue.take(taken),"untracked job");queue.dispatched(4,{true,false,"backend accepted"},true);r=reply(queue);
    check(r.state==static_cast<unsigned>(NativeCommandState::OwnedPending)&&r.outcome==static_cast<unsigned>(NativeCommandOutcome::AcceptedOnly)&&(r.flags&NativeCommandMutationPending)&&queue.submit(request(5))==0,"unknown asynchronous owner remains outstanding, not terminal");
    queue.complete_owned(NativeCommandOwner::None,"",true,true,"cannot synthesize an owner");
    queue.dispatched(4,{true,true,"duplicate dispatch cannot clear uncertainty"});
    check(queue.submit(request(5))==0,"unknown owner and duplicate dispatch cannot bypass uncertainty");
    queue.stop();r=reply(queue);
    check(r.state==static_cast<unsigned>(NativeCommandState::Stopped)&&r.outcome==static_cast<unsigned>(NativeCommandOutcome::Unconfirmed)&&(r.flags&NativeCommandMutationPending),"stop leaves gameplay ownership with original controller");
    NativeMenuCommands interrupted;interrupted.ready();check(interrupted.submit(request(1))==1&&interrupted.take(taken),"interrupted dispatch");interrupted.interrupted(1);r=reply(interrupted);
    check(r.outcome==static_cast<unsigned>(NativeCommandOutcome::Unconfirmed)&&!(r.flags&NativeCommandAccepted)&&(r.flags&NativeCommandMutationPending)&&interrupted.submit(request(2))==0,"exception cannot fabricate acceptance or free outstanding work");
    NativeMenuCommands failed;failed.ready();check(failed.submit(request(1))==1&&failed.take(taken),"failed dispatch with cleanup");failed.dispatched(1,{false,false,"backend refused with cleanup"},true,NativeCommandOwner::Wardrobe,"cleanup");
    check(!(reply(failed).flags&NativeCommandAccepted)&&failed.submit(request(2))==0,"failed acceptance still retains owned cleanup");
    failed.complete_owned(NativeCommandOwner::Wardrobe,"cleanup",false,true,"drained");check(failed.submit(request(2))==1,"exact cleanup release permits next request");
    failed.stop();failed.complete_owned(NativeCommandOwner::Wardrobe,"cleanup",true,true,"late");check(!(reply(failed).flags&NativeCommandReadbackVerified)&&!failed.take(taken),"late callback cannot mutate stopped receipt");

}
struct NoCalls:NativePort {
    unsigned calls{};bool available(std::string_view)const override{return false;}
    Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{++calls;throw std::runtime_error("Navigation cannot invoke game natives");}
};
void real_model(){
    NoCalls port;Trainer trainer(port);auto q=request(1);
    check(apply_native_menu_command(trainer,q).accepted&&trainer.page()=="character","real production page action uses shared navigation stack");
    check(!apply_native_menu_command(trainer,q).accepted,"stale root page rejected before global action lookup");
    auto foreign=request(2,NativeMenuOp::Activate,"character","vehicle",0);
    check(!apply_native_menu_command(trainer,foreign).accepted&&trainer.page()=="character","globally known but off-page action rejected");
    const auto& row=trainer.rows().front();auto select=request(3,NativeMenuOp::Select,"character",row.id,static_cast<unsigned>(row.kind));
    check(apply_native_menu_command(trainer,select).accepted,"real current-page stable selection");
    auto detail=select;detail.operation=static_cast<unsigned>(NativeMenuOp::Details);check(apply_native_menu_command(trainer,detail).accepted,"real model details use existing cached method");
    select.expected_kind=(select.expected_kind+1)%5;check(!apply_native_menu_command(trainer,select).accepted,"current kind checked again at drain");
    auto move=request(4,NativeMenuOp::Move,"character","",native_command_no_kind);move.delta=1;check(apply_native_menu_command(trainer,move).accepted,"bounded move uses model");
    auto back=request(5,NativeMenuOp::Back,"character","",native_command_no_kind);check(apply_native_menu_command(trainer,back).accepted&&trainer.page()=="root","real submenu back restores parent");
    check(port.calls==0,"model navigation/details never invoked a game native");
}
struct MutableModel {
    std::vector<Row> entries{{"number","Number",Kind::Number},{"action","Action",Kind::Action},{"info","Info",Kind::Info}};
    unsigned activated{},details{},moves{};double selected{};std::string current{"page"};
    const auto& page()const{return current;}const auto& rows()const{return entries;}
    const std::vector<Row>& rows(const std::string& name)const{static const std::vector<Row> empty;return name=="page"?entries:empty;}
    bool set_page(const std::string& name){if(name!="page")return false;current=name;return true;}
    double number(const std::string&)const{return selected;}
    std::string blocked(const Row& row)const{return row.unavailable;}
    bool select(const std::string&){return true;}ActionResult details_selected(){++details;return {true,"details"};}
    bool set_number(const std::string&,double n){if(n<0||n>10||n!=std::trunc(n))return false;selected=n;return true;}
    ActionResult activate(const std::string&){++activated;return {true,"accepted"};}
    void back(){current="parent";}void move(int){++moves;}
};
void stale_eligibility(){
    MutableModel model;auto q=request(1,NativeMenuOp::Activate,"page","action",1);
    model.entries[1].unavailable="Actor handoff pending";check(!apply_native_menu_command(model,q).accepted&&model.activated==0,"fresh model eligibility overrides stale available view");
    model.entries[1].unavailable.clear();check(apply_native_menu_command(model,q).accepted&&model.activated==1,"current model remains final action authority");
    model.entries.erase(model.entries.begin()+1);check(!apply_native_menu_command(model,q).accepted&&model.activated==1,"removed row cannot alias a reused index");
    auto number=request(2,NativeMenuOp::Number,"page","number",3);number.number=11;check(!apply_native_menu_command(model,number).accepted,"final model numeric bounds enforced");
    number.number=1.5;check(!apply_native_menu_command(model,number).accepted,"final model integer constraints enforced");
    number.number=4;check(apply_native_menu_command(model,number).accepted&&model.selected==4,"valid numeric update changes model only");
    auto info=request(3,NativeMenuOp::Activate,"page","info",4);check(!apply_native_menu_command(model,info).accepted,"information cannot be activated");
}
void concurrency(){
    NativeMenuCommands queue;queue.ready();const auto q=request(1);std::atomic<unsigned> accepted{};
    std::vector<std::thread> threads;for(unsigned i=0;i<8;++i)threads.emplace_back([&]{for(unsigned j=0;j<100;++j)if(queue.submit(q)==1)++accepted;});for(auto& thread:threads)thread.join();
    NativeMenuCommandV1 taken;check(accepted>0&&queue.take(taken)&&!queue.take(taken),"concurrent identical frontend submissions produce one script drain");
}
void version_two(){
    NativeMenuCommands queue;queue.ready();auto q=request(1000,NativeMenuOp::Activate,"page","action",1);
    NativeMenuDraftV2 draft;native_view_detail::identity(draft.page,"page");native_view_detail::identity(draft.row_id,"number");draft.value=4;
    check(queue.submit_v2(q,0,&draft,1)==-1,"V2 requires a nonzero generation");
    check(queue.submit_v2(q,42,nullptr,1)==-1,"V2 cannot read a missing batch");
    check(queue.submit_v2(q,42,&draft,17)==-1,"V2 bounds before reading batch");
    auto invalid=draft;invalid.value=std::numeric_limits<double>::infinity();check(queue.submit_v2(q,42,&invalid,1)==-1,"V2 rejects nonfinite draft");
    NativeMenuDraftV2 duplicate[]{draft,draft};check(queue.submit_v2(q,42,duplicate,2)==-1,"V2 rejects duplicate draft identities");
    check(queue.submit_v2(q,42,&draft,1)==1,"V2 accepts copied bounded batch");
    check(queue.submit_v2(q,42,&draft,1)==1,"V2 identical batch deduplicated");
    check(queue.submit_v2(q,43,&draft,1)==-1,"correlation cannot change its generation");
    draft.value=6;check(queue.submit_v2(q,42,&draft,1)==-1,"correlation cannot change its numeric choices");
    NativeMenuCommandV1 taken;std::uint64_t generation{};std::vector<NativeMenuDraftV2> drafts;
    check(queue.take(taken,&generation,&drafts)&&generation==42&&drafts.size()==1&&drafts[0].value==4,"script receives original copied epoch and draft");
    MutableModel model;model.entries[0].maximum=10;model.entries[0].step=1;
    check(!apply_native_menu_command_v2(model,taken,42,43,drafts).accepted&&model.activated==0&&model.selected==0,"stale epoch has no model or game effects");
    auto bad=drafts;bad.push_back(drafts[0]);native_view_detail::identity(bad.back().row_id,"missing");
    check(!apply_native_menu_command_v2(model,taken,42,42,bad).accepted&&model.selected==0,"whole batch validated before first draft");
    model.entries[1].unavailable="Actor changed";
    check(!apply_native_menu_command_v2(model,taken,42,42,drafts).accepted&&model.activated==0&&model.selected==0,"blocked action restores numeric selections");
    model.entries[1].unavailable.clear();drafts[0].value=1.5;
    check(!apply_native_menu_command_v2(model,taken,42,42,drafts).accepted&&model.activated==0&&model.selected==0,"failed model numeric contract cannot dispatch action");
    drafts[0].value=4;check(apply_native_menu_command_v2(model,taken,42,42,drafts).accepted&&model.activated==1&&model.selected==4,"fresh batch applies numbers then dispatches exactly once");
}
}
int main(){try{bounds();correlation();owned_receipts();real_model();stale_eligibility();concurrency();version_two();std::cout<<checks<<" native menu command checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<'\n';return 1;}}
