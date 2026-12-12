// SPDX-License-Identifier: GPL-3.0-or-later
// Original current-player transactions, including preparation of an owned new
// actor for the game's replacement routine. No raw queue/global writes, input
// suppression, persistent freezing, arbitrary NPC possession or implicit
// persona changes. Owned-candidate alignment can suppress only its exact
// current-player collision pair for the engine's proven temporary lifetime.
#pragma once
#include "host_abi.hpp"
#include "player_handoff_probe.hpp"
#include "player_handoff_vm.hpp"
#include "player_handoff_schedule.hpp"
#include "../features/spawn_host_adapter.hpp"
#include <cmath>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <functional>
#include <optional>
#include <memory>
#include <string>
#include <utility>

namespace mandy {
struct PlayerTransformSnapshot {
    Entity actor{};
    std::uint64_t process_token{},model{};
    std::uint32_t player_index{},persona{};
    Vec3 position{};
    float heading{};
    std::uint64_t health{};
    bool camera_observed{},gameplay_camera{};
};
struct PlayerTransformRequest { std::uint64_t model{},correlation{}; };
enum class PlayerTransformSubmission { Refused, Attempted };
enum class PlayerTransformPhase { Idle, Streaming, AwaitingModel, Releasing, Complete, Failed, Cancelled };
struct PlayerTransformResult {
    PlayerTransformPhase phase{PlayerTransformPhase::Idle};
    bool ok{},pending{},submitted{},model_changed{},resources_released{true},cancel_requested{};
    // Model readback is not evidence of species-specific movement/animation.
    bool physical_controls_verified{};
    bool persona_changed{},story_identity_preserved{};
    std::uint64_t correlation{},requested_model{},original_model{},confirmed_model{};
    Entity current_actor{};
    PlayerTransformSnapshot before{},after{};
    std::string message;
    bool owned_player_confirmed{},camera_matches_before{},camera_confirmation_observed{};
    unsigned agreeing_reads{};
};
struct PlayerTransformHooks {
    std::function<std::string()> blocker;
    std::function<std::optional<PlayerTransformSnapshot>()> observe;
    std::function<bool(std::uint64_t)> request_model,model_ready,release_model;
    std::function<PlayerTransformSubmission(const PlayerTransformSnapshot&,std::uint64_t)> submit;
    std::function<void(std::uint64_t)> reconcile;
    std::function<std::string()> diagnostic;
    std::function<bool(const PlayerTransformSnapshot&,const PlayerTransformSnapshot&,std::uint64_t)> confirm_owned_player;
    bool owned_confirmation_required{};
    std::function<bool(const PlayerTransformSnapshot&)> validate_existing;
    std::function<PlayerTransformSubmission(const PlayerTransformSnapshot&,const PlayerTransformSnapshot&)> submit_existing;
    std::function<bool(const PlayerTransformSnapshot&,const PlayerTransformSnapshot&)> confirm_existing;
    std::function<bool()> submission_refused;
};
class PlayerTransformController {
public:
    explicit PlayerTransformController(PlayerTransformHooks hooks):hooks_(std::move(hooks)){}
    bool active()const{return result_.pending;}
    bool continuation_requested()const{return continuation_requested_;}
    const PlayerTransformResult& result()const{return result_;}
    bool returning_existing()const{return returning_existing_;}
    bool begin_return_existing(const PlayerTransformSnapshot& target,std::uint64_t correlation,std::uint64_t now){
        if(active()||!correlation||correlation==last_correlation_)return false;
        auto refuse=[&](const char* why){result_={};result_.phase=PlayerTransformPhase::Failed;result_.message=why;return false;};
        if(!target.actor||!target.model||!target.process_token||!canonical_persona(target.persona)||!hooks_.validate_existing||!hooks_.submit_existing||!hooks_.confirm_existing)
            return refuse("No captured canonical original body is available; no replacement body was spawned");
        try{
            const auto before=hooks_.observe?hooks_.observe():std::nullopt;
            if(!before||before->process_token!=target.process_token||before->player_index!=target.player_index||!hooks_.validate_existing(target))
                return refuse("Captured original body is absent, changed or not qualified in this process");
            result_={};result_.before=*before;result_.after=*before;result_.current_actor=before->actor;result_.original_model=before->model;
            result_.requested_model=target.model;result_.correlation=correlation;result_.pending=true;result_.phase=PlayerTransformPhase::AwaitingModel;
            result_.message="Returning to the exact captured original body; no model creation or pose write";
            last_correlation_=correlation;return_target_=target;return_noop_=exact_actor(*before,target);returning_existing_=true;held_=false;reads_=0;deadline_=now+30000;continuation_requested_=false;
            return true;
        }catch(...){return refuse("Original-body identity read failed; no return submitted");}
    }
    bool begin(PlayerTransformRequest request,std::uint64_t now){
        if(active()||!request.model||!request.correlation||request.correlation==last_correlation_)return false;
        const auto why=hooks_.blocker?hooks_.blocker():"Player transformation adapter is unavailable";
        if(!why.empty()){result_={};result_.phase=PlayerTransformPhase::Failed;result_.message=why;return false;}
        auto before=hooks_.observe?hooks_.observe():std::nullopt;
        if(!before||!before->actor||!before->model||!before->process_token||before->player_index>255){
            result_={};result_.phase=PlayerTransformPhase::Failed;result_.message="Wait for a stable current player";return false;
        }
        returning_existing_=false;
        result_={};result_.before=*before;result_.correlation=request.correlation;result_.requested_model=request.model;
        result_.original_model=before->model;result_.current_actor=before->actor;last_correlation_=request.correlation;
        result_.pending=true;deadline_=now+30000;reads_=0;held_=false;continuation_requested_=false;
        if(request.model==before->model){result_.confirmed_model=request.model;result_.after=*before;result_.story_identity_preserved=before->persona!=0;finish(true,"That model is already the current player");return true;}
        held_=true;result_.resources_released=false;result_.phase=PlayerTransformPhase::Streaming;
        try {if(!hooks_.request_model||!hooks_.request_model(request.model)){held_=false;finish(false,"Model request was refused; no player-model request submitted");return false;}}
        catch(...){result_.phase=PlayerTransformPhase::Releasing;release(false,"Model streaming request failed; no player-model request submitted");return false;}
        result_.message="Preparing the selected model";return true;
    }
    void cancel(std::uint64_t now=0){
        if(!active())return;
        continuation_requested_=false;
        result_.cancel_requested=true;
        if(!result_.submitted){result_.phase=PlayerTransformPhase::Releasing;release(false,"Cancelled before player-model submission");}
        else {result_.message="The submitted model change remains pending; it cannot safely be cancelled or resent";advance(now,false);}
    }
    // Recovery only observes the original operation and retries resource release.
    // It never sends another SET_PLAYER_MODEL or writes the original actor.
    void recover(std::uint64_t now){advance(now,false);}
    // UI-safe intent only. The owning gameplay tick must still satisfy its
    // existing conflict, process, actor and submission permission checks.
    bool request_continuation(std::uint64_t now){
        if(!active()||result_.cancel_requested||result_.phase==PlayerTransformPhase::Releasing||now>=deadline_)return false;
        continuation_requested_=true;return true;
    }
    // Explicit continuation of this already accepted correlation. It does not
    // reset its deadline, create another intent or resend an attempted handoff.
    bool continue_pending(std::uint64_t now){
        if(!active()||result_.cancel_requested||result_.phase==PlayerTransformPhase::Releasing)return false;
        advance(now,true);return true;
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!active())return;
        if(allowed)continuation_requested_=false;
        if(returning_existing_){advance_existing(now,allowed);return;}
        if(result_.phase==PlayerTransformPhase::Releasing){release(terminal_ok_,terminal_message_);return;}
        if(hooks_.reconcile)try{hooks_.reconcile(now);}catch(...){result_.message="Pending: preparation observation failed; original task retained without a new submission";return;}
        const auto blocked=hooks_.blocker?hooks_.blocker():"Adapter unavailable";
        if(!blocked.empty()){
            if(result_.submitted){result_.message="Pending: fresh process qualification is unavailable; original request retained";return;}
            result_.phase=PlayerTransformPhase::Releasing;release(false,blocked);return;
        }
        auto observed=hooks_.observe?hooks_.observe():std::nullopt;
        if(!observed){
            reads_=0;
            if(now>=deadline_&&!result_.submitted){result_.phase=PlayerTransformPhase::Releasing;release(false,"Player became unavailable before submission");}
            else result_.message="Pending: waiting for a fresh current-player observation";
            return;
        }
        if(observed->process_token!=result_.before.process_token){reads_=0;result_.message="Pending: the process changed; no cleanup or mutation may use the new process";return;}
        // Retain the actual fresh observation even when the logical-persona
        // guard below refuses completion. A zero confirmed_model means not
        // confirmed, not that the game reported a zero current model.
        result_.current_actor=observed->actor;result_.after=*observed;
        if(result_.submitted&&hooks_.submission_refused&&hooks_.submission_refused()){
            if(exact_actor(*observed,result_.before)){result_.submitted=false;result_.phase=PlayerTransformPhase::Releasing;release(false,"Scheduled player handoff was refused before invocation; releasing only the unadopted candidate");}
            else result_.message="Scheduled refusal conflicts with current player observation; no cleanup or resubmission";
            return;
        }
        result_.persona_changed=observed->persona!=result_.before.persona;
        const bool same_owner=observed->player_index==result_.before.player_index&&!result_.persona_changed;
        const bool owned_completion=result_.submitted&&hooks_.confirm_owned_player&&
            hooks_.confirm_owned_player(result_.before,*observed,result_.requested_model);
        result_.owned_player_confirmed=owned_completion;
        result_.camera_confirmation_observed=observed->camera_observed;
        result_.camera_matches_before=observed->camera_observed==result_.before.camera_observed&&observed->gameplay_camera==result_.before.gameplay_camera;
        if(!same_owner&&!owned_completion){
            reads_=0;
            if(!result_.submitted){result_.phase=PlayerTransformPhase::Releasing;release(false,"The logical player changed before submission");}
            else result_.message="Pending: logical player changed; no rollback or second model request was sent";
            return;
        }
        if(!result_.submitted){
            if(observed->model!=result_.before.model||observed->actor.lo!=result_.before.actor.lo||observed->actor.hi!=result_.before.actor.hi){
                result_.phase=PlayerTransformPhase::Releasing;release(false,"Current actor changed before submission");return;
            }
            if(now>=deadline_){result_.phase=PlayerTransformPhase::Releasing;release(false,"Model preparation timed out before submission");return;}
            if(!allowed)return;
            if(!hooks_.model_ready||!hooks_.model_ready(result_.requested_model))return;
            if(!hooks_.submit){result_.phase=PlayerTransformPhase::Releasing;release(false,"Player-model submission is unavailable");return;}
            // Mark attempted BEFORE crossing the host boundary. An exception
            // after enqueue must never become permission to send a second call.
            result_.submitted=true;result_.phase=PlayerTransformPhase::AwaitingModel;deadline_=now+30000;
            try {if(hooks_.submit(*observed,result_.requested_model)==PlayerTransformSubmission::Refused){
                result_.submitted=false;result_.phase=PlayerTransformPhase::Releasing;
                const auto detail=hooks_.diagnostic?hooks_.diagnostic():std::string{};
                release(false,detail.empty()?"Player-model submission refused; no model change requested":detail);return;
            }}catch(...){result_.message="Pending: player-model submission outcome is uncertain; no retry will be sent";return;}
            result_.message="One model change submitted; waiting for the current player to confirm it";
            return;
        }
        // PLAYER_PED_ID is reacquired on every read. Never validate the old ped.
        // The original actor transfer rebinds camera state. An animal need not
        // retain the previous human camera mode, but its new state must agree.
        const bool camera_ok=!result_.before.camera_observed||observed->camera_observed;
        if(observed->model==result_.requested_model&&camera_ok&&(!hooks_.owned_confirmation_required||owned_completion)){
            if(observed->actor.lo!=agreeing_actor_.lo||observed->actor.hi!=agreeing_actor_.hi||observed->persona!=agreeing_persona_||observed->camera_observed!=agreeing_camera_observed_||observed->gameplay_camera!=agreeing_gameplay_camera_)reads_=0;
            agreeing_actor_=observed->actor;agreeing_persona_=observed->persona;agreeing_camera_observed_=observed->camera_observed;agreeing_gameplay_camera_=observed->gameplay_camera;
            result_.agreeing_reads=reads_+1;
            if(++reads_>=3){result_.model_changed=true;result_.confirmed_model=observed->model;result_.phase=PlayerTransformPhase::Releasing;
                result_.story_identity_preserved=!result_.persona_changed&&result_.before.persona!=0;
                release(!result_.cancel_requested,result_.persona_changed?"Physical player model confirmed; persistent-character link changed. Story and wanted behavior remain unverified":"Current-player model confirmed in three fresh reads; movement and model-specific abilities still need live verification");return;}
        }else {reads_=0;result_.agreeing_reads=0;}
        if(now>=deadline_)result_.message="Pending: the game's model request has not been consumed/confirmed; no retry was sent. You can keep playing";
    }
private:
    PlayerTransformHooks hooks_;PlayerTransformResult result_;
    bool returning_existing_{},return_noop_{};PlayerTransformSnapshot return_target_{};
    static bool canonical_persona(std::uint32_t persona){return persona==0xd058819fu||persona==0x072b3ff4u;}
    static bool exact_actor(const PlayerTransformSnapshot& a,const PlayerTransformSnapshot& b){return a.actor.lo==b.actor.lo&&a.actor.hi==b.actor.hi&&a.process_token==b.process_token&&a.model==b.model&&a.player_index==b.player_index&&a.persona==b.persona;}
    void advance_existing(std::uint64_t now,bool allowed){
        try{
            if(hooks_.reconcile)hooks_.reconcile(now);
            const auto current=hooks_.observe?hooks_.observe():std::nullopt;
            if(!current||current->process_token!=return_target_.process_token){reads_=0;result_.agreeing_reads=0;
                if(!result_.submitted&&(now>=deadline_||(current&&current->process_token!=return_target_.process_token))){finish(false,"Original-body return lost same-process observation before submission");return;}
                result_.message="Original-body return awaits fresh same-process observation; no resubmission";return;}
            result_.after=*current;result_.current_actor=current->actor;
            if(result_.submitted&&hooks_.submission_refused&&hooks_.submission_refused()&&exact_actor(*current,result_.before)){result_.submitted=false;finish(false,"Scheduled original-body return was refused before invocation; no mutation repeated");return;}
            if(return_noop_&&!exact_actor(*current,return_target_)){finish(false,"Player changed during read-only original-body confirmation; nothing submitted");return;}
            if(!result_.submitted&&!return_noop_){
                if(!exact_actor(*current,result_.before)||!hooks_.validate_existing(return_target_)){finish(false,"Current player or captured original body changed before return; nothing submitted");return;}
                if(now>=deadline_){finish(false,"Original-body return expired before submission");return;}
                if(!allowed)return;
                if(exact_actor(*current,return_target_)){result_.submitted=true;}else{
                    result_.submitted=true;
                    if(hooks_.submit_existing(*current,return_target_)==PlayerTransformSubmission::Refused){result_.submitted=false;finish(false,"Original-body return refused; no second body created");return;}
                    result_.message="One original-body handoff submitted; waiting for three exact canonical readbacks";return;
                }
            }
            if(exact_actor(*current,return_target_)&&hooks_.confirm_existing(return_target_,*current)){
                result_.agreeing_reads=++reads_;
                if(reads_>=3){result_.confirmed_model=current->model;result_.model_changed=true;result_.owned_player_confirmed=true;result_.story_identity_preserved=true;
                    result_.persona_changed=current->persona!=result_.before.persona;finish(!result_.cancel_requested,"Original player body and canonical persona confirmed in three fresh reads");}
            }else{reads_=0;result_.agreeing_reads=0;result_.message="Original-body handoff pending exact actor, model, index, persona and player confirmation; never resent";}
        }catch(...){reads_=0;result_.agreeing_reads=0;if(!result_.submitted&&now>=deadline_){finish(false,"Original-body observation expired before submission");return;}
            result_.message=result_.submitted?"Original-body handoff outcome uncertain; observation only, no resend":"Original-body observation failed; no mutation submitted";}
    }
    std::uint64_t deadline_{},last_correlation_{};unsigned reads_{};bool held_{},terminal_ok_{},continuation_requested_{};
    Entity agreeing_actor_{};std::uint32_t agreeing_persona_{};bool agreeing_camera_observed_{},agreeing_gameplay_camera_{};std::string terminal_message_;
    void finish(bool ok,std::string message){continuation_requested_=false;result_.ok=ok;result_.pending=false;result_.resources_released=!held_;
        result_.phase=result_.cancel_requested?PlayerTransformPhase::Cancelled:ok?PlayerTransformPhase::Complete:PlayerTransformPhase::Failed;result_.message=std::move(message);}
    void release(bool ok,std::string message){
        terminal_ok_=ok;terminal_message_=std::move(message);
        if(held_){bool released=false;try{released=hooks_.release_model&&hooks_.release_model(result_.requested_model);}catch(...){released=false;}
            if(!released){result_.phase=PlayerTransformPhase::Releasing;result_.message="Model change reconciled; waiting to release its owned streaming request";return;}held_=false;}
        finish(terminal_ok_,terminal_message_);
    }
};

