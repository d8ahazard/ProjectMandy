// Process-local command transport. Only the script thread touches the model.
#pragma once
#include "native_menu_view.hpp"
#include <mutex>
#include <vector>

namespace mandy {
enum class NativeMenuOp : std::uint32_t { Select=1,Activate,Back,Number,Details,Move };
enum class NativeCommandState : std::uint32_t { Unavailable,Queued,Dispatching,OwnedPending,Terminal,Stopped };
enum class NativeCommandOutcome : std::uint32_t { None,ModelApplied,AcceptedOnly,OwnedReadback,Rejected,Unconfirmed };
enum NativeCommandFlag : std::uint32_t {
    NativeCommandDispatched=1,NativeCommandAccepted=2,NativeCommandMutationPending=4,
    NativeCommandReadbackVerified=8,NativeCommandCleanupPending=16,NativeCommandModelApplied=32
};
enum class NativeCommandOwner : std::uint32_t { None,Feature,Wardrobe,Script,Travel,Appearance,Cheat };
constexpr std::uint32_t native_command_no_kind=UINT32_MAX;
struct alignas(8) NativeMenuCommandV1 {
    std::uint32_t size{},version{},operation{},expected_kind{native_command_no_kind};
    std::uint64_t id{};
    double number{};
    std::int32_t delta{};
    std::uint32_t reserved{};
    std::array<char,128> page{};
    std::array<char,256> row_id{};
};
struct alignas(8) NativeMenuCommandReplyV1 {
    std::uint32_t size{sizeof(NativeMenuCommandReplyV1)},version{1},state{},outcome{};
    std::uint64_t id{};
    std::uint32_t flags{},operation{};
    std::array<char,128> page{};
    std::array<char,256> row_id{};
    std::array<char,256> message{};
};
// Navigation and number drafts are frontend-local while paused. This copied
// batch accompanies one gameplay request; it contains no native addresses.
struct alignas(8) NativeMenuDraftV2 {
    std::array<char,128> page{};
    std::array<char,256> row_id{};
    double value{};
};
static_assert(sizeof(NativeMenuDraftV2)==392 && offsetof(NativeMenuDraftV2,value)==384);
static_assert(std::is_standard_layout_v<NativeMenuCommandV1> && std::is_trivially_copyable_v<NativeMenuCommandV1>);
static_assert(std::is_standard_layout_v<NativeMenuCommandReplyV1> && std::is_trivially_copyable_v<NativeMenuCommandReplyV1>);
static_assert(sizeof(NativeMenuCommandV1)==424 && offsetof(NativeMenuCommandV1,page)==40 && offsetof(NativeMenuCommandV1,row_id)==168);
static_assert(sizeof(NativeMenuCommandReplyV1)==672 && offsetof(NativeMenuCommandReplyV1,message)==416);

namespace native_command_detail {
template<std::size_t N> bool canonical_id(std::array<char,N>& out,const std::array<char,N>& in,bool empty=false){
    const auto end=std::find(in.begin(),in.end(),'\0');if(end==in.end())return false;
    const std::string_view text(in.data(),static_cast<std::size_t>(end-in.begin()));
    return text.empty()?empty:native_view_detail::identity(out,text);
}
inline bool canonicalize(const NativeMenuCommandV1& in,NativeMenuCommandV1& out){
    if(in.size!=sizeof(in)||in.version!=1||!in.id||in.reserved||!std::isfinite(in.number))return false;
    if(in.operation<1||in.operation>6)return false;
    out={};out.size=sizeof(out);out.version=1;out.operation=in.operation;out.id=in.id;
    const auto op=static_cast<NativeMenuOp>(in.operation);
    const bool no_row=op==NativeMenuOp::Back||op==NativeMenuOp::Move;
    if(no_row?in.expected_kind!=native_command_no_kind:in.expected_kind>4)return false;
    if(!canonical_id(out.page,in.page)||!canonical_id(out.row_id,in.row_id,no_row))return false;
    if(no_row&&out.row_id[0])return false;
    if(op==NativeMenuOp::Number){if(in.expected_kind!=3||in.delta)return false;out.number=in.number==0?0:in.number;}
    else if(in.number!=0)return false;
    if(op==NativeMenuOp::Move){if(in.delta!=-1&&in.delta!=1)return false;out.delta=in.delta;}
    else if(in.delta)return false;
    out.expected_kind=in.expected_kind;return true;
}
inline bool equal(const NativeMenuCommandV1& a,const NativeMenuCommandV1& b){
    return a.id==b.id&&a.operation==b.operation&&a.expected_kind==b.expected_kind&&a.number==b.number&&a.delta==b.delta&&a.page==b.page&&a.row_id==b.row_id;
}
}

struct NativeModelCommandResult { bool accepted{},model_only{};std::string message; };
// Script thread only. A copied VIEW row is never authority: resolve again in
// the current page, check its current kind/eligibility, then use normal model
// methods (which retain their own native/actor/ownership validation).
template<class Model> NativeModelCommandResult apply_native_menu_command(Model& model,const NativeMenuCommandV1& command){
    if(model.page()!=command.page.data())return {false,false,"Page changed; inspect the current page before a new request"};
    const auto op=static_cast<NativeMenuOp>(command.operation);
    if(op==NativeMenuOp::Back){model.back();return {true,true,"Model navigation returned; native screen exit remains owned by the frontend"};}
    if(op==NativeMenuOp::Move){model.move(command.delta);return {true,true,"Model selection moved"};}
    const auto& rows=model.rows();
    const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto& item){return item.id==command.row_id.data();});
    if(row==rows.end())return {false,false,"Row is no longer in the current page"};
    const auto kind=static_cast<std::uint32_t>(row->kind);
    if(kind!=command.expected_kind)return {false,false,"Row kind changed; inspect the current page"};
    if(op==NativeMenuOp::Select)return {model.select(row->id),true,"Model row selected"};
    if(op==NativeMenuOp::Details){if(!model.select(row->id))return {false,false,"Row could not be selected"};const auto result=model.details_selected();return {result.ok,true,result.message};}
    if(kind==4)return {false,false,"Information rows cannot be activated"};
    const auto blocked=model.blocked(*row);if(!blocked.empty())return {false,false,blocked};
    if(op==NativeMenuOp::Number){if(kind!=3)return {false,false,"Row is not numeric"};return {model.set_number(row->id,command.number),true,"Numeric model selection processed; this does not apply a gameplay action"};}
    if(op==NativeMenuOp::Activate){const auto id=row->id;const auto result=model.activate(id);return {result.ok,kind==0,result.message};}
    return {false,false,"Unsupported command"};
}

