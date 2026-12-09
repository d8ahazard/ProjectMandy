// Original bounded garment controller. No catalog payloads or ownership inference.
#pragma once
#include "selective_preview.hpp"
#include <algorithm>
#include <set>
#include <optional>

namespace mandy {
enum class GarmentAction { Merge,Remove };
enum class GarmentSubmission { Refused,Accepted,Uncertain };
struct GarmentChange {std::uint32_t key{},state{};GarmentAction action{GarmentAction::Merge};};
struct GarmentIdentityPart {std::uint32_t key{},state{};};
struct GarmentSubjectProfile {
    bool qualified{};std::uint32_t persona{};std::uint64_t model{};
    std::uint64_t provider_model{};std::uint32_t provider_selector{},provider_model_name{};
    std::vector<GarmentIdentityPart> protected_parts,allowed_changes;
};
struct GarmentPrepareSpec {
    ScriptWrapper wrapper;std::vector<std::uint64_t> arguments;
    std::size_t key_cell{},state_cell{};int entity_cell{-1};
    std::uint32_t descriptor_flags{0xff030401},flags_mask{0xffffffff};
    std::vector<std::uint8_t> allowed_contexts;
};
// A direct preparation owns one engine descriptor lease, without a managed
// Task. Uncertain acquisition must never be retried or blindly released.
struct GarmentDirectPreparation {
    GarmentSubmission result{GarmentSubmission::Refused};OutfitDescriptor descriptor{};
};
struct GarmentTargetSnapshot {
    Entity entity{};std::uint64_t model{},process_token{};std::uint32_t persona{},selector{};
};
struct GarmentBackend {
    std::function<bool()> qualified;
    std::function<std::uint32_t(std::uint32_t,std::uint32_t)> policy;
    std::function<GarmentSubmission(Entity,OutfitDescriptor)> merge;
    std::function<GarmentSubmission(Entity,std::uint32_t,std::uint32_t)> remove;
    std::function<GarmentSubjectProfile()> subject;
    std::function<GarmentPrepareSpec(Entity,const GarmentChange&)> prepare;
    std::function<std::string(OutfitDescriptor)> preflight;
    std::function<GarmentDirectPreparation(Entity,const GarmentChange&)> prepare_direct;
    std::uint32_t direct_descriptor_flags{0xff0f0401};
    std::function<bool(OutfitDescriptor,const GarmentChange&)> direct_descriptor_valid;
    std::function<GarmentSubmission(OutfitDescriptor)> release_direct;
    // Explicit real-entity resolver. The default player path remains unchanged.
    std::function<std::optional<GarmentTargetSnapshot>()> target_capture;
};
class GarmentController {
public:
    GarmentController(const HostApi* api,NativePort& port,MemoryReader reader,GarmentBackend backend={})
        :api_(api),port_(port),reader_(std::move(reader)),backend_(std::move(backend)),provider_task_(api),child_task_(api){}
    bool begin(std::uint64_t qualified_type,std::uint64_t now,std::vector<GarmentChange> changes,bool preview=false){
        if(active_||lease_held()||provider_task_.object()||child_task_.object()){message_="Garment operation or retained cleanup is already active";return false;}
        if(!api_||!api_->is_blocked||api_->is_blocked()||!qualified_type||!reader_||!backend_.qualified||!backend_.qualified()||!backend_.policy)return refuse("Garment candidate, profile or runtime capabilities are not qualified");
        profile_=backend_.subject?backend_.subject():female_profile();
        if(!profile_.qualified||!profile_.persona||(backend_.subject&&!profile_.model)||!profile_.provider_model||!profile_.provider_selector||!profile_.provider_model_name||profile_.protected_parts.empty()||profile_.protected_parts.size()>128||profile_.allowed_changes.size()>64||!bindings())return refuse("Actual native subject/provider profile is not qualified");
        std::set<std::uint32_t> protected_keys;for(const auto& part:profile_.protected_parts)if(!part.key||!part.state||!protected_keys.insert(part.key).second)return refuse("Native subject protected-state snapshot is invalid");
        for(const auto& part:profile_.allowed_changes)if(!part.key||!part.state)return refuse("Native subject managed-pair profile is invalid");
        if(changes.empty()||changes.size()>16)return refuse("Choose one to sixteen known clothing changes");
        std::set<std::uint32_t> keys,merge_categories;
        for(const auto& change:changes){
            const auto category=backend_.policy(change.key,change.state);
            if(!change.key||!change.state||!category||!keys.insert(change.key).second||identity_key(change.key)||(change.action!=GarmentAction::Merge&&change.action!=GarmentAction::Remove))return refuse("Unknown, duplicated or protected identity item; no script call made");
            if(!profile_.allowed_changes.empty()&&std::none_of(profile_.allowed_changes.begin(),profile_.allowed_changes.end(),[&](const auto& part){return part.key==change.key&&part.state==change.state;}))return refuse("Component pair is not qualified for the actual native subject");
            if(change.action==GarmentAction::Merge){if(!backend_.merge||!merge_categories.insert(category).second)return refuse("One merge choice per clothing category is allowed");}
            else if(!backend_.remove)return refuse("Targeted clothing removal is unavailable");
        }
        target_binding_.reset();target_=current_subject();if(!target_)return refuse("The captured native subject/persona/model is unavailable");
        if(!identity_matches())return refuse("Required native identity markers are incomplete; component changes are refused");
        const auto actual_selector=selector();if(!actual_selector)return refuse("Actual target outfit selector is unavailable");selector_before_=*actual_selector;qualified_type_=qualified_type;changes_=std::move(changes);provider_={};child_={};
        index_=completed_=skipped_=confirmed_=stable_passes_=0;active_=stopping_=in_flight_=finished_=false;preview_=preview;stop_reason_.clear();
        const ScriptWrapper wrapper{kAppearanceBuild,kAppearanceProgram,kAppearanceEntry,3,true,true};
        const std::array<std::uint64_t,3> args{profile_.provider_model,profile_.provider_selector,0};
        if(!provider_task_.begin(wrapper,args,observer(provider_),now,30000,120000))return refuse(provider_task_.message());
        active_=true;stage_="preparing-provider";next_poll_=now;deadline_=now+120000;
        message_="Preparing native subject catalogue without applying its outfit; known components only";return true;
    }
    void advance(std::uint64_t now){
        if(!active_||now<next_poll_)return;next_poll_=now+100;
        try{
            if(api_->is_blocked()){request_stop("Host blocked; garment ownership retained");stage_="cleanup-pending";message_=stop_reason_;return;}
            if(!stopping_&&now>=deadline_)request_stop("Garment operation deadline reached");
            if(!stopping_&&!same(current_subject(),target_))request_stop("Native subject/persona/model or target ped changed");
            if(in_flight_){check_submission(now);if(in_flight_)return;}
            if(stopping_){drain(now);return;}
            if(stage_=="preparing-provider"){
                provider_task_.poll(now,true);
                if(!provider_task_.active()||provider_task_.expired()){request_stop("Provider preparation did not complete within its deadline");drain(now);return;}
                if(!provider_task_.ready())return;
                const auto expected_provider=(static_cast<std::uint64_t>(profile_.provider_model_name)<<32)|profile_.provider_selector;
                if(provider_.value.low!=expected_provider||(provider_.value.high&0x040f)!=0x0404){request_stop("Native subject catalogue descriptor mismatch");drain(now);return;}
                stage_="waiting-provider-assets";asset_deadline_=now+30000;
            }
            if(stage_=="waiting-provider-assets"){
                if(now>=asset_deadline_){request_stop("Native subject catalogue asset readiness timed out");drain(now);return;}
                if(!outfit_ready(port_,provider_.value))return;
                next_change(now);return;
            }
            if(stage_=="preparing-garment"){
                child_task_.poll(now,true);
                if(!child_task_.active()||child_task_.expired()){request_stop("Garment preparation did not complete within its deadline");drain(now);return;}
                if(!child_task_.ready())return;
                const auto& change=changes_[index_];const auto expected=(static_cast<std::uint64_t>(change.state)<<32)|change.key;
                const auto context=static_cast<std::uint8_t>(child_.value.high>>16);
                const bool context_valid=prepare_.allowed_contexts.empty()||std::find(prepare_.allowed_contexts.begin(),prepare_.allowed_contexts.end(),context)!=prepare_.allowed_contexts.end();
                if(child_.value.low!=expected||(child_.value.high&prepare_.flags_mask)!=(prepare_.descriptor_flags&prepare_.flags_mask)||!context_valid){request_stop("Prepared component did not match the approved key/state/owner/context");drain(now);return;}
                stage_="waiting-garment-assets";asset_deadline_=now+30000;
            }
            if(stage_=="waiting-garment-assets"){
                if(now>=asset_deadline_){request_stop("Garment asset readiness timed out");drain(now);return;}
                if(!outfit_ready(port_,child_.value))return;
                if(backend_.preflight){const auto why=backend_.preflight(child_.value);if(!why.empty()){request_stop(why);drain(now);return;}}
                if(!identity_matches()||!selector_matches()){request_stop("Protected native identity or logical outfit changed before merge");drain(now);return;}
                GarmentSubmission result=GarmentSubmission::Uncertain;try{result=backend_.merge(target_,child_.value);}catch(...){}submit(result,now);return;
            }
            if(stage_=="checking-final"||stage_=="checking-after-provider-release")verify_final(now,stage_=="checking-after-provider-release");
        }catch(...){request_stop("Garment transport failed; no further mutation attempted");stage_="cleanup-pending";message_=stop_reason_+"; resource ownership retained";}
    }
    void cancel(std::uint64_t now){if(!active_&&!lease_held()&&!provider_task_.object()&&!child_task_.object())return;active_=true;request_stop("Garment operation stopped; earlier changes are not rolled back");next_poll_=now;advance(now);}
    bool active()const{return active_;}bool lease_held()const{return provider_.held||child_.held||direct_acquisition_uncertain_;}
    bool provider_lease_held()const{return provider_.held;}bool child_lease_held()const{return child_.held;}
    bool states_verified()const{return finished_;}bool identity_preserved()const{return finished_;}
    std::size_t completed_steps()const{return completed_;}std::size_t skipped_changes()const{return skipped_;}std::size_t confirmed_changes()const{return confirmed_;}
    const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}Entity target_player()const{return target_;}
    std::uint64_t task_object()const{return child_task_.object()?child_task_.object():provider_task_.object();}
private:
    struct Lease{OutfitDescriptor value{},candidate{};bool success_seen{},held{},release_uncertain{},direct{};unsigned stable_reads{};};
    const HostApi* api_;NativePort& port_;MemoryReader reader_;GarmentBackend backend_;GarmentSubjectProfile profile_;GarmentPrepareSpec prepare_;ScriptTask provider_task_,child_task_;
    Lease provider_,child_;Entity target_{};std::vector<GarmentChange> changes_;std::uint32_t selector_before_{};std::uint64_t qualified_type_{},next_poll_{},deadline_{},asset_deadline_{},readback_deadline_{},final_deadline_{};
    std::optional<GarmentTargetSnapshot> target_binding_;
    std::size_t index_{},completed_{},skipped_{},confirmed_{};unsigned stable_passes_{},submission_passes_{};
    bool active_{},stopping_{},in_flight_{},finished_{},preview_{},direct_acquisition_uncertain_{};std::string stage_{"idle"},message_{"No known garment operation started"},stop_reason_;
    bool refuse(std::string reason){stage_="refused";message_=std::move(reason);return false;}
    static bool same(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}
    static GarmentSubjectProfile female_profile(){GarmentSubjectProfile result;result.qualified=true;result.persona=0xd058819f;result.provider_model=0x95460bfdb3907738ull;result.provider_selector=0xefe7506b;result.provider_model_name=0xd7c0cdff;for(auto key:SelectivePreview::kIdentityKits)result.protected_parts.push_back({key,SelectivePreview::kState});return result;}
    bool identity_key(std::uint32_t key)const{return std::any_of(profile_.protected_parts.begin(),profile_.protected_parts.end(),[&](const auto& part){return part.key==key;});}
    bool bindings()const{for(auto name:{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","_GET_PERSCHAR_OUTFIT"})if(!port_.available(name))return false;return (!profile_.model||port_.available("GET_ENTITY_MODEL"))&&outfit_natives_available(port_)&&port_.available_hash(kSelectedKitStateNative);}
    std::optional<GarmentTargetSnapshot> explicit_target(){
        const auto actual=backend_.target_capture();if(!actual||!actual->entity||!actual->process_token||actual->persona!=profile_.persona||actual->model!=profile_.model||!valid(actual->entity)||port_.call("GET_ENTITY_MODEL",{actual->entity.lo,actual->entity.hi})[0]!=actual->model)return {};
        if(target_binding_&&(!same(actual->entity,target_binding_->entity)||actual->model!=target_binding_->model||actual->process_token!=target_binding_->process_token||actual->persona!=target_binding_->persona||actual->selector!=target_binding_->selector))return {};
        if(!target_binding_)target_binding_=*actual;return actual;
    }
    Entity current_subject(){if(backend_.target_capture){const auto actual=explicit_target();return actual?actual->entity:Entity{};}const auto player=port_.call("GET_PLAYER_INDEX",{})[0];if(static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0])!=profile_.persona)return {};const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!valid(ped)|| (profile_.model&&port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]!=profile_.model))return {};return ped;}
    bool valid(Entity ped){return ped&&(port_.call("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&0xff)&&(port_.call("IS_ENTITY_A_PED",{ped.lo,ped.hi})[0]&0xff);}
    std::optional<std::uint32_t> selector(){if(backend_.target_capture){const auto actual=explicit_target();return actual?std::optional<std::uint32_t>{actual->selector}:std::nullopt;}return static_cast<std::uint32_t>(port_.call("_GET_PERSCHAR_OUTFIT",{profile_.persona})[0]);}
    bool selector_matches(){const auto actual=selector();return actual&&*actual==selector_before_;}
    bool identity_matches(){if(!valid(target_))return false;for(const auto& part:profile_.protected_parts)if(selected_kit_state(port_,target_,part.key)!=part.state)return false;return true;}
    ScriptTask::Observer observer(Lease& lease){return [this,&lease](std::uint64_t object){
        const auto result=inspect_outfit_task(reader_,object,qualified_type_);
        if(result.state==MeasuredTaskState::Pending)return TaskObservation{};
        if(result.state==MeasuredTaskState::Invalid)return TaskObservation{TaskObservation::State::Refused,"Task metadata/status refused"};
        if(result.state!=MeasuredTaskState::Success)return TaskObservation{TaskObservation::State::Failed,"Measured Task canceled/faulted"};
        if(!lease.success_seen){lease.success_seen=true;return TaskObservation{};}
        if(!static_cast<std::uint32_t>(result.descriptor.low)){lease.stable_reads=0;return TaskObservation{};}
        if(lease.candidate.low==result.descriptor.low&&lease.candidate.high==result.descriptor.high)++lease.stable_reads;else{lease.candidate=result.descriptor;lease.stable_reads=1;}
        if(lease.stable_reads<2)return TaskObservation{};lease.value=result.descriptor;lease.held=true;return TaskObservation{TaskObservation::State::Complete,"Stable garment resource acquired"};
    };}
    void next_change(std::uint64_t now){
        while(index_<changes_.size()){
            const auto& change=changes_[index_];const auto selected=selected_kit_state(port_,target_,change.key);
            if((change.action==GarmentAction::Merge&&selected==change.state)||(change.action==GarmentAction::Remove&&selected==0)){++index_;++skipped_;continue;}
            if(change.action==GarmentAction::Remove){
                if(selected!=change.state){request_stop("Selected clothing state is outside the known removal policy");drain(now);return;}
                if(!identity_matches()||!selector_matches()){request_stop("Protected native identity or logical selector changed before removal");drain(now);return;}
                GarmentSubmission result=GarmentSubmission::Uncertain;try{result=backend_.remove(target_,change.key,change.state);}catch(...){}submit(result,now);return;
            }
            child_={};
            if(backend_.prepare_direct){
                const bool recipe=backend_.direct_descriptor_flags==0xff0f0002;
                if((!recipe&&backend_.direct_descriptor_flags!=0xff030401&&backend_.direct_descriptor_flags!=0xff0f0401)||(recipe&&(!backend_.direct_descriptor_valid||!backend_.release_direct))){request_stop("Direct component descriptor/ownership profile refused before acquisition");drain(now);return;}
                GarmentDirectPreparation acquired;try{acquired=backend_.prepare_direct(target_,change);}catch(...){acquired.result=GarmentSubmission::Uncertain;}
                if(acquired.result==GarmentSubmission::Uncertain){direct_acquisition_uncertain_=true;request_stop("Direct engine lease acquisition is uncertain; no retry or blind release");drain(now);return;}
                if(acquired.result!=GarmentSubmission::Accepted){request_stop("Direct engine preparation refused before acquiring a lease");drain(now);return;}
                const auto expected=(static_cast<std::uint64_t>(change.state)<<32)|change.key;
                bool descriptor_valid=!recipe&&acquired.descriptor.low==expected;
                if(recipe&&static_cast<std::uint32_t>(acquired.descriptor.low)&&!(acquired.descriptor.low>>32))try{descriptor_valid=backend_.direct_descriptor_valid(acquired.descriptor,change);}catch(...){}
                if(!descriptor_valid||acquired.descriptor.high!=backend_.direct_descriptor_flags){direct_acquisition_uncertain_=true;request_stop("Direct acquisition returned an unexpected descriptor; ownership retained for diagnosis");drain(now);return;}
                child_.value=acquired.descriptor;child_.held=true;child_.direct=true;
                stage_="waiting-garment-assets";asset_deadline_=now+30000;message_=progress()+"; direct engine lease acquired, awaiting readiness";return;
            }
            if(backend_.prepare)prepare_=backend_.prepare(target_,change);
            else{prepare_={};prepare_.wrapper={kAppearanceBuild,kAppearanceProgram,kSelectiveEntry,5,true,true};prepare_.arguments={0,change.key,change.state,0,0};prepare_.key_cell=1;prepare_.state_cell=2;}
            if(!valid_prepare(change)){request_stop("Measured component preparation argument/descriptor contract refused");drain(now);return;}
            if(!child_task_.begin(prepare_.wrapper,prepare_.arguments,observer(child_),now,30000,120000)){request_stop("Component preparation wrapper refused");drain(now);return;}
            stage_="preparing-garment";message_=progress()+"; preparing a known clothing item";return;
        }
        stage_="checking-final";final_deadline_=now+5000;stable_passes_=0;message_=progress()+"; checking garments and all Mandy identity selections together";
    }
    bool valid_prepare(const GarmentChange& change)const{
        const auto& spec=prepare_;if(!spec.wrapper.wrapper_verified||!spec.wrapper.task_observer_verified||spec.wrapper.game_build!=kAppearanceBuild||spec.wrapper.program_hash!=kAppearanceProgram||spec.wrapper.code_offset>=0x30528||!spec.wrapper.code_offset||spec.arguments.empty()||spec.arguments.size()>16||spec.wrapper.argument_cells!=spec.arguments.size()||spec.key_cell>=spec.arguments.size()||spec.state_cell>=spec.arguments.size()||spec.arguments[spec.key_cell]!=change.key||spec.arguments[spec.state_cell]!=change.state)return false;
        if(spec.entity_cell>=0){const auto at=static_cast<std::size_t>(spec.entity_cell);if(at+1>=spec.arguments.size()||spec.arguments[at]!=target_.lo||spec.arguments[at+1]!=target_.hi)return false;}
        if(spec.flags_mask!=0xffffffff&&spec.flags_mask!=0xff00ffff)return false;
        if((spec.descriptor_flags&0xff00ffff)!=0xff000401)return false;
        if(spec.flags_mask==0xff00ffff&&spec.allowed_contexts.empty())return false;
        for(auto context:spec.allowed_contexts)if(context!=1&&context!=3&&context!=7&&context!=15)return false;
        return true;
    }
    void submit(GarmentSubmission result,std::uint64_t now){
        if(result==GarmentSubmission::Refused){request_stop("Known garment adapter refused the operation");drain(now);return;}
        in_flight_=true;submission_passes_=0;stage_="checking-submission";readback_deadline_=now+5000;
        message_=result==GarmentSubmission::Accepted?"Garment request accepted; resource retained through selected-state readback":"Garment submission uncertain; no retry; ownership retained through readback";
    }
    void check_submission(std::uint64_t now){
        if(!valid(target_)){request_stop("Target ped is unavailable; queued result cannot be confirmed");stage_="queued-cleanup-unresolved";message_=stop_reason_+"; prepared ownership retained";return;}
        const auto& change=changes_[index_];const auto actual=selected_kit_state(port_,target_,change.key);const auto expected=change.action==GarmentAction::Merge?change.state:0;
        if(actual!=expected){submission_passes_=0;if(now>=readback_deadline_){request_stop("Queued clothing change remains unconfirmed; no repeated mutation");stage_="queued-cleanup-unresolved";message_=stop_reason_+"; resource ownership retained";}return;}
        if(++submission_passes_<2)return;
        in_flight_=false;
        if(!release_task(child_task_,child_)){request_stop("Garment readback matched but resource cleanup is unconfirmed");return;}
        ++completed_;++index_;
        if(!stopping_&&(!identity_matches()||!selector_matches()))request_stop("Component operation changed protected native identity or logical outfit selector; earlier effects are not rolled back");
        if(!stopping_)next_change(now);
    }
    bool desired_matches(){
        confirmed_=0;if(!identity_matches()||!selector_matches())return false;
        for(const auto& change:changes_){const auto actual=selected_kit_state(port_,target_,change.key);if(actual==(change.action==GarmentAction::Merge?change.state:0))++confirmed_;}
        return confirmed_==changes_.size();
    }
    void verify_final(std::uint64_t now,bool released){
        if(!desired_matches()){stable_passes_=0;if(now>=final_deadline_){request_stop("Final simultaneous garment/identity/selector verification failed");drain(now);}return;}
        if(++stable_passes_<2)return;
        if(!released){
            if(!release_task(provider_task_,provider_)){request_stop("Provider cleanup is unconfirmed");drain(now);return;}
            stage_="checking-after-provider-release";stable_passes_=0;final_deadline_=now+5000;message_="Checking clothing and Mandy identity after provider release";return;
        }
        active_=false;finished_=true;stage_="states-confirmed";message_=(preview_?std::string("Live preview states confirmed"):std::string("Known component states confirmed"))+"; protected subject identity selections/selector retained; visual fit and unknown scene clothing remain unverified";
    }
    bool release_task(ScriptTask& task,Lease& lease){
        if(lease.release_uncertain)return false;
        if(lease.held){
            if(lease.direct&&backend_.release_direct){GarmentSubmission result=GarmentSubmission::Uncertain;try{result=backend_.release_direct(lease.value);}catch(...){}if(result!=GarmentSubmission::Accepted){lease.release_uncertain=result==GarmentSubmission::Uncertain;return false;}}
            else try{outfit_release(port_,lease.value);}catch(...){lease.release_uncertain=true;return false;}
            lease.held=false;
        }
        task.shutdown();return task.object()==0;
    }
    bool drain_task(ScriptTask& task,Lease& lease,std::uint64_t now){if(task.active()&&!task.ready())task.poll(now,true);if(task.active()&&!task.ready())return false;return release_task(task,lease);}
    void request_stop(std::string reason){if(!stopping_)stop_reason_=std::move(reason);stopping_=true;}
    void drain(std::uint64_t now){
        if(direct_acquisition_uncertain_){stage_="direct-acquisition-unresolved";message_=stop_reason_+"; provider ownership retained; restart required to resolve uncertain acquisition";return;}
        if(in_flight_){stage_="queued-cleanup-unresolved";message_=stop_reason_+"; accepted/uncertain queued result retained until readback";return;}
        stage_="draining-garment";if(!drain_task(child_task_,child_,now)){message_=stop_reason_+"; child ownership retained until terminal once-only cleanup";return;}
        stage_="draining-provider";if(!drain_task(provider_task_,provider_,now)){message_=stop_reason_+"; provider retained after child cleanup";return;}
        active_=false;finished_=false;stage_=completed_?"partial":"stopped";message_=stop_reason_+"; "+progress()+"; provider released last; no rollback claimed";
    }
    std::string progress()const{return std::to_string(completed_)+" completed, "+std::to_string(skipped_)+" already matched of "+std::to_string(changes_.size())+" known clothing changes";}
};
}
