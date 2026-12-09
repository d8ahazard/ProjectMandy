// Original body-typed wardrobe workflow. It selects no game variant itself.
#pragma once
#include "host_abi.hpp"
#include <algorithm>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace mandy {
enum class NativeBodyType { Female,Male,Unsupported };
struct WardrobeFlowSubject {Entity entity{};std::uint64_t model{};std::uint32_t persona{};NativeBodyType body{NativeBodyType::Unsupported};std::string profile;};
struct WardrobeFlowPart {std::uint32_t key{},state{},category{};};
struct WardrobeFlowSnapshot {
    bool supported{};std::string reason;WardrobeFlowSubject subject;std::uint32_t selector{};
    std::vector<WardrobeFlowPart> identity,clothing,native_parts,required_parts;
    bool complete_clothing_coverage{};
};
enum class WardrobeFlowPhase { EnableNativeParts,ClearClothing,RestoreClothing,RemoveAddedParts };
enum class WardrobeFlowChangeKind { Merge,Remove };
struct WardrobeFlowChange {WardrobeFlowPart part;WardrobeFlowChangeKind kind{WardrobeFlowChangeKind::Merge};};
enum class WardrobeFlowJobState { Pending,Succeeded,Failed };
struct WardrobeFlowJobResult {WardrobeFlowJobState state{WardrobeFlowJobState::Pending};bool resources_released{};std::string message;};
struct WardrobeFlowStart {bool accepted{};std::string message;};
struct WardrobeFlowBackend {
    // Capture must use the actual native subject/profile. UI body filters and
    // save ownership are deliberately absent from this interface.
    std::function<WardrobeFlowSnapshot()> capture;
    std::function<WardrobeFlowStart(const WardrobeFlowSubject&,WardrobeFlowPhase,const std::vector<WardrobeFlowChange>&)> begin;
    std::function<WardrobeFlowJobResult()> poll;
    std::function<void()> cancel;
    // Optional measured resolution only; actual snapshot states are retained.
    std::function<bool(WardrobeFlowPart,WardrobeFlowPart)> resolution_equivalent;
    std::function<bool()> exact_restore;
    bool force_restore_operation{};
};
class WardrobeFlow {
public:
    explicit WardrobeFlow(WardrobeFlowBackend backend={}):backend_(std::move(backend)){}
    bool remember(){
        if(active_||!owned_additions_.empty()){message_="Finish/reset existing body ownership before capturing another outfit";return false;}
        WardrobeFlowSnapshot current;try{current=capture();}catch(...){message_="Actual outfit capture failed";return false;}
        if(!validate(current)){message_=current.reason.empty()?"Actual subject/outfit is unqualified":current.reason;return false;}
        baseline_=current;baseline_native_=current.native_parts;baseline_valid_=true;verified_=false;stage_="captured";message_="Current outfit captured without changing clothing";return true;
    }
    bool clear(std::uint64_t now){
        if(active_){message_="Wardrobe workflow is already active";return false;}
        WardrobeFlowSnapshot captured;try{captured=capture();}catch(...){message_="Native subject capture failed; no wardrobe phase started";return false;}if(!validate(captured)){message_=captured.reason.empty()?"Actual subject/native body recipe is unsupported":captured.reason;return false;}
        if(baseline_valid_&&!same_subject(captured.subject,baseline_.subject)&&!owned_additions_.empty()){message_="Reset the previous subject's addon-owned parts before starting another subject";return false;}
        if(!baseline_valid_||!same_subject(captured.subject,baseline_.subject))owned_additions_.clear();
        baseline_=captured;baseline_valid_=true;baseline_native_.clear();
        // A second Clear captures the new outfit, but does not relabel a part
        // this addon already added as a pre-existing user/body component.
        for(const auto& part:captured.native_parts)if(!contains(owned_additions_,part))baseline_native_.push_back(part);
        active_=true;resetting_=cancel_requested_=cancel_sent_=job_active_=false;verified_=false;next_poll_=now;
        additions_.clear();
        return clear_clothing(captured);
    }
    bool reset(std::uint64_t now){
        if(active_){message_="Wardrobe workflow is already active";return false;}
        const auto refused=[&](std::string reason){verified_=false;stage_="reset-refused";message_=std::move(reason);return false;};
        if(!baseline_valid_)return refused("No outfit has been captured by Clear for this subject");
        WardrobeFlowSnapshot current;try{current=capture();}catch(...){return refused("Native subject capture failed; Reset did not start");}if(!valid_current(current))return refused("Captured outfit belongs to another or unsupported native subject");
        active_=true;resetting_=true;cancel_requested_=cancel_sent_=job_active_=false;verified_=false;next_poll_=now;
        // Uncover addon-owned native parts before asking a selected-state
        // backend to remove them. Clothing can mask an otherwise active part.
        if(!owned_additions_.empty()&&!current.clothing.empty())return clear_clothing(current);
        if(!owned_additions_.empty())return remove_added(current);
        return restore_clothing(current);
    }
    void advance(std::uint64_t now){
        if(!active_||now<next_poll_)return;next_poll_=now+100;
        if(!job_active_){fail("Workflow lost its active backend operation");return;}
        try{
            const auto result=backend_.poll();
            if(result.state==WardrobeFlowJobState::Pending||!result.resources_released){if(!result.message.empty())message_=result.message;return;}
            job_active_=false;auto current=capture();
            if(phase_==WardrobeFlowPhase::EnableNativeParts&&same_subject(current.subject,baseline_.subject))for(const auto& added:additions_)if(contains(current.native_parts,added)&&!contains(owned_additions_,added))owned_additions_.push_back(added);
            if(!valid_current(current)){fail("Native subject/identity/selector changed; no further workflow edits attempted");return;}
            if(cancel_requested_){fail("Workflow stopped after backend cleanup; earlier changes were not rolled back");return;}
            if(result.state!=WardrobeFlowJobState::Succeeded){fail(result.message.empty()?"Backend operation failed after cleanup; Reset retains its captured baseline":result.message);return;}
            if(phase_==WardrobeFlowPhase::EnableNativeParts){
                if(!all_present(current.native_parts,baseline_.required_parts)){fail("Native body selections remain unconfirmed after clothing clear");return;}
                verify_clear(current);
            }else if(phase_==WardrobeFlowPhase::ClearClothing){
                if(!current.clothing.empty()){fail("Known clothing was not cleared; native-part phase did not start");return;}
                if(resetting_)remove_added(current);else enable_missing(current);
            }
            else if(phase_==WardrobeFlowPhase::RestoreClothing){
                if(!same_set(current.clothing,baseline_.clothing)){fail("Captured known outfit has not been restored; body ownership retained");return;}
                verify_reset(current);
            }else restore_clothing(current);
        }catch(...){cancel_requested_=true;message_="Workflow backend raised an exception; waiting for confirmed cleanup";if(!cancel_sent_){cancel_sent_=true;try{backend_.cancel();}catch(...){}}}
    }
    void cancel(){if(!active_)return;cancel_requested_=true;message_="Workflow stop requested; waiting for backend resources";if(job_active_&&!cancel_sent_){cancel_sent_=true;try{backend_.cancel();}catch(...){message_="Stop request uncertain; backend ownership still pending";}}else if(!job_active_)fail("Workflow stopped; no rollback claimed");}
    bool active()const{return active_;}bool verified()const{return verified_;}bool has_baseline()const{return baseline_valid_;}
    bool resetting()const{return resetting_;}std::size_t addon_parts()const{return owned_additions_.size();}
    const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}
    const WardrobeFlowSnapshot& baseline()const{return baseline_;}
