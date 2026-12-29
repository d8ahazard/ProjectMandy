// Original native-cell adapter. All new contracts default unavailable; exported
// names and an extended HostApi alone are never mutation qualification.
#pragma once
#include "sandbox_motion.hpp"
#include "script_owner_lookup.hpp"
#include "camera_target_probe.hpp"
#include "reticle_cues.hpp"
#include "physics_impulse.hpp"
#include "ped_physics_preparation.hpp"
#include "ped_detach_preparation.hpp"
#include "prop_activation.hpp"
#include <chrono>
#include <functional>

namespace mandy {
// This title's Euler getters/setter use radians. The trainer's motion/UI
// contract uses degrees; convert only at this native boundary. FOV is separate.
inline Vec3 sandbox_rotation_degrees(Vec3 radians){constexpr float scale=57.29577951308232f;return {radians.x*scale,radians.y*scale,radians.z*scale};}
inline Vec3 sandbox_rotation_radians(Vec3 degrees){constexpr float scale=.0174532925199433f;return {degrees.x*scale,degrees.y*scale,degrees.z*scale};}
struct SandboxQualification {
    std::uint64_t process_token{};
    bool entity_reads{},pose{},collision{},camera{},targeting{},velocity{},owner_tick{},world_targets{},freeze_owner_context{},freeze_owner_lookup{},exact_motion{},camera_ray{},physics_targets{},rendered_view{},physics_impulse{},ped_physics_preparation{},ped_detach{},prop_activation{};
};
class NativeSandboxPort final:public SandboxPort {
public:
    using Profile=std::function<SandboxQualification()>;
    using Owned=std::function<bool(Entity)>;
    using OwnerLookup=std::function<std::optional<std::uint32_t>(std::uint32_t)>;
    using StoryProtection=std::function<std::string(const SandboxSubject&)>;
    void story_protection(StoryProtection protect){story_protection_=std::move(protect);}
    NativeSandboxPort(NativePort& port,const HostApi* api,Profile profile,Owned owned={},OwnerLookup lookup={}):port_(port),api_(api),profile_(std::move(profile)),owned_(std::move(owned)),owner_lookup_(std::move(lookup)),probe_(port,true),impulse_(port,[this](){const auto q=this->profile();return PhysicsImpulseQualification{q.process_token,q.physics_impulse};}),ped_preparation_(port,[this](){const auto q=this->profile();return PhysicsImpulseQualification{q.process_token,q.ped_physics_preparation};}),ped_throw_preparation_(port,[this](){const auto q=this->profile();return PhysicsImpulseQualification{q.process_token,q.ped_physics_preparation};}),ped_hold_preparation_(port,[this](){const auto q=this->profile();return PhysicsImpulseQualification{q.process_token,q.ped_physics_preparation};}),ped_detach_(port,[this](){const auto q=this->profile();return PhysicsImpulseQualification{q.process_token,q.ped_detach};}),prop_activation_(port,[this](){const auto q=this->profile();return PhysicsImpulseQualification{q.process_token,q.prop_activation&&q.world_targets&&q.physics_targets&&q.collision};}){}
    std::string blocked(bool camera,bool target=false)const override {
        const auto q=profile();
        if(!q.process_token||!q.entity_reads||!q.pose)return "Current-process sandbox pose/freeze contracts are not qualified";
        if(!q.rendered_view)return "The displayed camera view is not qualified for this process";
        if(!api_||api_->major!=1||!api_->is_blocked||api_->is_blocked())return "Sandbox script host is unavailable or blocked";
        if(target){
            if(!dynamic_hold()||!(q.camera_ray||q.targeting))return "Dynamic telekinesis targeting, velocity and local-physics contracts are not qualified";
            if(!has({"SET_ENTITY_VELOCITY","ACTIVATE_PHYSICS","DOES_ENTITY_HAVE_PHYSICS"}))return "Dynamic hold native contracts are unavailable";
            return {};
        }
        if(!q.freeze_owner_context||!q.freeze_owner_lookup||!owner_lookup_||!host_script_context_available(api_)||!has({"GET_ID_OF_THIS_THREAD","GET_HASH_OF_THIS_SCRIPT_NAME"}))return "Stable script freeze-owner context is not qualified";
        if(!camera&&!q.exact_motion)return "Exact-coordinate movement is not qualified for this process";
        if(!camera&&!q.collision)return "Collision capture/restore contracts are not qualified";
        if(camera&&(!q.camera||!q.owner_tick||!host_owner_tick_available(api_)))return "Free camera requires qualified camera contracts and owner-script tick API 1.10";
        if(target&&(!(q.camera_ray||q.targeting)||!q.physics_targets||!q.physics_impulse||(!q.world_targets&&!owned_)))return "Telekinesis requires qualified targeting and dynamic local-physics checks";
        if(target)return impulse_.blocker();
        return {};
    }
    std::string cleanup_blocked(bool camera,bool target=false)const override {
        const auto q=profile();
        if(!base_ready())return "Captured entity cleanup awaits current-process pose and host contracts";
        if(target&&!freeze_owner_)return {}; // dynamic target owns no freeze/collision mutation
        if(!q.freeze_owner_context||!host_script_context_available(api_)||!has({"GET_ID_OF_THIS_THREAD","GET_HASH_OF_THIS_SCRIPT_NAME"}))return "Captured freeze-owner cleanup contracts are unavailable";
        if(!camera&&!q.collision)return "Captured collision restoration contracts are unavailable";
        if(camera&&(!q.camera||!q.owner_tick||!host_owner_tick_available(api_)))return "Owned camera restoration awaits its original contracts";
        // No ray, target eligibility, velocity, motion, or new UID->program
        // lookup is needed to release an already captured exact owner.
        return {};
    }
    std::optional<SandboxSubject> current()override {
        if(!base_ready())return {};
        const auto e=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        // Moving a passenger independently can break the owning vehicle task.
        // This first controller is deliberately on-foot only.
        if(e&&has({"GET_VEHICLE_PED_IS_USING"})&&slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{e.lo,e.hi,0})))return {};
        return inspect(e);
    }
    std::optional<SandboxSubject> inspect(Entity entity)override {
        if(!base_ready()||!entity||!has({"DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","_IS_ENTITY_FROZEN"}))return {};
        if(!(port_.call("DOES_ENTITY_EXIST",{entity.lo,entity.hi})[0]&255))return {};
        SandboxSubject out;out.entity=entity;out.process=profile().process_token;
        out.model=port_.call("GET_ENTITY_MODEL",{entity.lo,entity.hi})[0];
        if(profile().physics_targets&&has({"IS_ENTITY_A_VEHICLE"}))out.vehicle=(port_.call("IS_ENTITY_A_VEHICLE",{entity.lo,entity.hi})[0]&255)!=0;
        out.position=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{entity.lo,entity.hi,1}));
        out.frozen=(port_.call("_IS_ENTITY_FROZEN",{entity.lo,entity.hi})[0]&255)!=0;
        if(profile().collision&&has({"GET_ENTITY_COLLISION_DISABLED"}))out.collision_disabled=(port_.call("GET_ENTITY_COLLISION_DISABLED",{entity.lo,entity.hi})[0]&255)!=0;
        if(!out.model||!sandbox_position(out.position))return {};
        return out;
    }
    std::optional<SandboxSubject> target()override {return observe_target(std::nullopt);}
    std::optional<SandboxSubject> observe_target(std::optional<std::uint64_t> preview_time){
        target_error_="Aim at a nearby local vehicle, object or non-player NPC";
        if(const auto reason=blocked(false,true);!reason.empty()){target_error_=reason;return {};}
        if(profile().camera_ray){
            if(!has({"START_SHAPE_TEST_LOS_PROBE","GET_SHAPE_TEST_RESULT"})){target_error_="Camera-ray native is unavailable; no fallback was dispatched";return {};}
            const auto actor=current();const auto view=gameplay_view();
            if(!actor||!view){probe_.cancel();target_error_="Current player or camera is unavailable";return {};}
            const CameraProbeFrame frame{actor->entity,actor->model,actor->process,view->position,sandbox_forward(view->rotation)};
            const auto tick=clock();
            if(preview_time)surface_=cue_cache_.update(frame,probe_.preview_center(frame,tick),*preview_time);
            const auto hit=probe_.select(frame,tick);
            target_error_=probe_.message();
            if(!hit)return {};
            const auto subject=inspect(*hit);
            if(!subject||!eligible(*subject,true,true)){
                if(!subject)target_error_="The hit entity is no longer available";
                probe_.reject_selection(*hit,target_error_,clock());proof_subject_.reset();return {};
            }
            const auto generation=probe_.completed_generation();
            if(proof_subject_&&proof_generation_==generation&&
               (!sandbox_same(proof_subject_->entity,subject->entity)||proof_subject_->model!=subject->model||
                sandbox_distance(proof_subject_->position,subject->position)>.25f)){
                probe_.cancel();proof_subject_.reset();target_error_="Target moved outside its recent visibility proof; checking again";return {};
            }
            if(!proof_subject_||proof_generation_!=generation){proof_subject_=subject;proof_generation_=generation;}
            return subject;
        }
        if(!profile().targeting||!has({"GET_PLAYER_INDEX","GET_PLAYER_TARGET_ENTITY"})){target_error_="Weapon target query is unavailable";return {};}
        struct alignas(16) Output {Entity entity{};std::uint64_t guard0{0x718293a4b5c6d7e8ull},guard1{0x1928374655aabbccull};} out;
        const auto player=port_.call("GET_PLAYER_INDEX",{})[0];
        if(!(port_.call("GET_PLAYER_TARGET_ENTITY",{player,reinterpret_cast<std::uintptr_t>(&out.entity)})[0]&255)||
            out.guard0!=0x718293a4b5c6d7e8ull||out.guard1!=0x1928374655aabbccull||!out.entity)return {};
        const auto subject=inspect(out.entity);
        return subject&&eligible(*subject,true,true)?subject:std::nullopt;
    }
    // Presses own a fresh query, independent of the reticle preview. Keep
    // the original sight line when the camera moves in flight and recheck
    // both actor and target identity before any existing physical operation.
    std::optional<SandboxSubject> power_target()override{
        if(!profile().camera_ray)return target();
        if(const auto reason=blocked(false,true);!reason.empty()){cancel_power_target();target_error_=reason;return {};}
        const auto actor=current();
        if(!actor){cancel_power_target();target_error_="Current player is unavailable";return {};}
        if(!power_frame_){
            cancel_preview();
            const auto view=gameplay_view();
            if(!view){target_error_="Current camera is unavailable";return {};}
            power_ray_.cancel();
            power_frame_=CameraProbeFrame{actor->entity,actor->model,actor->process,view->position,sandbox_forward(view->rotation)};
        }
        if(!sandbox_same(actor->entity,power_frame_->actor)||actor->model!=power_frame_->model||actor->process!=power_frame_->process){
            cancel_power_target();target_error_="Player changed before targeting completed";return {};
        }
        const auto hit=power_ray_.select(*power_frame_,clock());
        target_error_=power_ray_.message();
        if(!hit){
            if(!power_ray_.pending())power_frame_.reset();
            return {};
        }
        const auto subject=inspect(*hit);
        if(!subject||!eligible(*subject,true,true)){
            if(!subject)target_error_="The aimed entity is no longer available";
            power_ray_.reject_selection(*hit,target_error_,clock());
            if(!power_ray_.pending())power_frame_.reset();
            return {};
        }
        power_frame_.reset();return subject;
    }
    bool power_pending()const{return power_frame_&&power_ray_.pending();}
    void cancel_power_target(){power_frame_.reset();power_ray_.cancel();}
    bool target_pending()const override{return power_pending()||probe_.pending();}
    void cancel_target()override{cancel_power_target();cancel_preview();}
    void poll_target_cleanup()override{
        if(!probe_.pending()&&!probe_.draining()&&!power_ray_.pending()&&!power_ray_.draining())return;
        const auto q=profile();
        if(!q.camera_ray||!base_ready()||!has({"GET_SHAPE_TEST_RESULT"}))return;
        if(q.process_token==probe_.process())probe_.service();
        if(q.process_token==power_ray_.process())power_ray_.service();
    }
    bool acquire_target(const SandboxSubject& subject)override {
        if(manipulation_){target_error_="Release the previous target before taking another";return false;}
        if(!subject_ready(subject)||!eligible(subject,true,true))return false;
        manipulation_=subject;cancel_preview();if(++impulse_correlation_==0)++impulse_correlation_;
        hold_ped_ready_=hold_wake_sent_=hold_wake_unknown_=false;if(++hold_correlation_==0)++hold_correlation_;return true;
    }
    bool target_permitted(const SandboxSubject& subject)override {
        return same_lease(subject)&&subject_ready(subject)&&eligible(subject,false,!hold_ped_ready_&&!hold_wake_sent_);
    }
    void release_manipulation(const SandboxSubject& subject)override {
        if(same_lease(subject)){manipulation_.reset();hold_ped_ready_=hold_wake_sent_=hold_wake_unknown_=false;}
    }
    std::string target_reason()const override{return target_error_;}
    const CameraProbeSnapshot& target_probe_result()const noexcept{return power_frame_?power_ray_.last_result():probe_.last_result();}
    std::uint64_t target_rays_started()const noexcept{return probe_.rays_started()+power_ray_.rays_started();}
    std::uint64_t target_results_polled()const noexcept{return probe_.results_polled()+power_ray_.results_polled();}
    std::uint64_t target_cache_hits()const noexcept{return probe_.cache_hits()+power_ray_.cache_hits();}
    std::uint64_t target_keepalive_polls()const noexcept{return probe_.keepalive_polls()+power_ray_.keepalive_polls();}
    std::uint64_t target_invalid_handles()const noexcept{return probe_.invalid_handles()+power_ray_.invalid_handles();}
    // Owning script thread only. Renderer consumes the caller's atomics, never
    // this mutable snapshot or a native. poll_target_cleanup services native
    // keepalives every eligible callback; only preview work is throttled here.
    ReticleSurface preview_surface()const{return surface_;}
    std::uint32_t preview_target(std::uint64_t now){
        if(now<preview_due_)return preview_state_;
        surface_=ReticleSurface::Unknown;
        if(!blocked(false,true).empty()){cue_cache_.clear();return preview_state_=0;}
        const auto candidate=observe_target(now);
        if(probe_.transport_uncertain()){surface_=ReticleSurface::Unknown;cue_cache_.clear();}
        // Completed/negative proofs need no per-tick entity inspection.
        // Only an already pending native query uses the faster cadence.
        preview_due_=now+(probe_.pending()?16:60);
        const auto& rejection=probe_.last_result().rejection;
        return preview_state_=candidate?2u:probe_.pending()?1u:
            rejection=="no-hit"||rejection=="world-geometry-without-entity"||rejection=="aim-moved-off-hit"?0u:3u;
    }
    void cancel_preview(){cue_cache_.clear();surface_=ReticleSurface::Unknown;probe_.cancel();proof_subject_.reset();preview_state_=0;preview_due_=0;}

    const PhysicsImpulseResult& impulse_result()const noexcept{return impulse_result_;}
    std::optional<SandboxView> gameplay_view()override {
        if(!base_ready()||!profile().rendered_view||!has({"GET_FINAL_RENDERED_CAM_COORD","GET_FINAL_RENDERED_CAM_ROT","GET_FINAL_RENDERED_CAM_FOV"}))return {};
        // Gameplay-camera state can differ from the actual view during idle,
        // cinematic and scripted cameras. Aim, holding and throwing all share
        // this rendered view; owned script-camera getters remain unchanged.
        return SandboxView{slot_value<Vec3>(port_.call("GET_FINAL_RENDERED_CAM_COORD",{})),
            sandbox_rotation_degrees(slot_value<Vec3>(port_.call("GET_FINAL_RENDERED_CAM_ROT",{2}))),float_value(port_.call("GET_FINAL_RENDERED_CAM_FOV",{})[0])};
    }
    bool owner_tick()override{return profile().owner_tick&&host_owner_tick_available(api_)&&api_->script_owner_tick()==0;}
    bool prepare_owner()override {
        if(!base_ready()||!profile().freeze_owner_context||!profile().freeze_owner_lookup||!owner_lookup_||!has({"GET_ID_OF_THIS_THREAD"}))return false;
        const auto uid=port_.call("GET_ID_OF_THIS_THREAD",{})[0];
        if(uid&&uid<=UINT32_MAX){const auto program=owner_lookup_(static_cast<std::uint32_t>(uid));if(program&&*program)return true;}
        // Scheduling request only. No gameplay mutation or unsafe unscoped
        // script-name getter; a later owner-bearing callback retries startup.
        if(profile().owner_tick&&host_owner_tick_available(api_))api_->script_owner_tick();
        return false;
    }
    std::string preparation_blocked(const SandboxSubject& subject)const override {
        if(subject.frozen)return "This entity is already frozen by the game; its freeze ownership is not ours";
        if(subject.collision_disabled&&!can_prepare_prop(subject))return "This entity's collision is already disabled and qualified prop activation is unavailable";
        return {};
    }
    bool entity_gone(Entity entity)override {
        return base_ready()&&entity&&has({"DOES_ENTITY_EXIST"})&&!(port_.call("DOES_ENTITY_EXIST",{entity.lo,entity.hi})[0]&255);
    }
    void release_state(const SandboxSubject& subject)override {
        if(freeze_owner_&&same_freeze_subject(subject))freeze_owner_.reset();
    }
    bool freeze(const SandboxSubject& subject,bool wanted)override {
        if(!subject_ready(subject,!wanted)||!profile().freeze_owner_context||
           (wanted&&!freeze_owner_&&(!profile().freeze_owner_lookup||!owner_lookup_))||!host_script_context_available(api_)||
           !has({"FREEZE_ENTITY_POSITION","GET_ID_OF_THIS_THREAD","GET_HASH_OF_THIS_SCRIPT_NAME"}))return false;
        // Aggregate frozen=true does not identify a script's owner tag. Never
        // acquire on top of another owner or restore true by adding our tag.
        if(wanted&&subject.frozen)return false;
        if(!wanted&&!freeze_owner_)return true; // no owned acquisition occurred
        if(!wanted&&freeze_owner_->release_sent)return same_freeze_subject(subject);
        // The hash getter dereferences a VM frame and is unsafe unscoped.
        // Resolve the current UID through the bounded qualified map instead.
        const auto before_uid=static_cast<std::uint32_t>(port_.call("GET_ID_OF_THIS_THREAD",{})[0]);
        const auto resolved=freeze_owner_?std::optional<std::uint32_t>{freeze_owner_->program}:
            before_uid?owner_lookup_(before_uid):std::nullopt;
        const auto context_program=resolved.value_or(0);
        if(!context_program||api_->script_context_enter(context_program)!=0){if(!wanted)request_cleanup_owner();return false;}
        bool accepted=false;
        try{
            const auto uid=port_.call("GET_ID_OF_THIS_THREAD",{})[0];
            const auto program=static_cast<std::uint32_t>(port_.call("GET_HASH_OF_THIS_SCRIPT_NAME",{})[0]);
            if(uid&&uid<=UINT32_MAX&&(!wanted||uid==before_uid)&&program==context_program){
                if(wanted&&!freeze_owner_)freeze_owner_=FreezeOwner{subject,static_cast<std::uint32_t>(uid),context_program,false};
                if(freeze_owner_&&same_freeze_subject(subject)&&freeze_owner_->uid==uid&&freeze_owner_->program==program){
                    if(!wanted&&freeze_owner_->release_sent)accepted=true;
                    else if(wanted||!freeze_owner_->release_sent){
                        if(!wanted)freeze_owner_->release_sent=true;
                        port_.call("FREEZE_ENTITY_POSITION",{subject.entity.lo,subject.entity.hi,wanted?1u:0u});accepted=true;
                    }
                }
            }
        }catch(...){accepted=false;}
        const int left=api_->script_context_leave();
        if(!wanted&&!accepted&&!freeze_owner_->release_sent)request_cleanup_owner();
        return accepted&&left==0;
    }
    bool collision(const SandboxSubject& subject,bool enabled)override {
        if(!subject_ready(subject,enabled)||!profile().collision||!profile().freeze_owner_context||!host_script_context_available(api_)||
            !has({"SET_ENTITY_COLLISION","GET_ID_OF_THIS_THREAD","GET_HASH_OF_THIS_SCRIPT_NAME"}))return false;
        if(!freeze_owner_)return enabled; // no freeze/collision acquisition occurred
        if(!same_freeze_subject(subject)||(!enabled&&subject.collision_disabled))return false;
        if(enabled&&!freeze_owner_->collision_acquired)return true;
        if((enabled&&freeze_owner_->collision_release_sent)||(!enabled&&freeze_owner_->collision_acquired))return true;
        if(api_->script_context_enter(freeze_owner_->program)!=0){if(enabled)request_cleanup_owner();return false;}
        bool accepted=false;
        try{
            const auto uid=port_.call("GET_ID_OF_THIS_THREAD",{})[0];
            const auto program=static_cast<std::uint32_t>(port_.call("GET_HASH_OF_THIS_SCRIPT_NAME",{})[0]);
            if(uid==freeze_owner_->uid&&program==freeze_owner_->program){
                if(enabled)freeze_owner_->collision_release_sent=true;else freeze_owner_->collision_acquired=true;
                // Keep the existing physical representation while collision is
                // disabled. The installed object branch removes that body via
                // virtual+2A8 when disabled AND keep-physics is false.
                port_.call("SET_ENTITY_COLLISION",{subject.entity.lo,subject.entity.hi,enabled?1u:0u,1,0});accepted=true;
            }
        }catch(...){accepted=false;}
        const int left=api_->script_context_leave();if(enabled&&!accepted&&!freeze_owner_->collision_release_sent)request_cleanup_owner();return accepted&&left==0;
    }
    bool move(const SandboxSubject& subject,Vec3 position)override {
        if(!subject_ready(subject)||!profile().exact_motion||!sandbox_position(position)||!has({"SET_ENTITY_COORDS_NO_OFFSET"}))return false;
        // Continuous motion keeps tasks but must not add the actor height to Z.
        // The no-offset entry point has eight cells, with the final float unchanged.
        port_.call("SET_ENTITY_COORDS_NO_OFFSET",{subject.entity.lo,subject.entity.hi,xy_slot(position),fslot(position.z),1,0,0,fslot(-1.f)});return true;
    }
    bool velocity(const SandboxSubject& subject,Vec3 value)override {
        return submit_velocity(subject,value)==SandboxSubmission::Submitted;
    }
    bool dynamic_hold()const override {
        const auto q=profile();return base_ready()&&q.rendered_view&&q.world_targets&&q.physics_targets&&q.velocity&&q.physics_impulse&&q.collision;
    }
    SandboxThrowPreparation prepare_dynamic_hold(const SandboxSubject& subject,std::uint64_t now)override {
        if(!dynamic_hold()||!same_lease(subject)||!subject_ready(subject)||!eligible(subject,false,true)){
            target_error_="Dynamic hold identity or physics eligibility changed";return SandboxThrowPreparation::Refused;
        }
        const auto actual=inspect(subject.entity);
        if(!actual||actual->frozen||(actual->collision_disabled&&(hold_wake_sent_||!can_prepare_prop(*actual)))){target_error_="Dynamic hold needs an unfrozen target and qualified prop activation before changing disabled collision";return SandboxThrowPreparation::Refused;}
        if(hold_wake_unknown_)return SandboxThrowPreparation::Unknown;
        if(!has({"IS_ENTITY_A_PED","IS_PED_RAGDOLL","ACTIVATE_PHYSICS","DOES_ENTITY_HAVE_PHYSICS"}))return SandboxThrowPreparation::Refused;
        const bool ped=(port_.call("IS_ENTITY_A_PED",{subject.entity.lo,subject.entity.hi})[0]&255)!=0;
        if(!ped&&!hold_wake_sent_&&can_prepare_prop(*actual)){
            const auto prepared=prop_activation_.prepare({subject.entity,subject.model,subject.process},now,hold_correlation_);
            target_error_=prepared.message;
            if(prepared.state==PhysicsPreparationState::Pending)return SandboxThrowPreparation::Pending;
            if(prepared.state==PhysicsPreparationState::Unknown)return SandboxThrowPreparation::Unknown;
            if(prepared.state!=PhysicsPreparationState::Ready)return SandboxThrowPreparation::Refused;
        }
        if(ped){
            if(profile().ped_detach){
                const auto detached=ped_detach_.prepare({subject.entity,subject.model,subject.process},now,hold_correlation_);
                target_error_=detached.message;
                if(detached.state==PhysicsPreparationState::Pending)return SandboxThrowPreparation::Pending;
                if(detached.state==PhysicsPreparationState::Unknown)return SandboxThrowPreparation::Unknown;
                if(detached.state!=PhysicsPreparationState::Ready)return SandboxThrowPreparation::Refused;
            }
            if(!profile().ped_physics_preparation){target_error_="NPC ragdoll preparation/readback is not qualified";return SandboxThrowPreparation::Refused;}
            const bool ragdoll=(port_.call("IS_PED_RAGDOLL",{subject.entity.lo,subject.entity.hi})[0]&255)!=0;
            for(std::size_t i=0;i<hold_unknown_count_;++i){
                const auto& unknown=hold_unknown_tasks_[i];
                if(unknown.process_token==subject.process&&unknown.model==subject.model&&sandbox_same(unknown.entity,subject.entity)){
                    if(!ragdoll){target_error_="Earlier NPC task is still uncertain; a new grab cannot resend it";return SandboxThrowPreparation::Unknown;}
                    hold_unknown_tasks_[i]=hold_unknown_tasks_[--hold_unknown_count_];break;
                }
            }
            // A later observed exit from a previously READY ragdoll is a new
            // state transition. Pending/unknown task calls never reset identity.
            if(hold_ped_ready_&&!ragdoll){
                hold_ped_ready_=false;hold_wake_sent_=false;if(++hold_correlation_==0)++hold_correlation_;
            }
            if(!ragdoll&&hold_unknown_count_==hold_unknown_tasks_.size()){target_error_="Unresolved NPC task budget reached";return SandboxThrowPreparation::Refused;}
            const auto prepared=ped_hold_preparation_.prepare({subject.entity,subject.model,subject.process},now,hold_correlation_);
            target_error_=prepared.message;
            if(prepared.state==PhysicsPreparationState::Pending)return SandboxThrowPreparation::Pending;
            if(prepared.state==PhysicsPreparationState::Unknown){hold_unknown_tasks_[hold_unknown_count_++]={subject.entity,subject.model,subject.process};return SandboxThrowPreparation::Unknown;}
            if(prepared.state!=PhysicsPreparationState::Ready)return SandboxThrowPreparation::Refused;
            hold_ped_ready_=true;
        }
        if(!(port_.call("DOES_ENTITY_HAVE_PHYSICS",{subject.entity.lo,subject.entity.hi})[0]&255)){
            target_error_="Target has no existing physics body for dynamic holding";return SandboxThrowPreparation::Refused;
        }
        if(!hold_wake_sent_){
            hold_wake_sent_=true; // uncertain wake must not become another wake
            try{port_.call("ACTIVATE_PHYSICS",{subject.entity.lo,subject.entity.hi});}
            catch(...){hold_wake_unknown_=true;return SandboxThrowPreparation::Unknown;}
        }
        return subject_ready(subject)?SandboxThrowPreparation::Ready:SandboxThrowPreparation::Refused;
    }
    SandboxSubmission servo_velocity(const SandboxSubject& subject,Vec3 value)override {
        const double square=double(value.x)*value.x+double(value.y)*value.y+double(value.z)*value.z;
        if(!dynamic_hold()||!same_lease(subject)||!hold_wake_sent_||hold_wake_unknown_||!std::isfinite(square)||square>900.01||
            !subject_ready(subject)||!eligible(subject,false)||!has({"SET_ENTITY_VELOCITY"}))return SandboxSubmission::NotSubmitted;
        const auto actual=inspect(subject.entity);if(!actual||actual->frozen||actual->collision_disabled)return SandboxSubmission::NotSubmitted;
        if((port_.call("IS_ENTITY_A_PED",{subject.entity.lo,subject.entity.hi})[0]&255)&&
           (!profile().ped_physics_preparation||!hold_ped_ready_||!(port_.call("IS_PED_RAGDOLL",{subject.entity.lo,subject.entity.hi})[0]&255)))return SandboxSubmission::NotSubmitted;
        // Every owning tick supplies a NEW intended controller sample. This is
        // separate from once-only impulse/throw transactions, never a retry.
        try{port_.call("SET_ENTITY_VELOCITY",{subject.entity.lo,subject.entity.hi,xy_slot(value),fslot(value.z)});return SandboxSubmission::Submitted;}
        catch(...){return SandboxSubmission::Unknown;}
    }
    SandboxThrowPreparation prepare_throw(const SandboxSubject& subject,std::uint64_t now)override {
        if(!same_lease(subject)||!subject_ready(subject)||!eligible(subject,false)){target_error_="Held target identity or eligibility changed before throw preparation";return SandboxThrowPreparation::Refused;}
        const auto actual=inspect(subject.entity);
        if(!actual||actual->frozen||actual->collision_disabled){target_error_="Captured freeze and collision must be restored before throw preparation";return SandboxThrowPreparation::Refused;}
        if(!profile().world_targets||!has({"IS_ENTITY_A_PED"})){target_error_="Exact local target kind and player-predicate proof is unavailable";return SandboxThrowPreparation::Refused;}
        if(!(port_.call("IS_ENTITY_A_PED",{subject.entity.lo,subject.entity.hi})[0]&255))return SandboxThrowPreparation::Ready;
        const auto result=ped_throw_preparation_.prepare({subject.entity,subject.model,subject.process},now,impulse_correlation_);
        target_error_=result.message;
        switch(result.state){
        case PhysicsPreparationState::Ready:return SandboxThrowPreparation::Ready;
        case PhysicsPreparationState::Pending:return SandboxThrowPreparation::Pending;
        case PhysicsPreparationState::Refused:return SandboxThrowPreparation::Refused;
        case PhysicsPreparationState::Unknown:return SandboxThrowPreparation::Unknown;
        }
        return SandboxThrowPreparation::Unknown;
    }
    void configure_power_contact(std::function<void(const SandboxSubject&)> callback){power_contact_=std::move(callback);}
    void power_contact(const SandboxSubject& subject)override {if(power_contact_)power_contact_(subject);}
    SandboxSubmission submit_velocity(const SandboxSubject& subject,Vec3 value)override {
        return submit_velocity_checked(subject,value);
    }
    std::string blast_blocked()const {
        const auto q=profile();if(!base_ready()||!q.rendered_view||!q.world_targets||!q.physics_targets||!q.physics_impulse||!q.collision)return "Force blast physics and rendered-view contracts are not qualified";
        if(manipulation_||freeze_owner_)return "Finish the current held-target or sandbox cleanup before using force blast";
        if(!has({"NETWORK_GET_ENTITY_IS_NETWORKED","GET_ENTITY_COLLISION_DISABLED","ACTIVATE_PHYSICS","APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS","DOES_ENTITY_HAVE_PHYSICS"}))return "Force blast native contracts are unavailable";
        return impulse_.blocker();
    }
    bool blast_permitted(const SandboxSubject& subject){
        if(const auto why=blast_blocked();!why.empty()){target_error_=why;return false;}
        if(!subject_ready(subject)||subject.frozen||subject.collision_disabled){target_error_="Target identity or captured physics state is unavailable";return false;}
        const auto actual=inspect(subject.entity);if(!actual||actual->frozen||actual->collision_disabled)return false;
        return eligible(*actual,true);
    }
    PhysicsPreparationResult prepare_blast(const SandboxSubject& subject,std::uint64_t now,std::uint64_t correlation){
        if(!blast_permitted(subject))return {PhysicsPreparationState::Refused,target_error_};
        if(!has({"IS_ENTITY_A_PED"}))return {PhysicsPreparationState::Refused,"Exact target kind binding is unavailable"};
        if(!(port_.call("IS_ENTITY_A_PED",{subject.entity.lo,subject.entity.hi})[0]&255))return {PhysicsPreparationState::Ready,"Non-ped requires no NPC task"};
        const auto result=ped_preparation_.prepare({subject.entity,subject.model,subject.process},now,correlation);
        target_error_=result.message;return result;
    }
    SandboxSubmission submit_blast_velocity(const SandboxSubject& subject,Vec3 value){
        try{if(!blast_permitted(subject)||!acquire_target(subject))return SandboxSubmission::NotSubmitted;}
        catch(...){return SandboxSubmission::NotSubmitted;}
        struct Release {NativeSandboxPort& owner;const SandboxSubject& subject;~Release(){owner.release_manipulation(subject);}}release{*this,subject};
        return submit_velocity_checked(subject,value);
    }
    SandboxSubmission submit_slam_velocity(const SandboxSubject& subject,Vec3 value){
        try{if(!blast_permitted(subject)||!acquire_target(subject))return SandboxSubmission::NotSubmitted;}
        catch(...){return SandboxSubmission::NotSubmitted;}
        struct Release {NativeSandboxPort& owner;const SandboxSubject& subject;~Release(){owner.release_manipulation(subject);}}release{*this,subject};
        const auto fresh=inspect(subject.entity);
        if(!fresh||fresh->model!=subject.model||fresh->process!=subject.process)return SandboxSubmission::NotSubmitted;
        // Only an independently inspected vehicle's vertical DOWNWARD slam
        // gets the stronger bound. Ordinary throws/blasts and NPCs retain50.
        const bool vehicle_slam=subject.vehicle&&fresh->vehicle&&value.x==0&&value.y==0&&value.z<0;
        return submit_velocity_checked(subject,value,vehicle_slam?100.f:50.f);
    }
    bool gameplay_rendering()override{return camera_ready()&&has({"IS_GAMEPLAY_CAM_RENDERING"})&&(port_.call("IS_GAMEPLAY_CAM_RENDERING",{})[0]&255)!=0;}
    std::int32_t create_camera()override {
        if(!camera_ready()||!owner_tick()||!has({"CREATE_CAMERA"}))return 0;
        return static_cast<std::int32_t>(port_.call("CREATE_CAMERA",{0x019286a9,1})[0]);
    }
    bool camera_exists(std::int32_t cam)override{return camera_ready()&&cam>0&&has({"DOES_CAM_EXIST"})&&(port_.call("DOES_CAM_EXIST",{static_cast<std::uint32_t>(cam)})[0]&255)!=0;}
    bool camera_rendering(std::int32_t cam)override{return camera_exists(cam)&&has({"IS_CAM_RENDERING"})&&(port_.call("IS_CAM_RENDERING",{static_cast<std::uint32_t>(cam)})[0]&255)!=0;}
    std::optional<SandboxView> camera_view(std::int32_t cam)override {
        if(!camera_exists(cam)||!has({"GET_CAM_COORD","GET_CAM_ROT","GET_CAM_FOV"}))return {};
        const auto key=static_cast<std::uint32_t>(cam);
        return SandboxView{slot_value<Vec3>(port_.call("GET_CAM_COORD",{key})),sandbox_rotation_degrees(slot_value<Vec3>(port_.call("GET_CAM_ROT",{key,2}))),float_value(port_.call("GET_CAM_FOV",{key})[0])};
    }
    bool camera_place(std::int32_t cam,const SandboxView& view)override {
        if(!camera_exists(cam)||!sandbox_position(view.position)||!sandbox_finite(view.rotation)||!std::isfinite(view.fov)||
            view.fov<15||view.fov>110||!has({"SET_CAM_COORD","SET_CAM_ROT","SET_CAM_FOV"}))return false;
        const auto key=static_cast<std::uint32_t>(cam);
        port_.call("SET_CAM_COORD",{key,xy_slot(view.position),fslot(view.position.z),0});
        const auto rotation=sandbox_rotation_radians(view.rotation);
        port_.call("SET_CAM_ROT",{key,xy_slot(rotation),fslot(rotation.z),2,0});
        port_.call("SET_CAM_FOV",{key,fslot(view.fov)});return true;
    }
    bool camera_render(std::int32_t cam,bool enabled)override {
        if(!camera_exists(cam)||!has({"SET_CAM_ACTIVE","RENDER_SCRIPT_CAMS"}))return false;
        port_.call("SET_CAM_ACTIVE",{static_cast<std::uint32_t>(cam),enabled?1u:0u});
        port_.call("RENDER_SCRIPT_CAMS",{enabled?1u:0u,0,0,1,0,0});return true;
    }
    bool camera_destroy(std::int32_t cam)override {
        if(!camera_exists(cam)||!owner_tick()||!has({"DESTROY_CAM"}))return false;
        port_.call("DESTROY_CAM",{static_cast<std::uint32_t>(cam),0});return true;
    }
