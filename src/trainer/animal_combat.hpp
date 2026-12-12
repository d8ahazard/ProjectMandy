// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "sandbox_motion.hpp"
#include "script_task_status.hpp"
#include <array>
#include <cstddef>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <stdexcept>

namespace mandy {
// Opt-in qualification is a contract guard, never a claim of a demonstrated hit.
struct AnimalCombatProfile {
    std::uint64_t process{};
    bool verified{},input_verified{};
    std::function<bool(std::uint64_t)> model_supported;
    // Explicit candidate-body allowlist, not a live hit/animation claim.
    std::function<bool(std::uint64_t)> direct_melee_supported;
};
// First live qualification body: exact locally indexed Bengal Tiger model.
// Keep other animal rigs unavailable until their own native action is observed.
inline bool direct_animal_melee_candidate(std::uint64_t model){return model==0xe7f7f58dc54686d9ULL;}
enum class AnimalCombatPhase { Idle,Submitted,Pending,Finished,CancelRequested,ReadbackUnknown,Refused };
inline const char* animal_combat_phase_name(AnimalCombatPhase phase) {
    switch(phase){
        case AnimalCombatPhase::Idle:return "idle";case AnimalCombatPhase::Submitted:return "submitted";
        case AnimalCombatPhase::Pending:return "pending";case AnimalCombatPhase::Finished:return "finished";
        case AnimalCombatPhase::CancelRequested:return "cancel_requested";
        case AnimalCombatPhase::ReadbackUnknown:return "readback_unknown";case AnimalCombatPhase::Refused:return "refused";
    }
    return "readback_unknown";
}
struct AnimalCombatStatus {
    AnimalCombatPhase phase{AnimalCombatPhase::Idle};
    bool submitted{},pending{},cancel_requested{},task_observed{},registered_observed{},terminal_confirmed{},scope_lost{},finished_record_observed{};
    bool melee_observed{},damage_observed{},health_readback_available{},player_route_observed{};
    bool action_task139_observed{},action_task139_active{},action_task139_readback_available{};
    std::uint64_t action_task139_sample_ms{};
    Entity actor{},target{};
    std::uint64_t process{},model{},target_model{},health_before{},health_after{};
    int task_status{-1};
    std::string message{"Generic animal combat is experimental and off by default"};
};
// TASK_MELEE copies this script request synchronously through37C0750.
// The exact source GUID is at+0,target GUID+0x10; optional bytes+0x20..43
// remain zero, leaving action selection to the engine; a damaging default
// is not yet verified. No action hash, animation, flags or damage are invented.
struct alignas(16) AnimalMeleeRequest {
    Entity actor{},target{};
    std::array<std::uint8_t,0x24> options{};
    std::array<std::uint8_t,0xc> alignment_padding{};
};
static_assert(offsetof(AnimalMeleeRequest,actor)==0&&offsetof(AnimalMeleeRequest,target)==0x10);
static_assert(offsetof(AnimalMeleeRequest,options)==0x20&&alignof(AnimalMeleeRequest)==16&&sizeof(AnimalMeleeRequest)==0x50);
struct alignas(16) GuardedAnimalMeleeRequest {
    std::array<std::uint64_t,2> prefix{0x504d414e494d414cULL,0x4755415244524551ULL};
    AnimalMeleeRequest request{};
    std::array<std::uint64_t,2> suffix{0x4755415244524551ULL,0x504d414e494d414cULL};
    bool intact()const{return prefix==std::array<std::uint64_t,2>{0x504d414e494d414cULL,0x4755415244524551ULL}
        &&suffix==std::array<std::uint64_t,2>{0x4755415244524551ULL,0x504d414e494d414cULL};}
};
class AnimalCombat {
public:
    static constexpr std::uint32_t duration_ms=2500;
    static constexpr std::uint32_t script_dispatch=0x7a;
    static constexpr std::uint32_t attack_action=0x07ce1e61;
    static constexpr std::uint32_t melee_action=0xb2f377e8; // Exact installed INPUT_MELEE_ATTACK.
    AnimalCombat(NativePort& native,std::function<AnimalCombatProfile()> profile):native_(native),profile_(std::move(profile)){}
    const AnimalCombatStatus& status()const{return status_;}
    // Pending belongs to this operation only. It must never become a global
    // trainer lock or prevent model/vehicle/wardrobe operations from proceeding.
    bool active()const{return status_.pending;}
    bool eligible(){try{return inspect_actor(profile_?profile_():AnimalCombatProfile{}).has_value();}catch(...){return false;}}
    bool begin(const SandboxSubject& target,std::uint64_t now){
        if(status_.pending){status_.message="Previous combat outcome remains pending; no repeated submission";return false;}
        status_={};
        try{
            const auto q=profile_?profile_():AnimalCombatProfile{};const auto actor=inspect_actor(q);
            if(!actor)return refuse("Current animal/process combat contracts are unavailable");
            status_.actor=actor->entity;status_.model=actor->model;status_.process=q.process;
            if(target.process!=q.process||!valid_target(target))return refuse("Target changed, is not a local living NPC, or is outside12 metres");
            status_.target=target.entity;status_.target_model=target.model;
            status_.health_before=status_.health_after=health(target.entity);status_.health_readback_available=true;
            if(player_melee().first)return refuse("An existing player melee action is already active; it was not submitted by this controller");
            if(!script_task_terminal(task()))return refuse("An existing direct melee task is present; it is not owned by this controller");
            if(!same_scope())return refuse("Player changed during combat preflight");
            submitted_at_=now;next_=now;terminal_reads_=0;
            // Mark before crossing the void native boundary. An exception or
            // a timeout can never authorize another invocation.
            status_.phase=AnimalCombatPhase::Submitted;status_.submitted=status_.pending=true;
            status_.message="One native player melee request submitted; a bite or hit is not yet verified";
            GuardedAnimalMeleeRequest packet;packet.request.actor=status_.actor;packet.request.target=status_.target;
            const auto expected_actor=packet.request.actor,expected_target=packet.request.target;
            const auto result=native_.checked_call("TASK_MELEE",{reinterpret_cast<std::uintptr_t>(&packet.request)});
            if(!packet.intact()||!sandbox_same(packet.request.actor,expected_actor)||!sandbox_same(packet.request.target,expected_target)
                ||std::any_of(packet.request.options.begin(),packet.request.options.end(),[](auto byte){return byte!=0;})
                ||std::any_of(packet.request.alignment_padding.begin(),packet.request.alignment_padding.end(),[](auto byte){return byte!=0;})){
                unknown("Native melee request buffer changed; outcome uncertain, request will not be repeated");
            }else if(result.state==NativeCallState::NotSubmitted||result.state==NativeCallState::Unavailable){
                status_.pending=status_.submitted=false;return refuse("Native player melee request was not submitted");
            }else if(result.state!=NativeCallState::Returned||result.values[0]!=1){
                unknown("Native player melee submission outcome is unknown; it will not be repeated");
            }
            return true;
        }catch(...){return refuse("Combat preflight readback failed; nothing submitted");}
    }
    void cancel(std::string reason="Cancellation requested"){
        if(!status_.pending)return;
        status_.cancel_requested=true;status_.phase=AnimalCombatPhase::CancelRequested;
        status_.message=std::move(reason)+"; no task-clear issued, waiting for native completion";
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!status_.pending)return;
        if(!allowed&&!status_.cancel_requested)cancel("Menu, focus or input ownership changed");
        if(now<next_)return;next_=now+50;
        status_.action_task139_active=status_.action_task139_readback_available=false;
        try{
            if(!same_scope()){
                status_.scope_lost=true;status_.cancel_requested=true;
                unknown("Player/process/model changed; no operation on replacement actor, original outcome remains pending");return;
            }
            status_.scope_lost=false;
            if(!observe_action_task(now)){status_.scope_lost=true;unknown("Player/process/model changed during action-task observation; no further read on replacement actor");return;}
            const int current=task();status_.task_status=current;
            if(script_task_registered(current))status_.registered_observed=true;
            const auto observed=player_melee();
            if(observed.first&&sandbox_same(observed.second,status_.target)){
                // Original1E1AB20 injects a player's melee into root16 and
                // deliberately returns null, so no script122 is registered.
                status_.player_route_observed=status_.task_observed=true;terminal_reads_=0;
                status_.phase=status_.cancel_requested?AnimalCombatPhase::CancelRequested:AnimalCombatPhase::Pending;
                status_.message="Native player melee137 targets the captured NPC; observing real damage";
            }else if(status_.player_route_observed){
                if(observed.first)unknown("Player melee target changed; no task clear or attack repeated");
                else if(++terminal_reads_>=2){
                    status_.pending=false;status_.terminal_confirmed=true;status_.phase=AnimalCombatPhase::Finished;
                    status_.message="Native player melee ended on two readbacks; controls remain game-owned";
                }
            }else if(script_task_running_or_scheduled(current)){
                status_.task_observed=true;terminal_reads_=0;
                status_.phase=status_.cancel_requested?AnimalCombatPhase::CancelRequested:AnimalCombatPhase::Pending;
                status_.message=status_.cancel_requested?"Waiting for the captured combat task to end naturally":"Player melee request active; observing actual melee and target health";
            }else if(script_task_terminal(current)){
                status_.finished_record_observed=status_.finished_record_observed||script_task_finished_record(current);
                if(status_.registered_observed||status_.finished_record_observed){
                    if(++terminal_reads_>=2){
                        status_.pending=false;status_.terminal_confirmed=true;status_.phase=AnimalCombatPhase::Finished;
                        status_.message="Captured player melee is terminal on two readbacks; no tasks were cleared";
                    }
                }else unknown("Submitted combat has not been observed; absence alone does not prove cleanup");
            }else if(current==0){terminal_reads_=0;status_.phase=AnimalCombatPhase::Submitted;status_.message="Combat record is initializing; no second request submitted";}
            else{terminal_reads_=0;unknown("Native combat task status is unknown; no resubmission or task clearing");}
            observe_effects();
            // Wall time is diagnostic only: menus or streaming can stop the
            // engine clock, and a void task call provides no exclusive handle.
            if(status_.pending&&now>=submitted_at_&&now-submitted_at_>=duration_ms+1000&&!script_task_terminal(current))
                status_.message+="; host deadline passed, native completion is still pending";
        }catch(...){unknown("Combat readback is unavailable; original submission remains pending");}
    }
    // Read-only optional input sample. Root owns enabling/routing, and still
    // chooses an exact target separately; this never synthesizes a key or task.
    bool sample_attack(std::uint64_t now,bool allowed){
        if(sampled_&&sampled_at_==now)return false;sampled_=true;sampled_at_=now;
        if(!allowed)return false;
        try{
            const auto q=profile_?profile_():AnimalCombatProfile{};
            if(!q.input_verified||!native_.available("IS_CONTROL_JUST_PRESSED")||!inspect_actor(q))return false;
            // Both are original installed action registrations. Leave their native
            // values intact: this observes an edge, never synthesizes controls.
            if((native_.call("IS_CONTROL_JUST_PRESSED",{0,attack_action})[0]&255)!=0)return true;
            return(native_.call("IS_CONTROL_JUST_PRESSED",{0,melee_action})[0]&255)!=0;
        }catch(...){return false;}
    }
private:
    NativePort& native_;std::function<AnimalCombatProfile()> profile_;AnimalCombatStatus status_;
    std::uint64_t submitted_at_{},next_{},sampled_at_{};unsigned terminal_reads_{};bool sampled_{};
    bool refuse(std::string message){status_.phase=AnimalCombatPhase::Refused;status_.message=std::move(message);return false;}
    void unknown(std::string message){terminal_reads_=0;status_.phase=AnimalCombatPhase::ReadbackUnknown;status_.message=std::move(message);}
    bool exists(Entity e){return e&&(native_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255)!=0;}
    std::uint64_t model(Entity e){return native_.call("GET_ENTITY_MODEL",{e.lo,e.hi})[0];}
    std::uint64_t health(Entity e){const auto h=native_.call("GET_ENTITY_HEALTH",{e.lo,e.hi})[0];if(h>100000)throw std::runtime_error("Invalid health readback");return h;}
    std::optional<SandboxSubject> inspect_actor(const AnimalCombatProfile& q){
        if(!q.verified||!q.process||!q.model_supported||!q.direct_melee_supported||!native_.checked_calls_available())return {};
        for(auto n:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_HEALTH","GET_ENTITY_COORDS","IS_ENTITY_A_PED","IS_PED_A_PLAYER","NETWORK_GET_ENTITY_IS_NETWORKED","TASK_MELEE","GET_SCRIPT_TASK_STATUS","IS_PED_IN_MELEE_COMBAT","GET_MELEE_TARGET_FOR_PED"})if(!native_.available(n))return {};
        const auto actor=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if(!exists(actor)||!health(actor)||native_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{actor.lo,actor.hi})[0])return {};
        const auto key=model(actor);if(!key||!q.model_supported(key)||!q.direct_melee_supported(key))return {};
        return SandboxSubject{actor,key,q.process,{}};
    }
    bool same_scope(){
        const auto q=profile_?profile_():AnimalCombatProfile{};
        if(!q.verified||q.process!=status_.process||!q.model_supported||!q.model_supported(status_.model)
            ||!q.direct_melee_supported||!q.direct_melee_supported(status_.model))return false;
        const auto current=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        return sandbox_same(current,status_.actor)&&exists(current)&&model(current)==status_.model;
    }
    std::pair<bool,Entity> player_melee(){
        const auto active=native_.checked_call("IS_PED_IN_MELEE_COMBAT",{status_.actor.lo,status_.actor.hi});
        const auto target=native_.checked_call("GET_MELEE_TARGET_FOR_PED",{status_.actor.lo,status_.actor.hi});
        if(active.state!=NativeCallState::Returned||target.state!=NativeCallState::Returned)throw std::runtime_error("Player melee observation unavailable");
        return {(active.values[0]&255)!=0,slot_value<Entity>(target.values)};
    }
    int task(){const auto result=native_.checked_call("GET_SCRIPT_TASK_STATUS",{status_.actor.lo,status_.actor.hi,script_dispatch,0});
        if(result.state!=NativeCallState::Returned)throw std::runtime_error("Melee task readback unavailable");return static_cast<int>(result.values[0]);}
    bool valid_target(const SandboxSubject& target){
        const auto e=target.entity;
        if(!exists(e)||sandbox_same(e,status_.actor)||model(e)!=target.model||!health(e)
            ||!(native_.call("IS_ENTITY_A_PED",{e.lo,e.hi})[0]&255)
            ||native_.call("IS_PED_A_PLAYER",{e.lo,e.hi})[0]
            ||native_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{e.lo,e.hi})[0])return false;
        const auto a=slot_value<Vec3>(native_.call("GET_ENTITY_COORDS",{status_.actor.lo,status_.actor.hi,1}));
        const auto b=slot_value<Vec3>(native_.call("GET_ENTITY_COORDS",{e.lo,e.hi,1}));
        return sandbox_position(a)&&sandbox_position(b)&&sandbox_distance(a,b)<=144.f;
    }
    bool observe_action_task(std::uint64_t now){
        //137 is the melee parent. The original action descendant lookup
        //13C4A40 identifies139 separately; neither activity proves a hit.
        // This read belongs only to the existing active, identity-checked
        //50ms observation window, never an idle/per-frame catalog query.
        if(!native_.available("GET_IS_TASK_ACTIVE"))return true;
        try{
            const auto result=native_.checked_call("GET_IS_TASK_ACTIVE",{status_.actor.lo,status_.actor.hi,139});
            if(!same_scope())return false;
            if(result.state!=NativeCallState::Returned)return true;
            status_.action_task139_readback_available=true;status_.action_task139_sample_ms=now;
            status_.action_task139_active=(result.values[0]&255)!=0;
            status_.action_task139_observed=status_.action_task139_observed||status_.action_task139_active;
        }catch(...){/* Optional read failure must never invent a hit or replay. */}
        return true;
    }
    void observe_effects(){
        try{status_.melee_observed=status_.melee_observed||(native_.call("IS_PED_IN_MELEE_COMBAT",{status_.actor.lo,status_.actor.hi})[0]&255)!=0;}catch(...){}
        status_.health_readback_available=false;
        try{
            if(exists(status_.target)&&model(status_.target)==status_.target_model){
                status_.health_after=health(status_.target);status_.health_readback_available=true;
                status_.health_before=std::max(status_.health_before,status_.health_after);
                status_.damage_observed=status_.damage_observed||status_.health_after<status_.health_before;
            }
        }catch(...){}
    }
};
}