struct PlayerTransformQualification {
    bool process_verified{},setter_verified{},observation_verified{},camera_verified{};
    std::uint64_t process_token{};
    bool recreation_verified{};
    bool candidate_kind_verified{};
    bool player_predicate_verified{};
    bool motion_verified{};
    std::uint64_t title_base{};
    bool vm_handoff_verified{};
    std::uint32_t vm_handoff_offset{};
    std::uint64_t vm_handoff_program{};
    // Legacy nine-cell navigation/deferred-move qualification. Preserved for
    // aggregate compatibility; owned root-pose correction does not use it.
    bool candidate_move_verified{};
    // Exact temporary pair flag and original refresh/expiry consumer, not the
    // persistent no-collision mode or a global actor collision toggle.
    bool candidate_pair_verified{};
    bool story_identity_verified{};
};
class NativePlayerTransformPort {
public:
    NativePlayerTransformPort(const HostApi* api,NativePort& native,std::function<PlayerTransformQualification()> qualification)
        :api_(api),native_(native),qualification_(std::move(qualification)){}
    std::optional<PlayerTransformSnapshot> snapshot(){return observe();}
    std::string observation_blocker()const{
        const auto q=qualification_?qualification_():PlayerTransformQualification{};
        if(blocked()||!q.process_verified||!q.process_token)return "Fresh process-bound qualification is required for player transformation";
        if(!q.observation_verified)return "Current-player observation contracts are not qualified";
        for(auto name:{"GET_PLAYER_INDEX","PLAYER_PED_ID","VI_GET_PLAYER_CHARACTER_HASH","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","GET_ENTITY_HEALTH","GET_VEHICLE_PED_IS_USING","IS_MODEL_A_PED"})
            if(!native_.available(name))return std::string("Required observation binding is unavailable: ")+name;
        return {};
    }
    std::string blocker()const{
        if(const auto why=observation_blocker();!why.empty())return why;
        if(!qualification_().setter_verified)return "The legacy model queue is not qualified for mutation";
        for(auto name:{"SET_PLAYER_MODEL","IS_MODEL_VALID","REQUEST_MODEL","HAS_MODEL_LOADED","SET_MODEL_AS_NO_LONGER_NEEDED"})if(!native_.available(name))return std::string("Required binding is unavailable: ")+name;
        return {};
    }
    PlayerTransformHooks hooks(){return {
        [this](){return blocker();},[this](){return observe();},
        [this](auto model){if(!blocker().empty())return false;stream_process_=qualification_().process_token;native_.call("REQUEST_MODEL",{model,0});return true;},
        [this](auto model){return blocker().empty()&&native_.call("HAS_MODEL_LOADED",{model})[0]&&native_.call("IS_MODEL_VALID",{model})[0]&&native_.call("IS_MODEL_A_PED",{model})[0];},
        [this](auto model){if(!blocker().empty()||qualification_().process_token!=stream_process_)return false;native_.call("SET_MODEL_AS_NO_LONGER_NEEDED",{model});return true;},
        [this](const PlayerTransformSnapshot& expected,auto model){
            if(!blocker().empty())return PlayerTransformSubmission::Refused;
            auto current=observe();
            if(!current||current->player_index!=expected.player_index||current->process_token!=expected.process_token||current->persona!=expected.persona||
                current->actor.lo!=expected.actor.lo||current->actor.hi!=expected.actor.hi||current->model!=expected.model)return PlayerTransformSubmission::Refused;
            // Installed wrapper copies byte0, full64 cell1, bool cell2 into a
            // 16-entry queue. A void native return never proves consumption.
            native_.call("SET_PLAYER_MODEL",{expected.player_index,model,0});return PlayerTransformSubmission::Attempted;}
    };}
private:
    const HostApi* api_;NativePort& native_;std::function<PlayerTransformQualification()> qualification_;std::uint64_t stream_process_{};
    bool blocked()const{return !api_||!api_->is_blocked||api_->is_blocked()!=0;}
    std::optional<PlayerTransformSnapshot> observe(){
        if(!observation_blocker().empty())return {};
        const auto q=qualification_();const auto index=native_.call("GET_PLAYER_INDEX",{})[0];if(index>255)return {};
        const auto actor=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if(!actor||!native_.call("DOES_ENTITY_EXIST",{actor.lo,actor.hi})[0])return {};
        if(slot_value<Entity>(native_.call("GET_VEHICLE_PED_IS_USING",{actor.lo,actor.hi,0})))return {};
        PlayerTransformSnapshot s;s.actor=actor;s.player_index=static_cast<std::uint32_t>(index);s.process_token=q.process_token;
        s.persona=static_cast<std::uint32_t>(native_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0]);
        s.model=native_.call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
        s.position=slot_value<Vec3>(native_.call("GET_ENTITY_COORDS",{actor.lo,actor.hi,1}));
        s.heading=float_value(native_.call("GET_ENTITY_HEADING",{actor.lo,actor.hi})[0]);
        s.health=native_.call("GET_ENTITY_HEALTH",{actor.lo,actor.hi})[0];
        s.camera_observed=q.camera_verified&&native_.available("IS_GAMEPLAY_CAM_RENDERING");
        if(s.camera_observed)s.gameplay_camera=native_.call("IS_GAMEPLAY_CAM_RENDERING",{})[0]!=0;
        const auto after=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if(!s.model||!std::isfinite(s.position.x)||!std::isfinite(s.position.y)||!std::isfinite(s.position.z)||!std::isfinite(s.heading)||
            after.lo!=actor.lo||after.hi!=actor.hi||native_.call("GET_PLAYER_INDEX",{})[0]!=index||qualification_().process_token!=q.process_token)return {};
        return s;
    }
};