// Script thread only. Revalidate the complete draft batch before applying any
// selection or dispatching an action. Cached labels never confer authority.
template<class Model> NativeModelCommandResult apply_native_menu_command_v2(Model& model,const NativeMenuCommandV1& command,
    std::uint64_t expected_generation,std::uint64_t generation,const std::vector<NativeMenuDraftV2>& drafts){
    if(!expected_generation||generation!=expected_generation)return {false,false,"Catalog or actor changed; reopen this page before applying"};
    if(drafts.size()>16)return {false,false,"Too many numeric drafts"};
    const std::string original_page=model.page();
    struct Prior {std::string page,row;double value;};std::vector<Prior> prior;prior.reserve(drafts.size());
    for(const auto& draft:drafts){
        const auto& rows=model.rows(std::string(draft.page.data()));
        const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto& item){return item.id==draft.row_id.data();});
        if(row==rows.end()||static_cast<std::uint32_t>(row->kind)!=3||!std::isfinite(draft.value)||
            draft.value<row->minimum||draft.value>row->maximum||!std::isfinite(row->step)||row->step<=0)
            return {false,false,"A numeric choice changed or is outside its current bounds"};
        if(std::any_of(prior.begin(),prior.end(),[&](const auto& value){return value.page==draft.page.data()&&value.row==draft.row_id.data();}))
            return {false,false,"Duplicate numeric choice in one request"};
        prior.push_back({draft.page.data(),draft.row_id.data(),model.number(draft.row_id.data())});
    }
    auto restore=[&]{for(auto it=prior.rbegin();it!=prior.rend();++it){if(model.set_page(it->page))model.set_number(it->row,it->value);}model.set_page(original_page);};
    // Validate the destination before committing drafts, including its current
    // kind. Full model/backend eligibility is checked again by the V1 route.
    const auto& target_rows=model.rows(std::string(command.page.data()));
    const auto target=std::find_if(target_rows.begin(),target_rows.end(),[&](const auto& row){return row.id==command.row_id.data();});
    if(target==target_rows.end()||static_cast<std::uint32_t>(target->kind)!=command.expected_kind)
        return {false,false,"The selected action no longer exists on this page"};
    for(const auto& draft:drafts){
        if(!model.set_page(draft.page.data())||!model.set_number(draft.row_id.data(),draft.value)||model.number(draft.row_id.data())!=draft.value){
            restore();return {false,false,"A numeric draft could not be applied; no gameplay action was dispatched"};
        }
    }
    if(!model.set_page(command.page.data())){restore();return {false,false,"Selected page is no longer available"};}
    const auto result=apply_native_menu_command(model,command);
    if(!result.accepted)restore();
    return result;
}

