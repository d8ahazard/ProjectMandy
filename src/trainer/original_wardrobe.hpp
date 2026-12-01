// Original host-owned outfit baseline port. No caller-authored source recipe
// is accepted by the host: capture/restore use an opaque actual-actor token.
#pragma once
#include "composition.hpp"
#include "wardrobe_flow.hpp"
#include <set>
namespace mandy {
struct OriginalWardrobeFunctions {
    std::uint32_t(*capability)(){};
    int(*capture)(std::uint64_t,std::uint64_t,std::uint64_t*){};
    int(*original)(std::uint64_t,std::uint64_t,std::uint64_t,void*,std::uint32_t,std::uint32_t*){};
    int(*prepare)(std::uint64_t,std::uint64_t,std::uint64_t,void*){};
    std::uint32_t(*matches)(std::uint64_t,std::uint64_t,std::uint64_t,std::uint64_t,std::uint32_t){};
    std::uint32_t(*verified)(std::uint64_t,std::uint64_t,std::uint64_t){};
    int(*release)(std::uint64_t,std::uint64_t,std::uint64_t){};
    int(*recapture)(std::uint64_t,std::uint64_t,std::uint64_t,std::uint64_t*){};
};
class OriginalWardrobe {
public:
    OriginalWardrobe(CompositionBackend engine,OriginalWardrobeFunctions functions,std::function<std::uint64_t(Entity)> pointer,std::uint64_t session)
        :engine_(std::move(engine)),functions_(functions),pointer_(std::move(pointer)),session_(session){}
    bool capture(const CompositionSubject& before){
        if(held()||!capable()||!before.ped||!before.process_token||before.parts.empty()||before.parts.size()>128){message_="Qualified original outfit capture is unavailable; no clothing changed";return false;}
        for(const auto& p:before.parts)if(!p.registered||!p.source_provenance||p.source_basis!=CompositionSource::ActualActor||!p.requested_state){message_="Actual outfit source receipt is unavailable; no clothing changed";return false;}
        const auto ped=pointer_(before.ped);if(!ped){message_="Actual captured actor pointer is unavailable";return false;}
        std::uint64_t next=0;const int code=token_?(functions_.recapture?functions_.recapture(token_,ped,session_,&next):5):functions_.capture(ped,session_,&next);
        if(code||!next){message_=code==3?"Current outfit source is unsupported by the qualified baseline constructor; previous baseline retained":"Original snapshot capture refused; previous baseline retained";return false;}
        token_=next;ped_=ped;captured_=false;
        std::array<CompositionRow,128> rows{};std::uint32_t count=0;
        bool exact=functions_.original(token_,ped_,session_,rows.data(),128,&count)==0&&count==before.parts.size();
        CompositionSubject authoritative=before;authoritative.parts.clear();std::set<std::uint32_t> keys;
        for(std::uint32_t i=0;exact&&i<count;++i){const auto& row=rows[i];const auto found=std::find_if(before.parts.begin(),before.parts.end(),[&](const auto& p){return p.key==row.key&&p.state==row.selected_state&&p.category==row.category;});
            exact=row.state&&row.selected_state&&keys.insert(row.key).second&&found!=before.parts.end();
            if(exact){auto p=*found;p.requested_state=row.state;p.context=row.context;p.source_extra=row.extra;p.source_provenance=true;p.source_basis=CompositionSource::ActualActor;authoritative.parts.push_back(p);}}
        if(!exact){message_="New host snapshot could not be bound to the captured subject; retry capture; no clothing changed";return false;}
        before_=std::move(authoritative);captured_=true;controller_=std::make_unique<CompositionController>(backend());message_="Original actual outfit baseline captured";return true;
    }
    WardrobeFlowStart restore(std::uint64_t now){
        if(!valid()||!controller_||held()||!capable())return {false,"Original outfit authority is unavailable or still owns an operation"};
        const bool accepted=controller_->recovery_pending()?controller_->recover(now):controller_->recover_external(before_,now);
        next_poll_=now;message_=accepted?"Restoring captured outfit from its original source":controller_->message();return {accepted||controller_->active()||controller_->lease_held(),message_};
    }
    WardrobeFlowJobResult poll(std::uint64_t now){
        if(!controller_)return {WardrobeFlowJobState::Failed,true,"Original outfit restore was not started"};
        if(held()&&now<next_poll_)return {WardrobeFlowJobState::Pending,false,message_};next_poll_=now+500;
        controller_->advance(now);message_=controller_->message();
        if(held())return {WardrobeFlowJobState::Pending,false,message_};
        const bool restored=controller_->rollback_verified()&&verified();
        if(restored)message_="Captured outfit restored; native body conditions confirmed; resources released";
        if(!restored&&controller_->rollback_verified())message_="Engine cleanup completed but exact original outfit is not host-verified";
        return {restored?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,true,message_};
    }
    void cancel(){if(controller_)controller_->cancel();}
    bool held()const{return controller_&&(controller_->active()||controller_->lease_held());}
    bool verified()const{return valid()&&capable()&&functions_.verified(token_,ped_,session_)==1;}
    bool discard(bool exact){
        if(!token_)return true;if(held()||(exact&&!verified())||!functions_.release||functions_.release(token_,ped_,session_))return false;
        token_=ped_=0;captured_=false;controller_.reset();return true;
    }
    bool valid()const{return token_&&captured_;}
    std::optional<CompositionSubject> snapshot()const{return valid()?std::optional{before_}:std::nullopt;}
    std::uint64_t token()const{return token_;}const std::string& message()const{return message_;}
private:
    CompositionBackend engine_;OriginalWardrobeFunctions functions_;std::function<std::uint64_t(Entity)> pointer_;
    std::uint64_t session_{},token_{},ped_{},next_poll_{};bool captured_{};CompositionSubject before_;std::unique_ptr<CompositionController> controller_;std::string message_;
    bool capable()const{return session_&&pointer_&&engine_.qualified&&engine_.qualified()&&functions_.capability&&functions_.capability()==1&&functions_.capture&&functions_.original&&functions_.prepare&&functions_.matches&&functions_.verified&&functions_.release;}
    CompositionBackend backend(){
        auto out=engine_;
        out.owned=[this](OutfitDescriptor d,const CompositionPlan&){return capable()&&functions_.matches(token_,ped_,session_,d.low,d.high)==1;};
        out.restore_before=[this](const CompositionPlan& plan){
            if(!capable()||!same_subject(plan.before,before_)||pointer_(plan.before.ped)!=ped_)return CompositionPrepared{};
            OutfitDescriptor d{};const int code=functions_.prepare(token_,ped_,session_,&d);
            return CompositionPrepared{code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused,code==0?d:OutfitDescriptor{}};};
        return out;
    }
};
struct OriginalWardrobeHooks {
    std::function<bool(const CompositionSubject&)> capture;
    std::function<WardrobeFlowStart()> restore;
    std::function<WardrobeFlowJobResult()> poll;
    std::function<void()> cancel;
    std::function<bool()> held,verified;
    std::function<bool(bool)> discard;
    std::function<bool()> valid;
    std::function<std::optional<CompositionSubject>()> snapshot;
    std::function<std::string()> message;
};
}