// The ordinary model setter only writes a dormant queue in the supported
// title. This adapter prepares a new actor, then uses the original synchronous
// actor-replacement path to transfer player components and rebind the camera.
// Only the temporary actor is addon-owned. The original actor's lifetime stays
// with the game's replacement routine; we never delete/possess a world NPC.
enum class PlayerCandidatePoseState {Ready,Pending,Refused,Unknown};
struct PlayerCandidatePoseResult {PlayerCandidatePoseState state{PlayerCandidatePoseState::Refused};PlayerTransformSnapshot anchor{};std::string message;};
struct PlayerRecreationHooks {
    std::function<std::string()> blocker;
    std::function<std::optional<PlayerTransformSnapshot>()> observe;
    SpawnHooks creation;
    std::function<PlayerTransformSubmission(const PlayerTransformSnapshot&,Entity)> handoff;
    std::function<std::uint64_t()> clock;
    std::function<std::uint64_t()> process_token;
    std::function<std::string()> handoff_diagnostic;
    std::function<PlayerCandidatePoseResult(const PlayerTransformSnapshot&,Entity,std::uint64_t,std::uint64_t)> prepare_candidate_pose;
    std::function<bool()> candidate_pose_cleanup_ready;
};
struct PlayerRecreationStatus {
    bool prepared{},creation_busy{},creation_submitted{},creation_pending{},creation_cancel_requested{},creation_resources_released{},handoff_attempted{},cleanup_submitted{};
    std::uint64_t requested_model{},creation_correlation{};Entity candidate{};
    double pose_drift_squared{};
    std::string creation_phase,creation_message,handoff_stage,handoff_message,preparation_failure;
};
class PlayerRecreationAdapter {
public:
    explicit PlayerRecreationAdapter(PlayerRecreationHooks hooks):hooks_(std::move(hooks)),creation_(hooks_.creation){}
    PlayerTransformHooks hooks(){return {
        [this](){return blocker();},[this](){return hooks_.observe?hooks_.observe():std::nullopt;},
        [this](auto model){return begin(model);},[this](auto model){return ready(model);},
        [this](auto model){return release(model);},
        [this](const PlayerTransformSnapshot& expected,auto model){return handoff(expected,model);},
        [this](auto now){reconcile(now);},[this](){return last_handoff_message_;}
    };}
    Entity prepared_actor()const{return candidate_;}
    bool handoff_attempted()const{return handoff_attempted_;}
    void scheduled_refused_before_invocation(){handoff_attempted_=false;}
    PlayerRecreationStatus status()const{
        const auto& r=creation_.result();
        return {prepared_,creation_.busy(),creation_.submitted(),r.pending,creation_.cancel_requested(),r.resources_released,
            handoff_attempted_,delete_submitted_,model_,r.correlation,candidate_,pose_drift_squared_,
            r.phase,r.message,last_handoff_stage_,last_handoff_message_,failure_};
    }
private:
    PlayerRecreationHooks hooks_;SpawnController creation_;
    PlayerTransformSnapshot before_{};Entity candidate_{};
    std::uint64_t model_{},sequence_{};bool prepared_{},handoff_attempted_{},delete_submitted_{},pose_prepared_{};
    unsigned absent_reads_{};double pose_drift_squared_{};std::string failure_,last_handoff_stage_,last_handoff_message_;
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    std::string blocker()const{
        if(!hooks_.blocker||!hooks_.observe||!hooks_.handoff||!hooks_.clock)return "Player recreation adapter is incomplete";
        const auto why=hooks_.blocker();return why.empty()?failure_:why;
    }
    bool same_process()const{
        if(!hooks_.blocker||!hooks_.blocker().empty())return false;
        if(hooks_.process_token)return hooks_.process_token()==before_.process_token;
        const auto current=hooks_.observe?hooks_.observe():std::nullopt;
        return current&&current->process_token==before_.process_token;
    }
    bool begin(std::uint64_t model){
        if(prepared_||creation_.busy()||!blocker().empty())return false;
        const auto current=hooks_.observe();if(!current||!current->actor||!current->process_token)return false;
        before_=*current;model_=model;candidate_={};handoff_attempted_=delete_submitted_=pose_prepared_=false;absent_reads_=0;pose_drift_squared_=0;failure_.clear();last_handoff_stage_="preparing";last_handoff_message_.clear();
        if(++sequence_==0)++sequence_;
        prepared_=creation_.begin({SpawnKind::Ped,model,sequence_,current->position,current->heading},hooks_.clock());
        return prepared_;
    }
    void reconcile(std::uint64_t now){
        if(prepared_&&!handoff_attempted_&&same_process()&&(creation_.submitted()||creation_.cancel_requested())){
            creation_.advance(now,false);observe_preparation();
        }
    }
    bool observe_preparation(){
        if(creation_.busy())return false;
        const auto& result=creation_.result();
        if(!result.ok||!result.resources_released){failure_=result.message.empty()?"Requested player actor could not be prepared":result.message;return false;}
        candidate_=result.entity;
        if(!candidate_||same(candidate_,before_.actor)||!hooks_.creation.matches(candidate_,model_)){
            failure_="Prepared actor does not have the requested exact model";return false;
        }
        return true;
    }
    bool ready(std::uint64_t model){
        if(!prepared_||model!=model_||!same_process())return false;
        creation_.advance(hooks_.clock());
        if(!observe_preparation())return false;
        if(hooks_.prepare_candidate_pose&&!pose_prepared_){
            const auto current=hooks_.observe();
            if(!current||!same(current->actor,before_.actor)||current->model!=before_.model||current->process_token!=before_.process_token||current->player_index!=before_.player_index||current->persona!=before_.persona){failure_="Player identity changed before candidate alignment";return false;}
            PlayerCandidatePoseResult aligned;
            try{aligned=hooks_.prepare_candidate_pose(*current,candidate_,model_,hooks_.clock());}
            catch(...){failure_="Owned candidate alignment observation failed; no handoff submitted";return false;}
            last_handoff_stage_=aligned.state==PlayerCandidatePoseState::Pending?"candidate-aligning":"candidate-alignment";last_handoff_message_=aligned.message;
            if(aligned.state==PlayerCandidatePoseState::Pending)return false;
            if(aligned.state!=PlayerCandidatePoseState::Ready){failure_=aligned.message.empty()?"Owned candidate alignment failed":aligned.message;return false;}
            if(!same(aligned.anchor.actor,before_.actor)||aligned.anchor.model!=before_.model||aligned.anchor.process_token!=before_.process_token||aligned.anchor.player_index!=before_.player_index||aligned.anchor.persona!=before_.persona){failure_="Candidate alignment returned a different player anchor";return false;}
            before_.position=aligned.anchor.position;before_.heading=aligned.anchor.heading;pose_prepared_=true;
        }
        return true;
    }
    PlayerTransformSubmission handoff(const PlayerTransformSnapshot& expected,std::uint64_t model){
        auto refused=[this](const char* stage,const char* why){last_handoff_stage_=stage;last_handoff_message_=why;return PlayerTransformSubmission::Refused;};
        if(!prepared_||creation_.busy()||model!=model_||handoff_attempted_||!candidate_)return refused("preparation-not-ready","Prepared actor is not ready for this exact handoff");
        if(!same_process())return refused("process-unavailable","The original process qualification is unavailable before handoff");
        const auto current=hooks_.observe();
        if(!current||!same(current->actor,expected.actor)||current->model!=expected.model||
            current->player_index!=expected.player_index||current->persona!=expected.persona||
            !same(expected.actor,before_.actor))return refused("player-changed","Current player identity, model or logical persona changed before handoff");
        if(!hooks_.creation.matches(candidate_,model_))return refused("candidate-model-changed","Prepared actor no longer has the requested exact model");
        const auto dx=current->position.x-before_.position.x,dy=current->position.y-before_.position.y,dz=current->position.z-before_.position.z;
        const auto distance=dx*dx+dy*dy+dz*dz;pose_drift_squared_=distance;
        if(!std::isfinite(distance)||distance>1.f)return refused("pose-moved","Player moved more than one metre from the prepared pose; no handoff submitted");
        // An exception across the host boundary is uncertain, never retryable.
        handoff_attempted_=true;
        last_handoff_stage_="calling-original-handoff";
        PlayerTransformSubmission result;
        try{result=hooks_.handoff(expected,candidate_);}catch(...){last_handoff_stage_="handoff-outcome-unknown";last_handoff_message_="Original handoff invocation outcome is uncertain; do not resend";throw;}
        last_handoff_stage_=result==PlayerTransformSubmission::Refused?"handoff-refused":"handoff-attempted";
        last_handoff_message_=hooks_.handoff_diagnostic?hooks_.handoff_diagnostic():result==PlayerTransformSubmission::Refused?"Original synchronous player handoff refused the prepared actor":"Original handoff attempted; current-player readback is required";
        if(result==PlayerTransformSubmission::Refused)handoff_attempted_=false;
        return result;
    }
    bool release(std::uint64_t model){
        if(!prepared_)return true;
        if(model!=model_||!same_process())return false;
        if(handoff_attempted_){
            const auto current=hooks_.observe();
            if(!current||!same(current->actor,candidate_)||current->model!=model_)return false;
            // The game's player-component transfer now owns this actor. Never
            // route it through the temporary-entity destructor.
            prepared_=false;candidate_={};failure_.clear();return true;
        }
        if(creation_.busy()){
            creation_.cancel();creation_.advance(hooks_.clock());
            if(creation_.busy())return false;
            if(!creation_.result().resources_released)return false;
            // SpawnController's cancellation path already destroys and verifies
            // absence of its own submitted temporary actor before finishing.
            prepared_=false;candidate_={};failure_.clear();return true;
        }
        // A completed mismatched creation was already reconciled by its own
        // controller. Its returned entity is not proven ours to delete; do not
        // turn safe quarantine into an unfinishable outer model transaction.
        const auto& completed_creation=creation_.result();
        if(!creation_.busy()&&completed_creation.entity_quarantined&&completed_creation.resources_released){
            prepared_=false;candidate_={};failure_.clear();return true;
        }
        if(!candidate_)candidate_=completed_creation.entity;
        if(candidate_){
            // A nonreturned candidate preparation call cannot turn cancellation
            // into deletion/reuse while the host may still reference its actor.
            // This callback must not borrow another native's expiry contract.
            if(hooks_.candidate_pose_cleanup_ready&&!hooks_.candidate_pose_cleanup_ready())return false;
            const auto current=hooks_.observe();if(!current||same(current->actor,candidate_))return false;
            if(!hooks_.creation.exists(candidate_)){
                if(++absent_reads_<3)return false;
            }else{
                absent_reads_=0;
                if(!delete_submitted_){
                    if(!hooks_.creation.matches(candidate_,model_)||!hooks_.creation.owner_tick())return false;
                    // Mark before invocation: a thrown deletion remains an
                    // uncertain once-only deletion, resolved by absence reads.
                    delete_submitted_=true;
                    if(!hooks_.creation.destroy_owned(candidate_))delete_submitted_=false;
                }
                return false;
            }
        }
        prepared_=false;candidate_={};failure_.clear();return true;
    }
};