class NativeMenuCommands {
public:
    void ready(){ready_.store(true,std::memory_order_release);}
    // 1=accepted/identical last request,0=busy/not ready,-1=invalid/stale.
    // Caller owns input memory for this call; no caller pointer is retained.
    int submit(const NativeMenuCommandV1& incoming){
        return submit_full(incoming,0,{});
    }
    int submit_v2(const NativeMenuCommandV1& incoming,std::uint64_t generation,const NativeMenuDraftV2* drafts,std::uint32_t count){
        if(!generation||count>16||(count&&!drafts))return -1;
        if(incoming.operation!=static_cast<std::uint32_t>(NativeMenuOp::Activate)&&incoming.operation!=static_cast<std::uint32_t>(NativeMenuOp::Number))return -1;
        std::vector<NativeMenuDraftV2> copied;copied.reserve(count);
        for(std::uint32_t i=0;i<count;++i){
            NativeMenuDraftV2 value;
            if(!std::isfinite(drafts[i].value)||!native_command_detail::canonical_id(value.page,drafts[i].page)||
                !native_command_detail::canonical_id(value.row_id,drafts[i].row_id))return -1;
            value.value=drafts[i].value==0?0:drafts[i].value;
            for(const auto& previous:copied)if(previous.page==value.page&&previous.row_id==value.row_id)return -1;
            copied.push_back(value);
        }
        return submit_full(incoming,generation,std::move(copied));
    }
private:
    int submit_full(const NativeMenuCommandV1& incoming,std::uint64_t generation,std::vector<NativeMenuDraftV2> drafts){
        NativeMenuCommandV1 next;if(!native_command_detail::canonicalize(incoming,next))return -1;
        if(!ready_.load(std::memory_order_acquire))return 0;
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock.owns_lock())return 0;
        if(stopped_)return -1;
        if(request_.id==next.id){
            const bool same=drafts.size()==drafts_.size()&&std::equal(drafts.begin(),drafts.end(),drafts_.begin(),[](const auto& a,const auto& b){return a.page==b.page&&a.row_id==b.row_id&&a.value==b.value;});
            return native_command_detail::equal(request_,next)&&generation==generation_&&same?1:-1;
        }
        if(next.id<=request_.id)return -1;
        if(active_)return 0;
        request_=next;generation_=generation;drafts_=std::move(drafts);reply_={};reply_.id=next.id;reply_.operation=next.operation;reply_.page=next.page;reply_.row_id=next.row_id;
        reply_.state=static_cast<std::uint32_t>(NativeCommandState::Queued);
        native_view_detail::display(reply_.message,"Queued for the script thread; a paused world may defer dispatch");
        owner_=NativeCommandOwner::None;owner_id_={};active_=true;queued_.store(true,std::memory_order_release);return 1;
    }
