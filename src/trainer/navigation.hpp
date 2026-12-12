// Original nonblocking waypoint travel with qualified collision/freeze natives.
#pragma once
#include "host_abi.hpp"
#include "script_owner_lookup.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <utility>
namespace mandy {
class WaypointTravel {
public:
    explicit WaypointTravel(NativePort& port):port_(port){}
    void configure(std::function<bool()> qualified){if(!active_)qualified_=std::move(qualified);}
    // Opt-in only for the reviewed host contract: a queued coordinate move
    // cannot execute after 3000ms. This is not a generic Deferred guarantee.
    void configure_bounded_deferred_moves(std::function<bool()> qualified,std::function<std::uint64_t()> monotonic_clock){
        if(active_)return;bounded_deferred_qualified_=std::move(qualified);deferred_clock_=std::move(monotonic_clock);
    }
    void configure_owner_context(std::function<bool(std::uint32_t)> enter,std::function<void()> leave,std::function<bool()> qualified,std::function<std::optional<std::uint32_t>(std::uint32_t)> lookup={},std::function<void()> request_owner_tick={}){
        if(active_)return;request_owner_tick_=std::move(request_owner_tick);owner_lookup_=std::move(lookup);owner_enter_=std::move(enter);owner_leave_=std::move(leave);owner_qualified_=std::move(qualified);owner_required_=true;
    }
    std::uint32_t freeze_owner_uid()const{return freeze_owner_uid_;}
    std::uint32_t freeze_owner_program()const{return freeze_owner_program_;}
    bool start(std::uint64_t now){
        clock_=now;
        if(active_){message_=freeze_owned_?"Previous travel still owns a freeze; use Teleport / Unfreeze player before travelling again":"Waypoint travel is already running";return false;}
        verified_=false;
        if(!qualified_||!qualified_()){message_="Waypoint/collision native profile is not qualified";return false;}
        for(const auto* name:required)if(!port_.available(name)){message_=std::string("Missing native: ")+name;return false;}
        if(!(port_.call("IS_WAYPOINT_ACTIVE",{})[0]&0xff)){message_="Place a waypoint on the map first";return false;}
        return startAt(slot_value<Vec3>(port_.call("_GET_WAYPOINT_COORDS",{})),now,true);
    }
    bool startAt(Vec3 destination,std::uint64_t now,bool ground=false){
        clock_=now;
        if(active_){message_=freeze_owned_?"Previous travel still owns a freeze; use Teleport / Unfreeze player to recover before travelling again":"Travel is already running";return false;}
        verified_=false;
        if(!qualified_||!qualified_()){message_="Travel/collision native profile is not qualified";return false;}
        if(!port_.checked_calls_available()){message_="Teleport requires a compatible host with checked native-call status; player is untouched";return false;}
        for(const auto* name:required)if(!port_.available(name)){message_=std::string("Missing native: ")+name;return false;}
        lower_search_=false;target_=destination;ped_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!ped_||!valid(target_)){message_="Player or waypoint is unavailable";return false;}
        model_=port_.call("GET_ENTITY_MODEL",{ped_.lo,ped_.hi})[0];origin_=position();
        if(!model_||!subject_exists()||!valid(origin_)){message_="Current player position/model is unavailable";return false;}
        if(frozen()){message_="Player is frozen by the game or an interaction; exit it before travelling";return false;}
        active_=true;verified_=false;recovery_confirmed_=owned_recovery_timed_out_=false;pending_message_.clear();pending_verified_=false;relocation_submitted_=moved_=freeze_owned_=thaw_requested_=cancel_requested_=false;stable_=0;owner_prepared_=false;owner_ground_=ground;stage_=owner_required_?Stage::OwnerPreparing:ground?Stage::Ground:Stage::Preparing;deadline_=now+15000;poll_at_=now;
        release_attempts_=automatic_releases_=0;release_retry_at_=release_ack_deadline_=0;deferred_observable_=false;deferred_until_=0;advance_seen_=false;
        if(!owner_required_)focus(target_);message_=owner_required_?"Waiting for a valid owning script callback; player is untouched":ground?"Loading waypoint ground and collision":"Preparing exact XYZ travel and collision; requested Z is preserved";return true;
    }
    // Point queries find candidate floors, not doors or a guaranteed interior.
    // Reuse the qualified travel/freezing/settling/cleanup owner once found.
    bool startBelowRoof(Vec3 roof,std::uint64_t now,bool inside){
        if(!startAt(roof,now,true))return false;
        lower_search_=true;inside_search_=inside;roof_=roof;probe_index_=probe_tries_=ground_samples_=0;
        deadline_=now+30000;next_lower_probe();
        message_=inside?"Looking for a floor below the saved roof; interior availability is unverified":"Looking for nearby lower ground; doors and entrances are not inferred";
        return true;
    }
    // Explicit user recovery only: release the current actor's physical freeze.
    // This does not clear tasks, change player control, move, or set streaming focus.
    bool unfreeze(std::uint64_t now){
        clock_=now;
        if(active_&&stage_==Stage::MoveUncertain&&deferred_observable_)try{
            if(std::max(now,deferred_clock_())<deferred_until_){message_="Queued teleport is still finishing; wait for its bounded expiry before unfreezing";return false;}
        }catch(...){message_="Queued teleport clock is unavailable; release remains deferred";return false;}
        if(stage_==Stage::OwnedRecovery&&active_&&now>=deadline_)owned_recovery_timed_out_=true;
        const bool owned_cleanup=owned_cleanup_recoverable();
        if(active_&&!owned_cleanup){message_="Release/travel is still pending; wait for its acknowledgement before retrying Unfreeze player";return false;}
        if(owned_cleanup&&thaw_requested_&&now<release_ack_deadline_){message_="Freeze release is still awaiting acknowledgement; retry becomes available after five seconds";return false;}
        verified_=false;
        if(!qualified_||!qualified_()){message_="Freeze recovery native profile is not qualified";return false;}
        for(const auto* name:recovery_required)if(!port_.available(name)){message_=std::string("Missing native: ")+name;return false;}
        if(owned_cleanup){
            // Do not overwrite ped_, model_, freeze ownership or focus. The
            // old actor must still be the exact current qualified subject.
            const auto current=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(current.lo!=ped_.lo||current.hi!=ped_.hi||!subject_exists()){
                message_="Owned cleanup recovery refused: current player/model differs or owned subject is unavailable";return false;
            }
            const auto confirmed=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(confirmed.lo!=ped_.lo||confirmed.hi!=ped_.hi||!subject_exists()){
                message_="Owned cleanup recovery refused: player/model changed before release";return false;
            }
            const bool release_needed=frozen();
            const auto at_release=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(at_release.lo!=ped_.lo||at_release.hi!=ped_.hi||!subject_exists()){
                message_="Owned cleanup recovery refused: player/model changed during freeze readback";return false;
            }
            stage_=Stage::OwnedRecovery;stable_=0;false_since_=0;deadline_=now+5000;poll_at_=now+100;
            cancel_requested_=false;pending_verified_=false;recovery_confirmed_=owned_recovery_timed_out_=false;
            // A late acknowledgement starts the stable-observation window
            // without resending an already effective release.
            if(release_needed)request_release(now,false);
            message_="Explicit owned-cleanup release requested once; ownership retained until stable physical acknowledgement";return true;
        }
        ped_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!ped_){message_="Current player is unavailable";return false;}
        model_=port_.call("GET_ENTITY_MODEL",{ped_.lo,ped_.hi})[0];
        if(!model_||!subject_exists()){message_="Current player model/reference is unavailable";return false;}
        const auto confirmed=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(confirmed.lo!=ped_.lo||confirmed.hi!=ped_.hi||!subject_exists()){message_="Player/model changed before freeze release; no release sent";return false;}
        active_=true;verified_=false;recovery_confirmed_=owned_recovery_timed_out_=false;pending_message_.clear();pending_verified_=false;relocation_submitted_=moved_=freeze_owned_=thaw_requested_=focus_owned_=cancel_requested_=false;
        release_attempts_=automatic_releases_=0;release_retry_at_=release_ack_deadline_=0;
        stage_=Stage::Recovery;stable_=0;false_since_=0;deadline_=now+5000;poll_at_=now+100;
        request_release(now,false);
        message_="Explicit freeze release requested; waiting for stable physical acknowledgement";return true;
    }
    void advance(std::uint64_t now){
        clock_=now;
        const bool observing=stage_==Stage::Collision||stage_==Stage::Settling;
        if(!active_||(now<poll_at_&&!cancel_requested_)||(observing&&advance_seen_&&now<=advance_at_&&!cancel_requested_))return;
        if(observing){advance_seen_=true;advance_at_=now;}poll_at_=now;
        if(stage_==Stage::MoveUncertain){reconcile_deferred_move(now);return;}
        if(!qualified_||!qualified_()){if(stage_==Stage::OwnedRecovery){stable_=0;false_since_=0;}message_="Waypoint profile unavailable; mutation and cleanup deferred";return;}
        if(stage_==Stage::OwnedRecovery){advance_owned_recovery(now);return;}
        if(stage_==Stage::Cleanup){
            if(thaw())complete(pending_verified_,pending_message_);
            else {
                owned_recovery_timed_out_=thaw_requested_&&automatic_releases_>=max_automatic_releases&&now>=release_ack_deadline_;
                message_=owned_recovery_timed_out_?"Player release timed out; choose Teleport / Unfreeze player to retry. Destination remains unverified":
                    "Travel cleanup pending; bounded freeze release is awaiting acknowledgement";
            }return;
        }
        if(cancel_requested_){finish(false,"Waypoint travel cancelled");return;}
        const auto player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(player.lo!=ped_.lo||player.hi!=ped_.hi||!subject_exists()){finish(false,"Player changed; waypoint travel stopped");return;}
        if(now>=deadline_){finish(false,stage_==Stage::Recovery?"Explicit freeze release was not confirmed; no repeated release was sent":stage_==Stage::Releasing?"Player freeze release was not acknowledged":moved_?"Destination collision/arrival timed out":"Ground or player-freeze preparation timed out; player was not moved");return;}
        if(stage_==Stage::Recovery){
            poll_at_=now+250;
            if(frozen()){stable_=0;false_since_=0;message_="Explicit release pending; player is still frozen";return;}
            if(!stable_)false_since_=now;
            ++stable_;
            if(stable_>=3&&now-false_since_>=500)finish(true,"Player physical freeze release confirmed");
            return;
        }
        if(stage_==Stage::OwnerPreparing){
            // Poll on every eligible callback: delaying by wall-clock time can
            // miss the one extra owner tick requested from the script host.
            poll_at_=now;
            if(!prepare_owner_context()){
                if(request_owner_tick_)request_owner_tick_();
                message_="Waiting for a valid owning script callback; player is untouched";return;
            }
            focus(target_);stage_=owner_ground_?Stage::Ground:Stage::Preparing;
            message_="Owning script confirmed; preparing destination collision";return;
        }
        if(stage_==Stage::Ground){
            if(lower_search_){advance_lower_ground(now);return;}
            collision();const Vec3 probe{target_.x,target_.y,2000.f};float ground=std::numeric_limits<float>::quiet_NaN();alignas(16) std::array<float,4> normal{};
            const bool found=(port_.call("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD",{xy_slot(probe),fslot(probe.z),reinterpret_cast<std::uintptr_t>(&ground),reinterpret_cast<std::uintptr_t>(normal.data())})[0]&0xff)!=0;
            if(!found||!std::isfinite(ground)||ground< -1000.f||ground>2000.f||!std::isfinite(normal[2])||normal[2]<.6f)return;
            target_.z=ground+1.f;focus(target_);collision();
            freeze_or_relocate(now);return;
        }
        if(stage_==Stage::Preparing){collision();freeze_or_relocate(now);return;}
        if(stage_==Stage::Freezing){if(frozen())relocate(now);return;}
        collision();
        if(!matches(position())){finish(false,moved_?"Player left the requested waypoint; no repeated teleport":"Teleport destination was not observed; no repeated teleport");return;}
        moved_=true;
        const bool resident=(port_.call("HAS_COLLISION_LOADED_AROUND_ENTITY",{ped_.lo,ped_.hi})[0]&0xff)!=0;
        if(stage_==Stage::Collision){
            if(!resident){stable_=0;return;}if(++stable_<2)return;
            stage_=Stage::Releasing;stable_=0;deadline_=now+5000;message_="Collision is resident; waiting for owned freeze release acknowledgement";
            if(thaw()){stage_=Stage::Settling;message_="Collision is resident; checking arrival after confirmed release";}return;
        }
        if(!resident){finish(false,"Destination collision became unavailable after release");return;}
        if(stage_==Stage::Releasing){if(thaw()){stage_=Stage::Settling;stable_=0;deadline_=now+5000;message_="Owned freeze release confirmed; checking settled arrival";}return;}
        if(frozen()){finish(false,"Player was frozen again by the game; arrival was not confirmed");return;}
        if(++stable_>=3)finish(true,lower_search_?"Lower-floor arrival and release confirmed; an entrance or interior is not yet verified":"Arrived at target; collision and settled position confirmed");
    }
    void cancel(){if(active_&&(stage_==Stage::OwnedRecovery||stage_==Stage::MoveUncertain)){message_="Uncertain travel retains freeze/focus ownership; use explicit Unfreeze player recovery; no relocation or release repeated";return;}if(active_){cancel_requested_=true;if(qualified_&&qualified_())finish(false,"Waypoint travel cancelled");else message_="Cancel requested; waiting for qualified cleanup";}}
    bool active()const{return active_;}bool verified()const{return verified_;}
    // A later user intent may be queued externally, but never executes until
    // this transaction has confirmed thaw, arrival and released its focus.
    bool normal_chainable()const{return active_&&!lower_search_&&!cancel_requested_&&stage_!=Stage::MoveUncertain&&stage_!=Stage::Cleanup&&stage_!=Stage::Recovery&&stage_!=Stage::OwnedRecovery;}
    bool owned_cleanup_recoverable()const{return active_&&freeze_owned_&&(stage_==Stage::Cleanup||stage_==Stage::MoveUncertain||(stage_==Stage::OwnedRecovery&&owned_recovery_timed_out_));}
    unsigned release_attempts()const{return release_attempts_;}
    bool release_retry_ready()const{return owned_cleanup_recoverable()&&clock_>=release_ack_deadline_;}
    bool recovery_confirmed()const{return recovery_confirmed_;}bool recovery_timed_out()const{return owned_recovery_timed_out_;}
    bool freeze_owned()const{return freeze_owned_;}bool focus_owned()const{return focus_owned_;}bool moved()const{return moved_;}bool move_submitted()const{return relocation_submitted_;}
    const std::string& pending_reason()const{return pending_message_;}
    const char* phase()const{
        if(!active_)return "idle";
        switch(stage_){case Stage::OwnerPreparing:return "preparing";case Stage::Ground:return "ground";case Stage::Preparing:return "preparing";case Stage::Freezing:return "freezing";
            case Stage::Collision:return "collision";case Stage::Releasing:return "releasing";case Stage::Settling:return "settling";
            case Stage::Cleanup:return owned_recovery_timed_out_?"cleanup-release-timeout":"cleanup";case Stage::Recovery:return "explicit-recovery";
            case Stage::OwnedRecovery:return owned_recovery_timed_out_?"owned-cleanup-recovery-timeout":"owned-cleanup-recovery";
            case Stage::MoveUncertain:return "relocation-uncertain";}
        return "unknown";
    }
    Vec3 origin()const{return origin_;}Vec3 target()const{return target_;}
    Entity subject()const{return ped_;}std::uint64_t subject_model()const{return model_;}
    const std::string& message()const{return message_;}
    inline static constexpr std::array required{"IS_WAYPOINT_ACTIVE","_GET_WAYPOINT_COORDS","PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","SET_ENTITY_COORDS","SET_FOCUS_POS_AND_VEL","CLEAR_FOCUS","REQUEST_COLLISION_AT_COORD","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD","FREEZE_ENTITY_POSITION","_IS_ENTITY_FROZEN","HAS_COLLISION_LOADED_AROUND_ENTITY"};
