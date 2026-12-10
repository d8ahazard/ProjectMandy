// SPDX-License-Identifier: GPL-3.0-or-later
// Original current-player transactions, including preparation of an owned new
// actor for the game's replacement routine. No raw queue/global writes, input
// suppression, freezing, arbitrary NPC possession or implicit persona changes.
#pragma once
#include "host_abi.hpp"
#include "../features/spawn_host_adapter.hpp"
#include <cmath>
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
};
class PlayerTransformController {
public:
    explicit PlayerTransformController(PlayerTransformHooks hooks):hooks_(std::move(hooks)){}
    bool active()const{return result_.pending;}
    bool continuation_requested()const{return continuation_requested_;}
    const PlayerTransformResult& result()const{return result_;}
    bool begin(PlayerTransformRequest request,std::uint64_t now){
        if(active()||!request.model||!request.correlation||request.correlation==last_correlation_)return false;
        const auto why=hooks_.blocker?hooks_.blocker():"Player transformation adapter is unavailable";
        if(!why.empty()){result_={};result_.phase=PlayerTransformPhase::Failed;result_.message=why;return false;}
        auto before=hooks_.observe?hooks_.observe():std::nullopt;
        if(!before||!before->actor||!before->model||!before->process_token||before->player_index>255){
            result_={};result_.phase=PlayerTransformPhase::Failed;result_.message="Wait for a stable current player";return false;
        }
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
    NativePlayerCandidatePose(NativePort& native,std::function<PlayerTransformQualification()> q):native_(native),qualification_(std::move(q)){}
    void reset(){anchor_.reset();candidate_={};model_=deadline_=0;reads_=0;attempted_=uncertain_=false;}
    PlayerCandidatePoseResult prepare(const PlayerTransformSnapshot& current,Entity candidate,std::uint64_t model,std::uint64_t now){
        auto fail=[&](const char* why){return PlayerCandidatePoseResult{PlayerCandidatePoseState::Refused,{},why};};
        const auto q=qualification_?qualification_():PlayerTransformQualification{};
        if(!q.process_verified||!q.observation_verified||!q.motion_verified||q.process_token!=current.process_token||!current.actor||!candidate||!model||same(candidate,current.actor))return fail("Exact owned-candidate motion and current-player contracts are unavailable");
        for(auto name:{"SET_ENTITY_COORDS_NO_OFFSET","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","PLAYER_PED_ID","GET_PLAYER_INDEX"})if(!native_.available(name))return fail("Owned-candidate coordinate binding is unavailable");
        if(uncertain_)return {PlayerCandidatePoseState::Unknown,{},"Candidate alignment outcome uncertain; no coordinate resend"};
        if(!native_.call("DOES_ENTITY_EXIST",{candidate.lo,candidate.hi})[0]||native_.call("GET_ENTITY_MODEL",{candidate.lo,candidate.hi})[0]!=model)return fail("Owned candidate identity changed before alignment");
        const auto actual_player=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if(!same(actual_player,current.actor)||native_.call("GET_PLAYER_INDEX",{})[0]!=current.player_index)return fail("Controlled player changed before candidate alignment");
        if(!attempted_){
            if(!finite(current.position)||now>UINT64_MAX-1500)return fail("Fresh player alignment pose is invalid");
            anchor_=current;candidate_=candidate;model_=model;deadline_=now+1500;attempted_=true;
            try{native_.call("SET_ENTITY_COORDS_NO_OFFSET",{candidate.lo,candidate.hi,xy_slot(current.position),fslot(current.position.z),1,0,0,fslot(-1.f)});}
            catch(...){uncertain_=true;return {PlayerCandidatePoseState::Unknown,{},"Candidate alignment invocation uncertain; never resend"};}
            return {PlayerCandidatePoseState::Pending,{},"Owned candidate moved once to fresh player position; confirming readback"};
        }
        if(!anchor_||!same(candidate,candidate_)||model!=model_||!same(current.actor,anchor_->actor)||current.model!=anchor_->model||current.process_token!=anchor_->process_token||current.player_index!=anchor_->player_index||current.persona!=anchor_->persona)return fail("Player or owned candidate changed during alignment");
        if(now>=deadline_)return fail("Owned candidate alignment did not settle within1500ms; no handoff submitted");
        if(!finite(current.position)||distance(current.position,anchor_->position)>1.f)return fail("Player moved more than one metre during candidate alignment; no handoff submitted");
        const auto point=slot_value<Vec3>(native_.call("GET_ENTITY_COORDS",{candidate.lo,candidate.hi,1}));
        if(finite(point)&&distance(point,anchor_->position)<=.25f){if(++reads_>=3)return {PlayerCandidatePoseState::Ready,*anchor_,"Owned candidate position confirmed in three fresh reads"};}else reads_=0;
        return {PlayerCandidatePoseState::Pending,{},"Waiting for exact owned-candidate position; original move is not resent"};
    }
private:
    NativePort& native_;std::function<PlayerTransformQualification()> qualification_;std::optional<PlayerTransformSnapshot> anchor_;Entity candidate_{};std::uint64_t model_{},deadline_{};unsigned reads_{};bool attempted_{},uncertain_{};
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    static bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<=100000&&std::abs(p.y)<=100000&&std::abs(p.z)<=100000;}
    static float distance(Vec3 a,Vec3 b){const auto x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z;}
};
class NativePlayerRecreationPort {
public:
    struct InvocationStatus {
        bool attempted{},returned{};std::uint64_t result{};std::string stage,message;
        bool candidate_kind_observed{},candidate_is_ped{};
        bool player_predicate_observed{},player_predicate_value{};
    };
    NativePlayerRecreationPort(const HostApi* api,NativePort& native,MemoryReader read,
        std::function<std::uint64_t()> clock,std::function<PlayerTransformQualification()> qualification,
        std::function<SpawnHostQualification()> creation_qualification)
        :native_(native),qualification_(std::move(qualification)),creation_qualification_(std::move(creation_qualification)),observation_(api,native,qualification_),
         creator_(api,native,std::move(read),creation_qualification_),candidate_pose_(native,qualification_),
         adapter_({[this](){return blocker();},[this](){return observation_.snapshot();},creation_hooks(),
            [this](const auto& before,Entity candidate){return replace(before,candidate);},std::move(clock),
            [this](){const auto q=qualification_?qualification_():PlayerTransformQualification{};return q.process_token;},
            [this](){return invocation_.message;},[this](const auto& current,Entity candidate,auto model,auto now){return candidate_pose_.prepare(current,candidate,model,now);}}){}
    PlayerTransformHooks hooks(){
        auto hooks=adapter_.hooks();const auto request=hooks.request_model;
        hooks.request_model=[this,request](auto model){invocation_={};candidate_pose_.reset();return request(model);};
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
        return hooks;
    }
    PlayerRecreationStatus status()const{return adapter_.status();}
    const InvocationStatus& invocation_status()const{return invocation_;}
    std::string blocker()const{
        const auto q=qualification_?qualification_():PlayerTransformQualification{};
        if(!q.recreation_verified)return "Original player-actor replacement and cleanup contracts are not qualified";
        const auto creation=creation_qualification_?creation_qualification_():SpawnHostQualification{};
        if(!q.process_token||creation.process_token!=q.process_token)return "Creation and player replacement belong to different process qualifications";
        if(const auto why=observation_.observation_blocker();!why.empty())return why;
        if(const auto why=creator_.blocker(SpawnKind::Ped);!why.empty())return why;
        if(!native_.available("_CHANGE_PLAYER_TO_PED"))return "Original six-cell player-actor replacement binding is unavailable";
        return {};
    }
private:
    NativePort& native_;std::function<PlayerTransformQualification()> qualification_;std::function<SpawnHostQualification()> creation_qualification_;
    NativePlayerTransformPort observation_;HostSpawnAdapter creator_;NativePlayerCandidatePose candidate_pose_;PlayerRecreationAdapter adapter_;
    InvocationStatus invocation_;
    SpawnHooks creation_hooks(){
        auto hooks=creator_.hooks();auto request=hooks.request_model;
        hooks.request_model=[this,request](auto model){return blocker().empty()&&native_.call("IS_MODEL_A_PED",{model})[0]&&request(model);};
        return hooks;
    }
    PlayerTransformSubmission replace(const PlayerTransformSnapshot& expected,Entity candidate){
        invocation_={};
        auto refused=[this](const char* stage,std::string why){invocation_.stage=stage;invocation_.message=std::move(why);return PlayerTransformSubmission::Refused;};
        if(const auto why=blocker();!why.empty())return refused("qualification-refused",why);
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
        // the ordinary transfer branches; no story-character identifier or
        // direct actor/global-pointer write is supplied by the addon.
        invocation_.attempted=true;invocation_.stage="invocation-started";
        invocation_.message="Original handoff invocation started; outcome not yet observed";
        const auto result=native_.call("_CHANGE_PLAYER_TO_PED",{expected.player_index,candidate.lo,candidate.hi,0,0,0})[0];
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