public:
    bool take(NativeMenuCommandV1& out,std::uint64_t* generation=nullptr,std::vector<NativeMenuDraftV2>* drafts=nullptr){
        if(!queued_.load(std::memory_order_acquire))return false;
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock.owns_lock()||stopped_||!queued_.load(std::memory_order_relaxed))return false;
        if(drafts)*drafts=drafts_;if(generation)*generation=generation_;
        queued_.store(false,std::memory_order_release);out=request_;reply_.state=static_cast<std::uint32_t>(NativeCommandState::Dispatching);return true;
    }
    void dispatched(std::uint64_t id,const NativeModelCommandResult& result,bool mutation_pending=false,NativeCommandOwner owner=NativeCommandOwner::None,std::string_view owner_id={}){
        std::lock_guard lock(mutex_);if(!active_||stopped_||request_.id!=id||reply_.state!=static_cast<std::uint32_t>(NativeCommandState::Dispatching))return;
        reply_.flags=NativeCommandDispatched|(result.accepted?NativeCommandAccepted:0u);
        if(mutation_pending)reply_.flags|=NativeCommandMutationPending;
        native_view_detail::display(reply_.message,result.message);
        if(owner!=NativeCommandOwner::None&&native_view_detail::identity(owner_id_,owner_id)){
            owner_=owner;reply_.flags|=NativeCommandMutationPending;reply_.state=static_cast<std::uint32_t>(NativeCommandState::OwnedPending);return;
        }
        if(mutation_pending){
            // There is no qualified owner receipt for this route yet. Preserve
            // uncertainty and the one-inflight exclusion; no timer/text/retry
            // can release it. This route needs explicit controller integration.
            reply_.state=static_cast<std::uint32_t>(NativeCommandState::OwnedPending);
            reply_.outcome=static_cast<std::uint32_t>(result.accepted?NativeCommandOutcome::AcceptedOnly:NativeCommandOutcome::Unconfirmed);return;
        }
        reply_.state=static_cast<std::uint32_t>(NativeCommandState::Terminal);active_=false;
        const auto outcome=!result.accepted?NativeCommandOutcome::Rejected:result.model_only?NativeCommandOutcome::ModelApplied:NativeCommandOutcome::AcceptedOnly;
        reply_.outcome=static_cast<std::uint32_t>(outcome);
        if(result.accepted&&result.model_only)reply_.flags|=NativeCommandModelApplied;
    }
    // Exact preexisting owner receipt only. A timeout or message is not proof.
    void complete_owned(NativeCommandOwner owner,std::string_view id,bool verified,bool released,std::string_view message){
        std::lock_guard lock(mutex_);
        if(!active_||stopped_||owner==NativeCommandOwner::None||owner_!=owner||id!=owner_id_.data())return;
        native_view_detail::display(reply_.message,message);
        if(!released){reply_.flags|=NativeCommandCleanupPending;return;}
        reply_.flags&=~(NativeCommandMutationPending|NativeCommandCleanupPending);
        if(verified)reply_.flags|=NativeCommandReadbackVerified;
        reply_.outcome=static_cast<std::uint32_t>(verified?NativeCommandOutcome::OwnedReadback:NativeCommandOutcome::Unconfirmed);
        reply_.state=static_cast<std::uint32_t>(NativeCommandState::Terminal);active_=false;owner_=NativeCommandOwner::None;
    }
    int read(std::uint64_t id,NativeMenuCommandReplyV1& out){
        std::unique_lock lock(mutex_,std::try_to_lock);if(!lock.owns_lock()||!reply_.id||(id&&id!=reply_.id))return 0;out=reply_;return 1;
    }
    void interrupted(std::uint64_t id){
        std::lock_guard lock(mutex_);if(!active_||stopped_||request_.id!=id)return;
        reply_.state=static_cast<std::uint32_t>(NativeCommandState::OwnedPending);reply_.outcome=static_cast<std::uint32_t>(NativeCommandOutcome::Unconfirmed);
        reply_.flags=NativeCommandDispatched|NativeCommandMutationPending;
        native_view_detail::display(reply_.message,"Dispatch interrupted; effect is unconfirmed. Inspect the original controller; do not resend");
    }
    // Lifecycle only: never cancel, retarget or release gameplay ownership here.
    void stop(){
        std::lock_guard lock(mutex_);stopped_=true;ready_.store(false,std::memory_order_release);queued_.store(false,std::memory_order_release);
        if(active_){reply_.state=static_cast<std::uint32_t>(NativeCommandState::Stopped);reply_.outcome=static_cast<std::uint32_t>(NativeCommandOutcome::Unconfirmed);native_view_detail::display(reply_.message,"Trainer stopped; effect and cleanup require the original controller receipt");}
        active_=false;
    }
private:
    std::atomic<bool> ready_{},queued_{};std::mutex mutex_;
    NativeMenuCommandV1 request_{};NativeMenuCommandReplyV1 reply_{};
    std::uint64_t generation_{};std::vector<NativeMenuDraftV2> drafts_;
    bool active_{},stopped_{};NativeCommandOwner owner_{};std::array<char,256> owner_id_{};
};
}