private:
    inline static constexpr std::array recovery_required{"PLAYER_PED_ID","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","FREEZE_ENTITY_POSITION","_IS_ENTITY_FROZEN"};
    enum class Stage{OwnerPreparing,Ground,Preparing,Freezing,Collision,Releasing,Settling,Cleanup,Recovery,OwnedRecovery,MoveUncertain};
    NativePort& port_;std::function<bool()> qualified_;Entity ped_{};Vec3 origin_{},target_{};std::uint64_t model_{},poll_at_{},deadline_{},false_since_{};unsigned stable_{};
    std::function<bool(std::uint32_t)> owner_enter_;std::function<bool()> owner_qualified_;std::function<void()> owner_leave_;std::function<std::optional<std::uint32_t>(std::uint32_t)> owner_lookup_;std::function<void()> request_owner_tick_;bool owner_required_{},owner_prepared_{},owner_ground_{};std::uint32_t freeze_owner_uid_{},freeze_owner_program_{};
    Stage stage_{Stage::Ground};bool active_{},verified_{},focus_owned_{},relocation_submitted_{},moved_{},freeze_owned_{},thaw_requested_{},cancel_requested_{},pending_verified_{},recovery_confirmed_{},owned_recovery_timed_out_{};std::string pending_message_{};std::string message_{"No waypoint travel requested"};
    inline static constexpr unsigned max_automatic_releases=3;
    std::uint64_t clock_{},release_retry_at_{},release_ack_deadline_{},advance_at_{};unsigned release_attempts_{},automatic_releases_{};bool advance_seen_{};
    std::function<bool()> bounded_deferred_qualified_;std::function<std::uint64_t()> deferred_clock_;bool deferred_observable_{};std::uint64_t deferred_until_{};
    bool lower_search_{},inside_search_{};Vec3 roof_{};unsigned probe_index_{},probe_tries_{},ground_samples_{};float last_ground_{};
    void next_lower_probe(){
        static constexpr std::array<std::array<float,2>,8> directions{{{1,0},{.707107f,.707107f},{0,1},{-.707107f,.707107f},{-1,0},{-.707107f,-.707107f},{0,-1},{.707107f,-.707107f}}};
        target_=roof_;
        if(inside_search_){if(probe_index_){const auto d=directions[(probe_index_-1)*2];target_.x+=d[0]*2.f;target_.y+=d[1]*2.f;}}
        else {static constexpr std::array<float,4> radii{16,32,48,72};const auto d=directions[probe_index_%8];target_.x+=d[0]*radii[probe_index_/8];target_.y+=d[1]*radii[probe_index_/8];}
        target_.z=roof_.z-2.f;probe_tries_=ground_samples_=0;if(stage_!=Stage::OwnerPreparing)focus(target_);
    }
    void advance_lower_ground(std::uint64_t now){
        collision();float ground=std::numeric_limits<float>::quiet_NaN();alignas(16) std::array<float,4> normal{};
        const float ceiling=inside_search_?roof_.z-2.f:2000.f;
        const bool found=(port_.call("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD",{xy_slot(target_),fslot(ceiling),reinterpret_cast<std::uintptr_t>(&ground),reinterpret_cast<std::uintptr_t>(normal.data())})[0]&0xff)!=0;
        const bool lower=found&&std::isfinite(ground)&&ground>=-1000.f&&ground<roof_.z-3.f&&ground>=roof_.z-100.f&&std::isfinite(normal[2])&&normal[2]>=.7f;
        if(lower){
            if(ground_samples_&&std::abs(last_ground_-ground)<=.2f){target_.z=ground+1.f;focus(target_);collision();freeze_or_relocate(now);return;}
            last_ground_=ground;ground_samples_=1;
        }else ground_samples_=0;
        if(++probe_tries_<3){poll_at_=now+200;return;}
        if(++probe_index_>=(inside_search_?5u:32u)){finish(false,"No supported lower floor found; player was not moved and no interior was unlocked");return;}
        next_lower_probe();poll_at_=now+200;
    }
    void advance_owned_recovery(std::uint64_t now){
        poll_at_=now+250;
        if(now>=deadline_)owned_recovery_timed_out_=true;
        const auto current=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(current.lo!=ped_.lo||current.hi!=ped_.hi||!subject_exists()){
            stable_=0;false_since_=0;message_="Owned cleanup recovery blocked: player/model changed or subject unavailable; ownership retained, no retarget/release";return;
        }
        if(frozen()){
            stable_=0;false_since_=0;
            message_=owned_recovery_timed_out_?"Player release timed out; choose Teleport / Unfreeze player to retry. Ownership retained":
                "Explicit owned-cleanup release pending; player is still physically frozen";return;
        }
        if(!stable_)false_since_=now;
        ++stable_;
        if(stable_>=3&&now-false_since_>=500){
            const auto confirmed=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(confirmed.lo!=ped_.lo||confirmed.hi!=ped_.hi||!subject_exists()){
                stable_=0;false_since_=0;message_="Player changed during release confirmation; old freeze ownership retained";return;
            }
            freeze_owned_=false;recovery_confirmed_=true;
            // This confirms release only. The previous travel never becomes
            // an arrived/verified teleport merely because recovery succeeded.
            complete(false,"Owned freeze release physically confirmed; previous travel remains unverified");
        }
    }
    static bool valid(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<100000.f&&std::abs(p.y)<100000.f&&std::abs(p.z)<10000.f;}
    Vec3 position(){return slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped_.lo,ped_.hi,1}));}
    bool matches(Vec3 p)const{return valid(p)&&std::abs(p.x-target_.x)<5.f&&std::abs(p.y-target_.y)<5.f&&std::abs(p.z-target_.z)<2.5f;}
    bool subject_exists(){return (port_.call("DOES_ENTITY_EXIST",{ped_.lo,ped_.hi})[0]&0xff)&&port_.call("GET_ENTITY_MODEL",{ped_.lo,ped_.hi})[0]==model_;}
    void focus(Vec3 p){port_.call("SET_FOCUS_POS_AND_VEL",{xy_slot(p),fslot(p.z),0,0});focus_owned_=true;}
    void collision(){port_.call("REQUEST_COLLISION_AT_COORD",{xy_slot(target_),fslot(target_.z)});}
    // Nine-cell shape adapted from ScriptHook VI Trainer::MoveTo,
    // ef2041e4b69f5d36b99a758c455fc3fa53b16a16, GPL-3.0-or-later.
    // One-shot travel uses the original teleport cleanup path. Keeping tasks
    // here retains attachment-driven position authority and snaps the actor
    // back. Continuous sandbox motion deliberately retains its separate policy.
    NativeCallResult move(Vec3 p){return port_.checked_call("SET_ENTITY_COORDS",{ped_.lo,ped_.hi,xy_slot(p),fslot(p.z),0,0,0,0,fslot(-1.f)});}
    bool frozen(){return (port_.call("_IS_ENTITY_FROZEN",{ped_.lo,ped_.hi})[0]&0xff)!=0;}
    void freeze_or_relocate(std::uint64_t now){
        // A game-owned freeze can begin while ground/streaming preparation waits.
        // It is not our acknowledgement and must never authorize relocation.
        if(frozen()){finish(false,"Player became frozen by the game before travel; player was not moved");return;}
        if(!freeze_call(true)){finish(false,"Stable script owner is unavailable; player was not frozen or moved");return;}
        thaw_requested_=false;stage_=Stage::Freezing;deadline_=now+5000;message_="Waiting for player freeze before relocation";
    }
    void uncertain_move(NativeCallState state,std::uint64_t now=0,bool observe_destination=false){
        verified_=false;pending_verified_=false;stage_=Stage::MoveUncertain;
        deferred_observable_=false;deferred_until_=0;
        if(state==NativeCallState::Deferred&&observe_destination&&bounded_deferred_qualified_&&deferred_clock_)try{
            if(bounded_deferred_qualified_()){
                // Sample AFTER native return: the gameplay tick's now may be
                // stale because the original invocation was preempted.
                const auto base=std::max(now,deferred_clock_());
                if(base<=UINT64_MAX-3500){deferred_until_=base+3500;deferred_observable_=true;}
            }
        }catch(...){deferred_observable_=false;}
        pending_message_=state==NativeCallState::Deferred?"Teleport is deferred by the host; outcome pending, freeze/focus ownership retained; no resend":
            "Teleport native failed; mutation outcome uncertain, freeze/focus ownership retained; no resend";
        message_=pending_message_;
    }
    void reconcile_deferred_move(std::uint64_t sampled_now){
        message_=pending_message_;
        if(!deferred_observable_)return;
        std::uint64_t now{};
        try{
            now=std::max(sampled_now,deferred_clock_());
            if(now<deferred_until_){poll_at_=std::min(poll_at_,deferred_until_);return;}
            if(!qualified_||!qualified_()||!bounded_deferred_qualified_||!bounded_deferred_qualified_())return;
        }catch(...){return;}
        clock_=now;
        // Only read after expiry plus margin. Never replay the original move,
        // and never transfer owned cleanup to a replacement player/model.
        const auto player=port_.checked_call("PLAYER_PED_ID",{});
        const auto exists=port_.checked_call("DOES_ENTITY_EXIST",{ped_.lo,ped_.hi});
        const auto model=port_.checked_call("GET_ENTITY_MODEL",{ped_.lo,ped_.hi});
        if(player.state!=NativeCallState::Returned||exists.state!=NativeCallState::Returned||model.state!=NativeCallState::Returned){deferred_observable_=false;pending_message_="Deferred teleport identity readback failed; use explicit recovery; no resend";message_=pending_message_;return;}
        const auto current=slot_value<Entity>(player.values);
        if(current.lo!=ped_.lo||current.hi!=ped_.hi||!(exists.values[0]&0xff)||model.values[0]!=model_){deferred_observable_=false;finish(false,"Player/model changed after deferred teleport; original owned cleanup retained");return;}
        const auto point=port_.checked_call("GET_ENTITY_COORDS",{ped_.lo,ped_.hi,1});
        if(point.state!=NativeCallState::Returned){deferred_observable_=false;pending_message_="Deferred teleport position readback failed; use explicit recovery; no resend";message_=pending_message_;return;}
        deferred_observable_=false;
        if(!matches(slot_value<Vec3>(point.values))){finish(false,"Bounded deferred teleport expired without destination readback; no move repeated");return;}
        moved_=true;stage_=Stage::Collision;stable_=0;deadline_=now+15000;poll_at_=now;
        message_="Deferred destination observed after qualified expiry; checking collision and settled arrival";
    }
    void relocate(std::uint64_t now){
        relocation_submitted_=true;const auto result=move(target_);
        if(result.state==NativeCallState::NotSubmitted){relocation_submitted_=false;finish(false,"Teleport native was not submitted; no relocation repeated");return;}
        if(result.state!=NativeCallState::Returned){uncertain_move(result.state,now,true);return;}
        moved_=subject_exists()&&matches(position());stage_=Stage::Collision;stable_=0;deadline_=now+15000;poll_at_=now;message_=moved_?"Destination position observed; checking collision and settled arrival":"Teleport submitted; waiting for destination position readback";
    }
    bool thaw(){
        if(!freeze_owned_)return true;
        if(!subject_exists())return false; // Never redirect cleanup to a changed actor.
        const auto current=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(current.lo!=ped_.lo||current.hi!=ped_.hi)return false;
        // Even an unacknowledged freeze request needs its first matching false
        // call; a currently false getter does not cancel a delayed setter.
        if(thaw_requested_&&!frozen()){
            const auto confirmed=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(confirmed.lo!=ped_.lo||confirmed.hi!=ped_.hi||!subject_exists())return false;
            freeze_owned_=false;return true;
        }
        if(!thaw_requested_||(automatic_releases_<max_automatic_releases&&clock_>=release_retry_at_)){
            // Check the actual player again immediately before the mutation;
            // a changed generation/model never authorizes an old release.
            const auto confirmed=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(confirmed.lo!=ped_.lo||confirmed.hi!=ped_.hi||!subject_exists())return false;
            request_release(clock_,true);
        }
        if(!thaw_requested_)return false;
        if(frozen())return false;
        const auto confirmed=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(confirmed.lo!=ped_.lo||confirmed.hi!=ped_.hi||!subject_exists())return false;
        freeze_owned_=false;return true;
    }
    void request_release(std::uint64_t now,bool automatic){
        if(!freeze_call(false)){message_="Freeze release deferred: waiting for the original script owner";return;}
        thaw_requested_=true;++release_attempts_;if(automatic)++automatic_releases_;
        release_retry_at_=now+2500;release_ack_deadline_=now+5000;
    }
    // The original ped setter owns freeze tags by {scriptUID, Native program}.
    // Enter/leave is per call: no context is held across script_wait or frames.
    bool prepare_owner_context(){
        if(!owner_required_)return true;
        if(!owner_enter_||!owner_leave_||!owner_qualified_||!owner_qualified_()||!owner_lookup_||
           !port_.available("GET_ID_OF_THIS_THREAD")||!port_.available("GET_HASH_OF_THIS_SCRIPT_NAME"))return false;
        const auto before=static_cast<std::uint32_t>(port_.call("GET_ID_OF_THIS_THREAD",{})[0]);
        if(!before)return false;
        const auto program=owner_lookup_(before).value_or(0);
        if(!program||!owner_enter_(program))return false;
        struct Leave {std::function<void()>& call;~Leave(){call();}}leave{owner_leave_};
        const auto uid=static_cast<std::uint32_t>(port_.call("GET_ID_OF_THIS_THREAD",{})[0]);
        if(uid!=before||static_cast<std::uint32_t>(port_.call("GET_HASH_OF_THIS_SCRIPT_NAME",{})[0])!=program)return false;
        freeze_owner_uid_=uid;freeze_owner_program_=program;owner_prepared_=true;return true;
    }
    bool freeze_call(bool wanted){
        if(!owner_required_){if(wanted)freeze_owned_=true;port_.call("FREEZE_ENTITY_POSITION",{ped_.lo,ped_.hi,wanted?1u:0u});return true;}
        if(!owner_enter_||!owner_leave_||!owner_qualified_||!owner_qualified_()||!port_.available("GET_ID_OF_THIS_THREAD")||!port_.available("GET_HASH_OF_THIS_SCRIPT_NAME"))return false;
        const auto retry_cleanup=[&]{if(!wanted&&freeze_owned_&&request_owner_tick_)request_owner_tick_();return false;};
        const auto before_uid=static_cast<std::uint32_t>(port_.call("GET_ID_OF_THIS_THREAD",{})[0]);
        const auto looked_up=((!wanted&&freeze_owned_)||owner_prepared_)?std::optional<std::uint32_t>{freeze_owner_program_}:
            before_uid&&owner_lookup_?owner_lookup_(before_uid):std::nullopt;
        const auto program=looked_up.value_or(0);
        if(!program||!owner_enter_(program))return retry_cleanup();
        bool sent=false;
        {
            struct Leave {std::function<void()>& call;~Leave(){call();}}leave{owner_leave_};
            const auto uid=static_cast<std::uint32_t>(port_.call("GET_ID_OF_THIS_THREAD",{})[0]);
            const auto current_program=static_cast<std::uint32_t>(port_.call("GET_HASH_OF_THIS_SCRIPT_NAME",{})[0]);
            const bool same_owner=uid&&current_program==program&&(!wanted||uid==(owner_prepared_?freeze_owner_uid_:before_uid))&&
                (wanted||!freeze_owned_||(freeze_owner_uid_&&uid==freeze_owner_uid_));
            if(same_owner){
                if(wanted){freeze_owner_uid_=uid;freeze_owner_program_=program;freeze_owned_=true;}
                port_.call("FREEZE_ENTITY_POSITION",{ped_.lo,ped_.hi,wanted?1u:0u});sent=true;
            }
        }
        // Request outside the borrowed context: otherwise the owner's nonzero
        // UID can make OwnerTick report ready without scheduling an extra tick.
        return sent?true:retry_cleanup();
    }
    void finish(bool verified,std::string message){
        // Roll back only our still-frozen, unchanged target before releasing
        // it into missing collision. Never replace a later actor relocation.
        if(!verified&&moved_&&stage_==Stage::Collision&&freeze_owned_&&subject_exists()&&(port_.call("_IS_ENTITY_FROZEN",{ped_.lo,ped_.hi})[0]&0xff)&&matches(position())){
            focus(origin_);port_.call("REQUEST_COLLISION_AT_COORD",{xy_slot(origin_),fslot(origin_.z)});const auto rollback=move(origin_);
            if(rollback.state!=NativeCallState::Returned){uncertain_move(rollback.state);return;}
            message+="; returned to original position";
        }
        pending_verified_=verified;pending_message_=std::move(message);stage_=Stage::Cleanup;
        if(thaw())complete(pending_verified_,pending_message_);
        else message_="Travel cleanup pending; waiting for owned freeze release acknowledgement";
    }
    void complete(bool verified,std::string message){
        active_=false;owner_prepared_=false;verified_=verified;message_=std::move(message);
        if(focus_owned_){port_.call("CLEAR_FOCUS",{});focus_owned_=false;}
    }
};
}