private:
    WardrobeFlowBackend backend_;WardrobeFlowSnapshot baseline_;std::vector<WardrobeFlowPart> baseline_native_,owned_additions_,additions_;
    bool active_{},baseline_valid_{},resetting_{},cancel_requested_{},cancel_sent_{},job_active_{},verified_{};
    std::uint64_t next_poll_{};WardrobeFlowPhase phase_{};std::string stage_{"idle"},message_{"No Clear/Reset workflow started"};
    static bool same_subject(const WardrobeFlowSubject& a,const WardrobeFlowSubject& b){return a.entity&&b.entity&&a.entity.lo==b.entity.lo&&a.entity.hi==b.entity.hi&&a.model==b.model&&a.persona==b.persona&&a.body==b.body&&a.profile==b.profile;}
    static bool equal(WardrobeFlowPart a,WardrobeFlowPart b){return a.key==b.key&&a.state==b.state&&a.category==b.category;}
    bool contains(const std::vector<WardrobeFlowPart>& parts,WardrobeFlowPart part)const{return std::any_of(parts.begin(),parts.end(),[&](const auto& value){return equal(value,part)||(value.key==part.key&&value.category==part.category&&backend_.resolution_equivalent&&backend_.resolution_equivalent(value,part));});}
    bool all_present(const std::vector<WardrobeFlowPart>& actual,const std::vector<WardrobeFlowPart>& required)const{return std::all_of(required.begin(),required.end(),[&](const auto& value){return contains(actual,value);});}
    bool same_set(const std::vector<WardrobeFlowPart>& a,const std::vector<WardrobeFlowPart>& b)const{return a.size()==b.size()&&all_present(a,b);}
    static std::vector<WardrobeFlowChange> merge(const std::vector<WardrobeFlowPart>& parts){std::vector<WardrobeFlowChange> result;for(const auto& part:parts)result.push_back({part,WardrobeFlowChangeKind::Merge});return result;}
    WardrobeFlowSnapshot capture(){if(!backend_.capture)return {};return backend_.capture();}
    bool validate(WardrobeFlowSnapshot& snapshot)const{
        if(!snapshot.supported||!snapshot.subject.entity||!snapshot.subject.model||!snapshot.subject.persona||snapshot.subject.profile.empty()||snapshot.subject.body==NativeBodyType::Unsupported||snapshot.identity.empty()||snapshot.identity.size()>128||snapshot.clothing.size()>128||snapshot.native_parts.size()>16||snapshot.required_parts.empty()||snapshot.required_parts.size()>16||!backend_.begin||!backend_.poll||!backend_.cancel)return false;
        std::set<std::uint32_t> identity,clothing,categories,native;
        for(const auto& part:snapshot.identity)if(!part.key||!part.state||!identity.insert(part.key).second)return false;
        for(const auto& part:snapshot.clothing)if(!part.key||!part.state||!part.category||identity.contains(part.key)||!clothing.insert(part.key).second||!categories.insert(part.category).second)return false;
        for(const auto& part:snapshot.native_parts)if(!part.key||!part.state||!part.category||identity.contains(part.key)||clothing.contains(part.key)||!native.insert(part.key).second)return false;
        std::set<std::uint32_t> required;
        for(const auto& part:snapshot.required_parts){if(!part.key||!part.state||!part.category||identity.contains(part.key)||clothing.contains(part.key)||!required.insert(part.key).second)return false;for(const auto& actual:snapshot.native_parts)if(actual.key==part.key&&!equal(actual,part))return false;}
        return true;
    }
    bool valid_current(WardrobeFlowSnapshot& current)const{return validate(current)&&same_subject(current.subject,baseline_.subject)&&current.selector==baseline_.selector&&all_present(current.identity,baseline_.identity);}
    bool start(WardrobeFlowPhase phase,std::vector<WardrobeFlowChange> changes){
        phase_=phase;stage_=phase==WardrobeFlowPhase::EnableNativeParts?"enabling-native-parts":phase==WardrobeFlowPhase::ClearClothing?"clearing-clothing":phase==WardrobeFlowPhase::RestoreClothing?"restoring-captured-outfit":"removing-addon-parts";
        try{const auto result=backend_.begin(baseline_.subject,phase,changes);if(!result.accepted){fail(result.message.empty()?"Backend refused workflow phase":result.message);return false;}job_active_=true;message_=result.message.empty()?"Workflow phase queued; actual readback and cleanup are still pending":result.message;return true;}
        catch(...){job_active_=active_=true;cancel_requested_=true;stage_="uncertain-start-cleanup";message_="Workflow phase start was uncertain; waiting for backend cleanup without reexecution";if(!cancel_sent_){cancel_sent_=true;try{backend_.cancel();}catch(...){}}return true;}
    }
    bool clear_clothing(const WardrobeFlowSnapshot& current){
        std::vector<WardrobeFlowChange> changes;for(const auto& part:current.clothing)changes.push_back({part,WardrobeFlowChangeKind::Remove});
        if(changes.empty())return resetting_?remove_added(current):enable_missing(current);return start(WardrobeFlowPhase::ClearClothing,std::move(changes));
    }
    bool enable_missing(const WardrobeFlowSnapshot& current){
        additions_.clear();for(const auto& required:baseline_.required_parts)if(!contains(current.native_parts,required))additions_.push_back(required);
        if(additions_.empty()){verify_clear(current);return verified_;}return start(WardrobeFlowPhase::EnableNativeParts,merge(additions_));
    }
    bool restore_clothing(const WardrobeFlowSnapshot& current){
        std::vector<WardrobeFlowChange> changes;
        for(const auto& part:current.clothing)if(!contains(baseline_.clothing,part))changes.push_back({part,WardrobeFlowChangeKind::Remove});
        for(const auto& part:baseline_.clothing)if(!contains(current.clothing,part))changes.push_back({part,WardrobeFlowChangeKind::Merge});
        if(changes.empty()&&!backend_.force_restore_operation){verify_reset(current);return verified_;}return start(WardrobeFlowPhase::RestoreClothing,std::move(changes));
    }
    bool remove_added(const WardrobeFlowSnapshot& current){
        std::vector<WardrobeFlowChange> changes;for(const auto& part:owned_additions_)if(contains(current.native_parts,part))changes.push_back({part,WardrobeFlowChangeKind::Remove});
        if(changes.empty())return restore_clothing(current);return start(WardrobeFlowPhase::RemoveAddedParts,std::move(changes));
    }
    void verify_clear(const WardrobeFlowSnapshot& current){
        if(!current.clothing.empty()||!all_present(current.native_parts,baseline_.required_parts)){fail("Clear did not confirm known clothing absence and native body selections");return;}
        active_=job_active_=false;verified_=true;stage_="cleared";message_=current.complete_clothing_coverage?"Captured clothing cleared; qualified native parts selected":"Recognised clothing cleared; qualified native parts selected; unknown categories retained";
    }
    void verify_reset(const WardrobeFlowSnapshot& current){
        if(backend_.exact_restore&&!backend_.exact_restore()){fail("Captured outfit/body resolution is not exactly restored; original baseline retained");return;}
        if(!same_set(current.clothing,baseline_.clothing)||!all_present(current.native_parts,baseline_native_)||std::any_of(owned_additions_.begin(),owned_additions_.end(),[&](const auto& part){return contains(current.native_parts,part);})){fail("Reset did not confirm captured clothes and addon-only body cleanup");return;}
        owned_additions_.clear();active_=job_active_=false;verified_=true;stage_="reset";message_="Captured known outfit restored; only addon-added native parts removed; pre-existing parts preserved";
    }
    void fail(std::string reason){active_=job_active_=false;verified_=false;stage_=cancel_requested_?"stopped":"failed";message_=std::move(reason);}
};
}
