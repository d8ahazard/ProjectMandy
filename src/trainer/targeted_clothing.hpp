// Original sequential clothing phase adapter for WardrobeFlow. No outfit rebuild.
#pragma once
#include "composition.hpp"
#include "wardrobe_flow.hpp"
namespace mandy {
struct TargetedClothingBackend {
    std::function<std::optional<CompositionSubject>()> capture;
    CompositionLookup metadata;
    std::function<int(Entity,std::uint32_t,std::uint32_t)> remove;
    std::function<std::uint32_t()> observe_remove;
    std::function<int(bool)> finish_remove;
    std::function<bool(Entity,std::uint32_t,std::uint32_t,std::uint64_t)> wear;
    std::function<WardrobeFlowJobResult(std::uint64_t)> poll_wear;
    std::function<void()> cancel_wear;
    std::function<bool(const CompositionSubject&,std::uint64_t)> recover;
    std::function<WardrobeFlowJobResult()> poll_recovery;
    std::function<bool(const CompositionSubject&,const CompositionSubject&,std::uint32_t)> resolution_equivalent;
};
class TargetedClothingBatch {
public:
    explicit TargetedClothingBatch(TargetedClothingBackend backend):api_(std::move(backend)){}
    bool begin(const WardrobeFlowSubject& subject,std::span<const WardrobeFlowChange> changes,std::uint64_t now){
        if(active_||held_||!api_.capture||!api_.metadata||!api_.remove||!api_.observe_remove||!api_.finish_remove||!api_.wear||!api_.poll_wear||!api_.cancel_wear||changes.empty()||changes.size()>256)return false;
        const auto captured=api_.capture();if(!captured||captured->ped.lo!=subject.entity.lo||captured->ped.hi!=subject.entity.hi||captured->model!=subject.model||captured->persona!=subject.persona)return fail("Actual clothing phase subject is unavailable");
        std::set<std::uint32_t> keys;
        for(const auto& change:changes){const auto registered=api_.metadata(change.part.key,change.part.state);
            if(!registered||registered->kind!=CompositionKind::Clothing||registered->category!=change.part.category||!keys.insert(change.part.key).second)return fail("Only exact positive registered garment states may enter a clothing phase");
        }
        before_=*captured;changes_.assign(changes.begin(),changes.end());index_=confirmed_=stable_=0;active_=true;held_=in_flight_=cancel_=recovering_=verified_=false;next_poll_=now;message_="Targeted clothing phase captured; one native operation at a time";return true;
    }
    void advance(std::uint64_t now){
        if(!active_||now<next_poll_)return;next_poll_=now+500;
        if(recovering_){const auto r=api_.poll_recovery();if(r.state==WardrobeFlowJobState::Pending||!r.resources_released){message_=r.message;return;}held_=active_=recovering_=false;message_=r.state==WardrobeFlowJobState::Succeeded?"Failed targeted clothing change rolled back to exact prior appearance":r.message;return;}
        if(in_flight_){
            if(removing_){const auto state=api_.observe_remove();
                if(state==UINT32_MAX||state==0){message_="Waiting for actual native target absence; no repeated removal or timeout release";return;}
                const auto result=api_.finish_remove(state==2);if(result){message_="Removal acknowledged but shared ownership cleanup is not confirmed";return;}
                held_=in_flight_=false;
                if(state==2){if(api_.recover&&api_.poll_recovery&&api_.recover(step_before_,now)){recovering_=held_=true;message_="Targeted removal changed protected state; recovering exact host-owned before snapshot";return;}return stop("Exact protected-identity recovery remains pending");}
            }else{const auto result=api_.poll_wear(now);if(result.state==WardrobeFlowJobState::Pending||!result.resources_released){message_=result.message;return;}held_=in_flight_=false;if(result.state!=WardrobeFlowJobState::Succeeded)return stop(result.message);}
            ++confirmed_;++index_;
        }
        const auto actual=api_.capture();if(!actual||!same_subject(*actual,before_)||!protected_same(*actual,before_))return stop("Native subject or protected appearance changed; no further clothing operation submitted");
        if(cancel_)return stop("Targeted clothing phase stopped after acknowledged cleanup; prior changes retained for Reset");
        if(index_&&!change_matches(*actual,changes_[index_-1]))return stop("Actual garment state changed after the previous operation's cleanup; no next mutation submitted");
        while(index_<changes_.size()){
            const auto& change=changes_[index_];const auto found=std::find_if(actual->parts.begin(),actual->parts.end(),[&](const auto& part){return part.key==change.part.key;});
            const bool selected=found!=actual->parts.end()&&found->state==change.part.state;
            if((change.kind==WardrobeFlowChangeKind::Remove&&found==actual->parts.end())||(change.kind==WardrobeFlowChangeKind::Merge&&selected)){++index_;continue;}
            if(change.kind==WardrobeFlowChangeKind::Remove&&(!selected||found->kind!=CompositionKind::Clothing))return stop("Captured clothing state changed before targeted removal");
            step_before_=*actual;auto ped=actual->ped;
            // CPed resolution is delegated to the script-thread adapter, never
            // inferred from an Entity handle inside this portable controller.
            if(change.kind==WardrobeFlowChangeKind::Remove){const int result=api_.remove(ped,change.part.key,change.part.state);if(result==8){++index_;continue;}if(result!=0&&result!=6)return stop("Positive registered clothing removal refused before submission");removing_=true;}
            else{if(!api_.wear(ped,change.part.key,change.part.state,now))return stop("Captured garment restore refused before acquisition");removing_=false;}
            held_=in_flight_=true;message_="One targeted clothing request submitted; waiting for state and protected-identity readback";return;
        }
        if(!std::all_of(changes_.begin(),changes_.end(),[&](const auto& change){return change_matches(*actual,change);}))return stop("Final actual garment states do not match the complete targeted phase");
        active_=false;verified_=true;message_="Every targeted garment change is confirmed; protected identity retained";
    }
    void cancel(){if(!active_)return;cancel_=true;if(in_flight_&&!removing_&&!recovering_)api_.cancel_wear();}
    bool active()const{return active_;}bool held()const{return held_;}bool verified()const{return verified_;}unsigned confirmed()const{return confirmed_;}
    const std::string& message()const{return message_;}
private:
    TargetedClothingBackend api_;CompositionSubject before_,step_before_;std::vector<WardrobeFlowChange> changes_;std::size_t index_{};unsigned confirmed_{},stable_{};std::uint64_t next_poll_{};
    bool active_{},held_{},in_flight_{},removing_{},cancel_{},recovering_{},verified_{};std::string message_;
    static bool change_matches(const CompositionSubject& current,const WardrobeFlowChange& change){const auto part=std::find_if(current.parts.begin(),current.parts.end(),[&](const auto& p){return p.key==change.part.key;});return change.kind==WardrobeFlowChangeKind::Remove?part==current.parts.end():part!=current.parts.end()&&part->state==change.part.state&&part->category==change.part.category&&part->kind==CompositionKind::Clothing;}
    bool protected_same(const CompositionSubject& a,const CompositionSubject& b)const{
        const auto present=[&](const auto& source,const auto& target,const auto& part){return std::any_of(target.parts.begin(),target.parts.end(),[&](const auto& p){return p.key==part.key&&p.category==part.category&&(p.state==part.state||(api_.resolution_equivalent&&api_.resolution_equivalent(source,target,part.key)));});};
        for(const auto& part:b.parts)if(part.kind!=CompositionKind::Clothing&&!present(b,a,part))return false;
        for(const auto& part:a.parts)if(part.kind!=CompositionKind::Clothing&&!present(a,b,part))return false;return true;
    }
    bool fail(std::string why){message_=std::move(why);return false;}
    void stop(std::string why){active_=false;verified_=false;message_=std::move(why);}
};
}