private:
    SandboxSubmission submit_velocity_checked(const SandboxSubject& subject,Vec3 value,float component_limit=50.f){
        impulse_result_={};
        try{
            if(!subject_ready(subject)||!profile().physics_impulse||!profile().physics_targets||!same_lease(subject)||!eligible(subject,false)||!sandbox_finite(value)||
                !std::isfinite(component_limit)||component_limit<0||component_limit>100||std::abs(value.x)>component_limit||std::abs(value.y)>component_limit||std::abs(value.z)>component_limit){impulse_result_.message="Held target or impulse preflight is unavailable";return SandboxSubmission::NotSubmitted;}
        }catch(...){impulse_result_.message="Impulse preflight observation failed before physics dispatch";return SandboxSubmission::NotSubmitted;}
        try{impulse_result_=impulse_.submit({subject.entity,subject.model,subject.process},value,impulse_correlation_);}
        catch(...){impulse_result_.submission=PhysicsImpulseSubmission::Unknown;impulse_result_.message="Impulse adapter outcome uncertain; no retry";}
        target_error_=impulse_result_.message;
        return impulse_result_.submission==PhysicsImpulseSubmission::Submitted?SandboxSubmission::Submitted:
            impulse_result_.submission==PhysicsImpulseSubmission::Unknown?SandboxSubmission::Unknown:SandboxSubmission::NotSubmitted;
    }
    std::function<void(const SandboxSubject&)> power_contact_;NativePort& port_;const HostApi* api_;Profile profile_;Owned owned_;OwnerLookup owner_lookup_;
    ReticleCueCache cue_cache_;ReticleSurface surface_{};
    std::uint64_t preview_due_{},proof_generation_{};std::uint32_t preview_state_{};std::optional<SandboxSubject> proof_subject_;CameraTargetProbe probe_;
    CameraTargetProbe power_ray_{port_,true,false,true};
    std::optional<CameraProbeFrame> power_frame_;
    NativePhysicsImpulsePort impulse_;NativePedPhysicsPreparationPort ped_preparation_,ped_throw_preparation_,ped_hold_preparation_;NativePedDetachPreparationPort ped_detach_;NativePropActivationPort prop_activation_;PhysicsImpulseResult impulse_result_{};std::uint64_t impulse_correlation_{},hold_correlation_{};bool hold_ped_ready_{},hold_wake_sent_{},hold_wake_unknown_{};
    std::array<PhysicsImpulseSubject,128> hold_unknown_tasks_{};std::size_t hold_unknown_count_{};
    static std::uint64_t clock(){return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
    std::optional<SandboxSubject> manipulation_;
    struct FreezeOwner {SandboxSubject subject;std::uint32_t uid{},program{};bool release_sent{},collision_acquired{},collision_release_sent{};};
    std::optional<FreezeOwner> freeze_owner_;
    void request_cleanup_owner(){if(profile().owner_tick&&host_owner_tick_available(api_))api_->script_owner_tick();}
    bool same_freeze_subject(const SandboxSubject& s)const {
        return freeze_owner_&&s.process==freeze_owner_->subject.process&&s.model==freeze_owner_->subject.model&&sandbox_same(s.entity,freeze_owner_->subject.entity);
    }
    std::string target_error_;
    StoryProtection story_protection_;
    bool same_lease(const SandboxSubject& value)const {
        return manipulation_&&value.process==manipulation_->process&&value.model==manipulation_->model&&sandbox_same(value.entity,manipulation_->entity);
    }
    bool local_or_owned(Entity value){
        const auto q=profile();
        if(q.world_targets&&has({"NETWORK_GET_ENTITY_IS_NETWORKED"}))
            return !(port_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{value.lo,value.hi})[0]&255);
        return owned_&&owned_(value);
    }
    bool eligible(const SandboxSubject& subject,bool acquiring,bool allow_detach=false){
        const auto e=subject.entity;const auto q=profile();
        if(!q.physics_targets||!has({"IS_ENTITY_STATIC","IS_ENTITY_ATTACHED","IS_ENTITY_WAITING_FOR_WORLD_COLLISION"})){
            target_error_="Dynamic-physics eligibility is not qualified for this process";return false;
        }
        const bool attached=(port_.call("IS_ENTITY_ATTACHED",{e.lo,e.hi})[0]&255)!=0;
        if(port_.call("IS_ENTITY_WAITING_FOR_WORLD_COLLISION",{e.lo,e.hi})[0]&255){target_error_="Target collision is still streaming; try again when it is ready";return false;}
        const auto player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(sandbox_same(e,player)){target_error_="The player cannot be a telekinesis target";return false;}
        const auto actor=inspect(player);
        if(!actor||actor->process!=subject.process||sandbox_distance(actor->position,subject.position)>CameraTargetProbe::range()*CameraTargetProbe::range()){target_error_="Target is outside the supported world-coordinate envelope";return false;}
        if(!has({"IS_ENTITY_AN_OBJECT","IS_ENTITY_A_VEHICLE","IS_ENTITY_A_PED","GET_VEHICLE_PED_IS_USING"}))return false;
        const bool vehicle=(port_.call("IS_ENTITY_A_VEHICLE",{e.lo,e.hi})[0]&255)!=0;
        const bool ped=(port_.call("IS_ENTITY_A_PED",{e.lo,e.hi})[0]&255)!=0;
        const bool object=(port_.call("IS_ENTITY_AN_OBJECT",{e.lo,e.hi})[0]&255)!=0;
        if(!vehicle&&!ped&&!object){target_error_="The aimed entity is not a supported ped, vehicle or object";return false;}
        if((ped||vehicle)&&story_protection_){
            try{const auto reason=story_protection_(subject);if(!reason.empty()){target_error_=reason;return false;}}
            catch(...){target_error_="Story-character protection failed; no force applied";return false;}
        }
        // IS_ENTITY_STATIC reads the current physics component state; it is
        // not a ped/vehicle/world-geometry type test. Kinematic actors can
        // legitimately return true, and our own freeze can alter that state.
        // Restrict static props at acquisition, without self-invalidating a
        // captured lease when its owner deliberately freezes the entity.
        if(acquiring&&object&&!ped&&!vehicle&&(port_.call("IS_ENTITY_STATIC",{e.lo,e.hi})[0]&255)&&!(allow_detach&&can_prepare_prop(subject))){
            target_error_="Static scenery cannot be manipulated";return false;
        }
        const auto occupied=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{player.lo,player.hi,0}));
        if(vehicle&&sandbox_same(e,occupied)){target_error_="Exit your vehicle before manipulating it";return false;}
        if(attached&&!q.world_targets){target_error_="Attached objects require a separate verified operation";return false;}
        if(!q.world_targets){
            if(!owned_||!owned_(e)||(!vehicle&&!(port_.call("IS_ENTITY_AN_OBJECT",{e.lo,e.hi})[0]&255))){target_error_="Ordinary world targets require fresh local-target qualification";return false;}
            return true;
        }
        if(!has({"IS_ENTITY_A_PED","IS_PED_A_PLAYER","NETWORK_GET_ENTITY_IS_NETWORKED"}))return false;
        if(!local_or_owned(e)){target_error_="Networked entities cannot be manipulated";return false;}
        // Local script ownership describes lifetime, not physical eligibility.
        // Manipulation never adopts, clears, deletes or transfers that ownership.
        if(ped){
            if(port_.call("IS_PED_A_PLAYER",{e.lo,e.hi})[0]&255){target_error_="Player characters cannot be telekinesis targets";return false;}
            if(slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{e.lo,e.hi,0}))){target_error_="Vehicle occupants need a separate verified leave-vehicle operation; generic detach is not used";return false;}
        }else if(!vehicle&&!(port_.call("IS_ENTITY_AN_OBJECT",{e.lo,e.hi})[0]&255))return false;
        if(attached&&(!allow_detach||!ped||vehicle||!q.world_targets||!q.ped_detach||!has({"DETACH_ENTITY"}))){target_error_="Attached NPC pickup needs qualified detachment; attached props/vehicles are unsupported";return false;}
        return true;
    }
    bool can_prepare_prop(const SandboxSubject& subject)const {
        const auto q=profile();
        if(!q.prop_activation||!q.world_targets||!q.physics_targets||!q.collision||!base_ready()||subject.frozen||!subject.entity||subject.process!=q.process_token||
           !has({"IS_ENTITY_AN_OBJECT","IS_ENTITY_A_PED","IS_ENTITY_A_VEHICLE","DOES_ENTITY_HAVE_PHYSICS"}))return false;
        return (port_.call("IS_ENTITY_AN_OBJECT",{subject.entity.lo,subject.entity.hi})[0]&255)&&
            !(port_.call("IS_ENTITY_A_PED",{subject.entity.lo,subject.entity.hi})[0]&255)&&
            !(port_.call("IS_ENTITY_A_VEHICLE",{subject.entity.lo,subject.entity.hi})[0]&255)&&
            (port_.call("DOES_ENTITY_HAVE_PHYSICS",{subject.entity.lo,subject.entity.hi})[0]&255);
    }
    SandboxQualification profile()const{return profile_?profile_():SandboxQualification{};}
    bool base_ready()const {const auto q=profile();return q.process_token&&q.entity_reads&&q.pose&&api_&&api_->major==1&&api_->size>=kBaseHostApiSize&&api_->is_blocked&&!api_->is_blocked();}
    bool camera_ready()const {const auto q=profile();return base_ready()&&q.camera&&q.owner_tick&&host_owner_tick_available(api_);}
    bool has(std::initializer_list<const char*> names)const{for(auto name:names)if(!port_.available(name))return false;return true;}
    bool subject_ready(const SandboxSubject& expected,bool restoring=false){
        const auto now=inspect(expected.entity);
        // A later network state or lost acquisition capability cannot
        // strand our exact captured freeze/collision owner. Cleanup still needs
        // the current process, full Entity and model identity and scoped UID.
        if(!restoring&&same_lease(expected)&&!local_or_owned(expected.entity))return false;
        return now&&now->process==expected.process&&now->model==expected.model&&sandbox_same(now->entity,expected.entity);
    }
};
}