struct PlayerCandidateKindObservation { bool observed{},is_ped{}; };
inline PlayerCandidateKindObservation observe_player_candidate_kind(NativePort& native,Entity candidate,bool qualified){
    if(!qualified||!native.available("IS_ENTITY_A_PED"))return {};
    return {true,native.call("IS_ENTITY_A_PED",{candidate.lo,candidate.hi})[0]!=0};
}
class NativePlayerCandidatePose {
public:
    NativePlayerCandidatePose(NativePort& native,std::function<PlayerTransformQualification()> q,std::function<std::uint64_t()> clock={})
        :native_(native),qualification_(std::move(q)),clock_(std::move(clock)){}
    void reset(){anchor_.reset();candidate_={};model_=started_=deadline_=0;reads_=stable_reads_=pair_renewals_=0;attempted_=move_attempted_=uncertain_=pair_stopped_=false;point_observed_=false;stage_="not-started";move_state_=pair_state_=NativeCallState::Unavailable;}
    bool cleanup_ready()const{return !uncertain_;}
    PlayerCandidatePoseResult prepare(const PlayerTransformSnapshot& current,Entity candidate,std::uint64_t model,std::uint64_t now){
        auto outcome=[&](PlayerCandidatePoseState state,const char* why){
            if(attempted_&&(state==PlayerCandidatePoseState::Ready||state==PlayerCandidatePoseState::Refused||state==PlayerCandidatePoseState::Unknown))pair_stopped_=true;
            return PlayerCandidatePoseResult{state,state==PlayerCandidatePoseState::Ready?*anchor_:PlayerTransformSnapshot{},diagnostic(why,current,now)};
        };
        auto fail=[&](const char* why){reads_=0;return outcome(uncertain_?PlayerCandidatePoseState::Unknown:PlayerCandidatePoseState::Refused,why);};
        if(pair_stopped_)return outcome(uncertain_?PlayerCandidatePoseState::Unknown:PlayerCandidatePoseState::Refused,"Candidate alignment has ended; temporary pair is not renewed");
        const auto q=qualification_?qualification_():PlayerTransformQualification{};
        if(!q.process_verified||!q.observation_verified||!q.motion_verified||q.process_token!=current.process_token||!current.actor||!candidate||!model||same(candidate,current.actor))return fail("Exact owned-candidate motion and current-player contracts are unavailable");
        for(auto name:{"DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","PLAYER_PED_ID","GET_PLAYER_INDEX"})if(!native_.available(name))return fail("Owned-candidate position observation is unavailable");
        const auto exists=native_.checked_call("DOES_ENTITY_EXIST",{candidate.lo,candidate.hi});
        const auto observed_model=native_.checked_call("GET_ENTITY_MODEL",{candidate.lo,candidate.hi});
        if(exists.state!=NativeCallState::Returned||observed_model.state!=NativeCallState::Returned)return fail("Owned candidate identity observation failed; no handoff submitted");
        if(!exists.values[0]||observed_model.values[0]!=model)return fail("Owned candidate identity changed before alignment");
        const auto player=native_.checked_call("PLAYER_PED_ID",{}),index=native_.checked_call("GET_PLAYER_INDEX",{});
        if(player.state!=NativeCallState::Returned||index.state!=NativeCallState::Returned)return fail("Current player identity observation failed; no handoff submitted");
        const auto actual_player=slot_value<Entity>(player.values);
        if(!same(actual_player,current.actor)||index.values[0]!=current.player_index)return fail("Controlled player changed before candidate alignment");
        if(q.candidate_pair_verified){
            const auto player_model=native_.checked_call("GET_ENTITY_MODEL",{actual_player.lo,actual_player.hi});
            if(player_model.state!=NativeCallState::Returned||player_model.values[0]!=current.model)
                return fail("Controlled player model changed before candidate pair preparation");
        }
        if(!attempted_){
            if(!finite(current.position)||now>UINT64_MAX-1500)return fail("Fresh player alignment pose is invalid");
            anchor_=current;candidate_=candidate;model_=model;started_=now;deadline_=now+1500;attempted_=true;stage_="settling";
        }
        if(!anchor_||!same(candidate,candidate_)||model!=model_||!same(current.actor,anchor_->actor)||current.model!=anchor_->model||current.process_token!=anchor_->process_token||current.player_index!=anchor_->player_index||current.persona!=anchor_->persona)return fail("Player or owned candidate changed during alignment");
        if(!finite(current.position)||distance(current.position,anchor_->position)>1.f)return fail("Player moved from the prepared pose; stand still and retry the model switch; no handoff submitted");
        if(now>=deadline_)return fail("Owned candidate alignment deadline expired; no handoff submitted");
        if(pair_renewals_&&!q.candidate_pair_verified)return fail("Temporary candidate pair qualification changed; no renewal or handoff");
        if(uncertain_)return outcome(PlayerCandidatePoseState::Unknown,"Candidate preparation invocation is uncertain; no renewal, resend or deletion");
        if(q.candidate_pair_verified){
            if(!native_.checked_calls_available()||!native_.available("SET_ENTITY_NO_COLLISION_ENTITY"))
                return fail("Qualified temporary candidate collision pair is unavailable");
            // Exact original ABI: two complete GUID16s plus BOOLtrue. The
            // wrapper maps true to flag2; the verified consumer clears its
            // refreshed byte and removes it on an unrefreshed update. Never
            // use false (persistent mode), either actor's collision flag, or
            // a freeze tag. Each tick is a new bounded temporary renewal.
            NativeCallResult pair;
            try{pair=native_.checked_call("SET_ENTITY_NO_COLLISION_ENTITY",{candidate.lo,candidate.hi,actual_player.lo,actual_player.hi,1});}
            catch(...){pair.state=NativeCallState::Failed;}
            pair_state_=pair.state;++pair_renewals_;
            if(pair.state==NativeCallState::NotSubmitted)return fail("Candidate collision pair was not submitted; no correction or handoff");
            if(pair.state!=NativeCallState::Returned){uncertain_=true;return outcome(PlayerCandidatePoseState::Unknown,"Candidate collision pair outcome is uncertain; no renewal, correction, handoff or deletion");}
        }
        const auto position=native_.checked_call("GET_ENTITY_COORDS",{candidate.lo,candidate.hi,1});
        if(position.state!=NativeCallState::Returned)return fail("Owned candidate position observation failed; no handoff submitted");
        const auto point=slot_value<Vec3>(position.values);point_=point;point_observed_=true;
        if(!finite(point))return fail("Owned candidate position is outside supported coordinates");
        if(uncertain_)return outcome(PlayerCandidatePoseState::Unknown,"Candidate coordinate invocation is uncertain; read-only recovery, no resend or deletion");
        // Ordinary SET_ENTITY_COORDS adds the ped model's radius to requested
        // Z through flag0x8 in59BF440. The separately qualified eight-cell
        // NO_OFFSET path never supplies that bit: this is an exact ROOT pose,
        // not a ground-level placement. Keep the existing qualified sandbox
        // option pattern; never subtract guessed species/model height.
        // Creation already requested the anchor; allow it to settle first and
        // require three stable observations before ONE owned-candidate repair.
        const bool matches=distance(point,anchor_->position)<=.25f&&distance(point,current.position)<=.25f;
        if(matches){
            stable_reads_=0;stage_="confirming";
            if(++reads_>=3)return outcome(PlayerCandidatePoseState::Ready,"Owned candidate pose confirmed in three fresh observations");
            return outcome(PlayerCandidatePoseState::Pending,"Confirming owned candidate pose");
        }
        reads_=0;
        if(move_attempted_)return outcome(PlayerCandidatePoseState::Pending,"One candidate correction submitted; waiting for strict pose readback, no resend");
        if(stable_reads_&&distance(point,stable_point_)<=.01f&&distance(current.position,stable_player_)<=.01f)++stable_reads_;
        else stable_reads_=1;
        stable_point_=point;stable_player_=current.position;
        if(stable_reads_<3||!q.motion_verified||!q.candidate_pair_verified||!clock_||!native_.checked_calls_available()||!native_.available("SET_ENTITY_COORDS_NO_OFFSET"))
            return outcome(PlayerCandidatePoseState::Pending,"Owned candidate is settling; correction requires stable observations, exact root-pose motion and temporary pair qualification");
        std::uint64_t before{};try{before=std::max(now,clock_());}catch(...){return fail("Fresh candidate correction clock is unavailable");}
        if(before>UINT64_MAX-1500)return fail("Candidate correction clock overflow");
        // Identity/model/player were freshly re-read above on this same owning
        // tick. Mark before invoking; an exception or failed status is unknown.
        anchor_=current;move_attempted_=true;stage_="coordinate-call";
        NativeCallResult moved;
        try{moved=native_.checked_call("SET_ENTITY_COORDS_NO_OFFSET",{candidate.lo,candidate.hi,xy_slot(current.position),fslot(current.position.z),1,0,0,fslot(-1.f)});}
        catch(...){moved.state=NativeCallState::Failed;}
        move_state_=moved.state;
        if(moved.state==NativeCallState::NotSubmitted){stage_="coordinate-not-submitted";return fail("Candidate correction was not submitted; no retry");}
        // The core's reviewed deferred-navigation lifetime belongs ONLY to the
        // nine-cell setter. Deferred here is unknown; never borrow its expiry,
        // replay, delete, or hand off based on elapsed wall-clock time.
        if(moved.state!=NativeCallState::Returned){uncertain_=true;stage_="coordinate-unknown";return outcome(PlayerCandidatePoseState::Unknown,"Candidate root-pose correction outcome is uncertain; no resend, handoff or deletion");}
        std::uint64_t after{};try{after=std::max(before,clock_());}catch(...){uncertain_=true;return outcome(PlayerCandidatePoseState::Unknown,"Candidate correction clock failed after submission; no resend or deletion");}
        if(after>UINT64_MAX-1500){uncertain_=true;return outcome(PlayerCandidatePoseState::Unknown,"Candidate correction clock overflow after submission; no resend or deletion");}
        deadline_=after+1500;stage_="coordinate-returned";
        return outcome(PlayerCandidatePoseState::Pending,"One owned-candidate correction requested; waiting for fresh pose readback");
    }
private:
    NativePort& native_;std::function<PlayerTransformQualification()> qualification_;std::function<std::uint64_t()> clock_;
    std::optional<PlayerTransformSnapshot> anchor_;Entity candidate_{};Vec3 point_{},stable_point_{},stable_player_{};
    std::uint64_t model_{},started_{},deadline_{};unsigned reads_{},stable_reads_{},pair_renewals_{};
    bool attempted_{},move_attempted_{},uncertain_{},point_observed_{},pair_stopped_{};const char* stage_{"not-started"};NativeCallState move_state_{NativeCallState::Unavailable},pair_state_{NativeCallState::Unavailable};
    std::string diagnostic(const char* why,const PlayerTransformSnapshot& current,std::uint64_t now)const{
        std::ostringstream out;out<<why<<"; stage="<<stage_<<" elapsed_ms="<<(attempted_&&now>=started_?now-started_:0)<<" remaining_ms="<<(deadline_>now?deadline_-now:0)<<" move_attempted="<<move_attempted_<<" checked_status="<<static_cast<int>(move_state_);
        out<<" pair_renewals="<<pair_renewals_<<" pair_status="<<static_cast<int>(pair_state_)<<" pair_stopped="<<pair_stopped_;
        out<<std::fixed<<std::setprecision(3);const auto xyz=[&](const char* name,Vec3 p){out<<' '<<name<<"=("<<p.x<<','<<p.y<<','<<p.z<<')';};
        xyz("current",current.position);if(anchor_)xyz("anchor",anchor_->position);
        if(point_observed_){xyz("candidate",point_);xyz("candidate_minus_current",{point_.x-current.position.x,point_.y-current.position.y,point_.z-current.position.z});out<<" delta_m="<<std::sqrt(distance(point_,current.position));}
        else out<<" candidate=unobserved";
        return out.str();
    }
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    static bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<=100000&&std::abs(p.y)<=100000&&std::abs(p.z)<=100000;}
    static float distance(Vec3 a,Vec3 b){const auto x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z;}
};
class NativePlayerRecreationPort {
public:
    struct InvocationStatus {
        bool attempted{},returned{},schedule_submitted{};std::uint64_t result{},schedule_correlation{};std::uint32_t schedule_state{};std::string stage,message;
        bool candidate_kind_observed{},candidate_is_ped{};
        bool player_predicate_observed{},player_predicate_value{};
    };
    NativePlayerRecreationPort(const HostApi* api,NativePort& native,MemoryReader read,
        std::function<std::uint64_t()> clock,std::function<PlayerTransformQualification()> qualification,
        std::function<SpawnHostQualification()> creation_qualification,std::function<void(std::string)> trace={},PlayerHandoffVmValidator vm_validator={},PlayerHandoffScheduleTransport schedule={})
        :api_(api),native_(native),read_(std::move(read)),qualification_(std::move(qualification)),creation_qualification_(std::move(creation_qualification)),observation_(api,native,qualification_),
         creator_(api,native,read_,creation_qualification_),candidate_pose_(native,qualification_,clock),
         adapter_({[this](){return blocker();},[this](){return observation_.snapshot();},creation_hooks(),
            [this](const auto& before,Entity candidate){return replace(before,candidate);},clock,
            [this](){const auto q=qualification_?qualification_():PlayerTransformQualification{};return q.process_token;},
            [this](){return invocation_.message;},[this](const auto& current,Entity candidate,auto model,auto now){return candidate_pose_.prepare(current,candidate,model,now);},[this](){return candidate_pose_.cleanup_ready();}}),trace_(std::move(trace)),vm_validator_(std::move(vm_validator)),schedule_(std::move(schedule)),clock_(std::move(clock)){}
    PlayerTransformHooks hooks(){
        auto hooks=adapter_.hooks();const auto request=hooks.request_model;
        const auto reconcile=hooks.reconcile;hooks.reconcile=[this,reconcile](auto now){poll_scheduled();if(reconcile)reconcile(now);};
        hooks.submission_refused=[this](){return invocation_.schedule_submitted&&schedule_.receipt().state==PlayerHandoffScheduleState::Refused;};
        hooks.request_model=[this,request](auto model){invocation_={};candidate_pose_.reset();
            const auto current=observation_.snapshot();
            if(current&&canonical_persona(current->persona)){
                if(!original_){original_=*current;if(!original_valid(*original_)){original_.reset();return false;}}
                if(!original_valid(*original_))return false;
            }
            return request(model);};
        hooks.owned_confirmation_required=true;
        hooks.confirm_owned_player=[this](const PlayerTransformSnapshot& before,const PlayerTransformSnapshot& current,auto model){
            const auto q=qualification_?qualification_():PlayerTransformQualification{};
            const auto prepared=adapter_.status();
            if(!q.observation_verified||!q.recreation_verified||!q.process_verified||q.process_token!=before.process_token||current.process_token!=before.process_token||
                current.player_index!=before.player_index||!prepared.handoff_attempted||!invocation_.attempted||!invocation_.returned||!invocation_.result||
                current.model!=model||prepared.requested_model!=model||!prepared.candidate||
                current.actor.lo!=prepared.candidate.lo||current.actor.hi!=prepared.candidate.hi)return false;
            // IS_PED_A_PLAYER tests an encoded entity type/component path, not
            // equality with the controlled player slot; it can reject animals.
            invocation_.player_predicate_observed=false;
            if(q.player_predicate_verified&&native_.available("IS_PED_A_PLAYER")){
                invocation_.player_predicate_value=native_.call("IS_PED_A_PLAYER",{current.actor.lo,current.actor.hi})[0]!=0;
                invocation_.player_predicate_observed=true;
            }
            return true;
        };
        hooks.validate_existing=[this](const auto& target){return original_&&same_snapshot_identity(target,*original_)&&original_valid(target);};
        hooks.submit_existing=[this](const auto& before,const auto& target){
            if(!original_||!same_snapshot_identity(target,*original_)||!original_valid(target))return PlayerTransformSubmission::Refused;
            return replace(before,target.actor,true,true);
        };
        hooks.confirm_existing=[this](const auto& target,const auto& current){
            if(!same_snapshot_identity(target,current)||!original_valid(target))return false;
            const auto q=qualification_();if(!q.player_predicate_verified)return false;
            const auto r=native_.checked_call("IS_PED_A_PLAYER",{current.actor.lo,current.actor.hi});
            return r.state==NativeCallState::Returned&&(r.values[0]&255)!=0;
        };
        return hooks;
    }
    const std::optional<PlayerTransformSnapshot>& original_player()const{return original_;}
    bool original_available(){try{
        original_preserved_=false;
        if(!original_){original_reason_="No canonical original body was captured";return false;}
        if(!original_valid(*original_))return false;
        const auto current=native_.checked_call("PLAYER_PED_ID",{});
        if(current.state==NativeCallState::Returned){const auto actor=slot_value<Entity>(current.values);original_preserved_=actor&&(actor.lo!=original_->actor.lo||actor.hi!=original_->actor.hi);}
        return true;
    }catch(...){original_reason_="Original-body readback did not complete; no return authority";return false;}}
    // Snapshot flag refreshed by original_available; no duplicate catalog or
    // actor scan while serializing the same status response.
    bool original_preserved()const{return original_preserved_;}
    const std::string& original_reason()const{return original_reason_;}
    PlayerRecreationStatus status()const{return adapter_.status();}
    const InvocationStatus& invocation_status()const{return invocation_;}
    std::string blocker()const{
        const auto q=qualification_?qualification_():PlayerTransformQualification{};
        if(!q.recreation_verified)return "Original player-actor replacement and cleanup contracts are not qualified";
        if(!schedule_.ready())return "Qualified native player-update scheduling is unavailable; no immediate handoff fallback";
        const auto creation=creation_qualification_?creation_qualification_():SpawnHostQualification{};
        if(!q.process_token||creation.process_token!=q.process_token)return "Creation and player replacement belong to different process qualifications";
        if(const auto why=observation_.observation_blocker();!why.empty())return why;
        if(const auto why=creator_.blocker(SpawnKind::Ped);!why.empty())return why;
        if(!native_.available("_CHANGE_PLAYER_TO_PED"))return "Original six-cell player-actor replacement binding is unavailable";
        return {};
    }
private:
    const HostApi* api_{};NativePort& native_;MemoryReader read_;std::function<PlayerTransformQualification()> qualification_;std::function<SpawnHostQualification()> creation_qualification_;
    NativePlayerTransformPort observation_;HostSpawnAdapter creator_;NativePlayerCandidatePose candidate_pose_;PlayerRecreationAdapter adapter_;
    InvocationStatus invocation_;
    std::optional<PlayerTransformSnapshot> original_;Entity original_reference_{};bool original_preserved_{};std::string original_reason_{"No canonical original body was captured"};
    static bool canonical_persona(std::uint32_t persona){return persona==0xd058819fu||persona==0x072b3ff4u;}
    static bool same_snapshot_identity(const PlayerTransformSnapshot& a,const PlayerTransformSnapshot& b){return a.actor.lo==b.actor.lo&&a.actor.hi==b.actor.hi&&a.process_token==b.process_token&&a.model==b.model&&a.player_index==b.player_index&&a.persona==b.persona;}
    bool original_valid(const PlayerTransformSnapshot& target){
        const auto q=qualification_?qualification_():PlayerTransformQualification{};
        auto reject=[&](const char* why){original_reason_=why;return false;};
        if(!q.story_identity_verified||!q.process_verified||!q.observation_verified||q.process_token!=target.process_token||!canonical_persona(target.persona)||!native_.checked_calls_available())return reject("Canonical story/process read qualification is unavailable");
        auto read=[&](std::string_view name,std::initializer_list<std::uint64_t> args){
            if(!native_.available(name))throw std::runtime_error("Original-body read unavailable");const auto r=native_.checked_call(name,args);
            if(r.state!=NativeCallState::Returned)throw std::runtime_error("Original-body read did not return");return r.values;
        };
        const auto ref=slot_value<Entity>(read("VI_GET_PERSISTENT_CHARACTER",{target.persona}));
        if(!ref||(original_reference_&&(ref.lo!=original_reference_.lo||ref.hi!=original_reference_.hi)))return reject("Captured persistent-character reference changed or disappeared");
        if(!(read("_IS_PERSISTENT_CHARACTER_VALID",{ref.lo,ref.hi})[0]&255)||static_cast<std::uint32_t>(read("VI_GET_PERSCHAR_CHARACTER_HASH",{ref.lo,ref.hi})[0])!=target.persona)return reject("Persistent-character persona no longer matches the captured original");
        const auto ped=slot_value<Entity>(read("_GET_PERSCHAR_PED_INDEX",{ref.lo,ref.hi}));
        if(ped.lo!=target.actor.lo||ped.hi!=target.actor.hi||!(read("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&255)||!(read("IS_ENTITY_A_PED",{ped.lo,ped.hi})[0]&255)||read("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]!=target.model)return reject("Original body retired, changed model or no longer matches canonical registration");
        const auto health=read("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0];if(!health||health>100000||!api_||!api_->entity_ptr||!api_->entity_ptr(&ped))return reject("Original body is dead or no longer registered");
        const auto again=slot_value<Entity>(read("_GET_PERSCHAR_PED_INDEX",{ref.lo,ref.hi}));
        const auto final_ref=slot_value<Entity>(read("VI_GET_PERSISTENT_CHARACTER",{target.persona}));
        const auto after=qualification_();if(after.process_token!=q.process_token||!after.story_identity_verified||!after.process_verified||again.lo!=ped.lo||again.hi!=ped.hi||final_ref.lo!=ref.lo||final_ref.hi!=ref.hi)return reject("Canonical body or qualification changed during original-body observation");
        if(!original_reference_)original_reference_=ref;
        original_reason_="Exact original body is alive and matches its canonical persistent reference";return true;
    }
    std::function<void(std::string)> trace_;PlayerHandoffVmValidator vm_validator_;
    PlayerHandoffScheduleClient schedule_;std::function<std::uint64_t()> clock_;
    void poll_scheduled(){
        if(!invocation_.schedule_submitted||invocation_.returned)return;
        schedule_.poll();const auto& result=schedule_.receipt();invocation_.schedule_state=static_cast<std::uint32_t>(result.state);
        if(result.state==PlayerHandoffScheduleState::Returned){invocation_.attempted=invocation_.returned=true;invocation_.result=result.value;
            invocation_.stage="scheduled-node-returned";invocation_.message="Original player-update node returned; waiting for exact current-player confirmation";
        }else if(result.state==PlayerHandoffScheduleState::Refused){adapter_.scheduled_refused_before_invocation();invocation_.stage="scheduled-node-refused";invocation_.message="Original player-update node refused before invocation; no handoff occurred";}
        else{if(result.state==PlayerHandoffScheduleState::Executing)invocation_.attempted=true;invocation_.stage=result.state==PlayerHandoffScheduleState::Unknown?"scheduled-outcome-unknown":"scheduled-node-pending";invocation_.message="Waiting for the correlated native player-update node; no repeat or immediate fallback";}
    }
    void handoff_journal(const char* phase,const PlayerTransformSnapshot& expected,Entity candidate,PlayerHandoffProbeContext context)noexcept{
        if(!trace_)return;
        try{
            const auto fresh=[this](){const auto q=qualification_?qualification_():PlayerTransformQualification{};
                return q.process_verified&&q.recreation_verified?PlayerHandoffProbeContext{q.process_token,q.title_base}:PlayerHandoffProbeContext{};};
            trace_(player_handoff_probe_trace(phase,probe_player_handoff(api_,read_,context,expected.actor,candidate,fresh)));
        }catch(...){/* Diagnostics never replace a handoff result or exception. */}
    }
    SpawnHooks creation_hooks(){
        auto hooks=creator_.hooks();auto request=hooks.request_model;
        hooks.request_model=[this,request](auto model){return blocker().empty()&&native_.call("IS_MODEL_A_PED",{model})[0]&&request(model);};
        return hooks;
    }
    PlayerTransformSubmission replace(const PlayerTransformSnapshot& expected,Entity candidate,bool retire_previous=true,bool existing=false){
        invocation_={};
        auto refused=[this](const char* stage,std::string why){invocation_.stage=stage;invocation_.message=std::move(why);return PlayerTransformSubmission::Refused;};
        if(const auto why=blocker();!why.empty())return refused("qualification-refused",why);
        if(existing&&(!original_||!original_valid(*original_)||candidate.lo!=original_->actor.lo||candidate.hi!=original_->actor.hi))return refused("original-body-refused","Captured original body no longer matches its canonical registration");
        if(original_&&same_snapshot_identity(expected,*original_))retire_previous=false;
        auto current=observation_.snapshot();
        if(!current||current->process_token!=expected.process_token||current->player_index!=expected.player_index||
            current->persona!=expected.persona||current->model!=expected.model||current->actor.lo!=expected.actor.lo||current->actor.hi!=expected.actor.hi)
            return refused("player-preflight-refused","Player identity, model, process or logical persona changed at native handoff preflight");
        const auto q=qualification_?qualification_():PlayerTransformQualification{};
        const auto kind=observe_player_candidate_kind(native_,candidate,q.candidate_kind_verified);
        if(kind.observed){
            invocation_.candidate_is_ped=kind.is_ped;
            invocation_.candidate_kind_observed=kind.observed;
            if(!invocation_.candidate_is_ped)return refused("candidate-not-ped","Prepared GUID does not resolve as a ped in the qualified entity-kind predicate; no handoff submitted");
        }
        // Installed wrapper: index byte, GUID16, three booleans. Zero selects
        // the existing transfer branches. Preserve only the exact captured
        // canonical body; generated bodies use normal deferred retirement.
        // No custom deletion, new-body creation or pose write on return.
        invocation_.stage="preparing-schedule";
        invocation_.message="Preparing one native player-update schedule; no handoff invoked from this callback";
        if(trace_)trace_("Player handoff entering: candidate="+std::to_string(candidate.lo)+":"+std::to_string(candidate.hi)+" old="+std::to_string(expected.actor.lo)+":"+std::to_string(expected.actor.hi));
        const PlayerHandoffProbeContext journal_context{expected.process_token,q.title_base};
        handoff_journal("before-schedule",expected,candidate,journal_context);
        const auto target_model=native_.checked_call("GET_ENTITY_MODEL",{candidate.lo,candidate.hi});
        if(target_model.state!=NativeCallState::Returned||!target_model.values[0]){invocation_.attempted=false;return refused("target-model-refused","Target model observation failed before scheduling");}
        PlayerHandoffScheduleRequest request;request.process_token=expected.process_token;request.correlation=next_player_handoff_correlation(clock_?clock_():0);
        request.expected_actor=expected.actor;request.expected_model=expected.model;request.expected_index=expected.player_index;request.expected_persona=expected.persona;
        request.target=candidate;request.target_model=target_model.values[0];request.flags[2]=retire_previous?1u:0u;request.target_persona=existing&&original_?original_->persona:0;
        invocation_.schedule_correlation=request.correlation;
        if(!schedule_.submit(request)){invocation_.attempted=false;return refused("schedule-unavailable","No player-update request was accepted; no immediate fallback");}
        invocation_.schedule_submitted=true;poll_scheduled();
        const auto& call=schedule_.receipt();
        if(call.state==PlayerHandoffScheduleState::Refused){invocation_.attempted=false;return refused("schedule-refused","Player-update schedule refused before invocation");}
        if(call.state!=PlayerHandoffScheduleState::Returned)return PlayerTransformSubmission::Attempted;
        handoff_journal("after-scheduled",expected,candidate,journal_context);
        const auto result=static_cast<std::uint64_t>(call.value);
        if(trace_)trace_("Player handoff returned: "+std::to_string(result));
        invocation_.returned=true;invocation_.result=result;
        if(result){invocation_.stage="invocation-returned-nonzero";invocation_.message="Handoff invocation returned nonzero; waiting for current-player readback";return PlayerTransformSubmission::Attempted;}
        current=observation_.snapshot();
        if(current&&current->process_token==expected.process_token&&current->actor.lo==expected.actor.lo&&current->actor.hi==expected.actor.hi&&current->model==expected.model)
            return refused("invocation-returned-zero-player-unchanged","Handoff invocation returned zero and original player remains unchanged; host/core or original native refused it");
        invocation_.stage="invocation-returned-zero-player-uncertain";invocation_.message="Handoff invocation returned zero but player changed or cannot be read; retain the original operation";
        return PlayerTransformSubmission::Attempted;
    }
};
}
