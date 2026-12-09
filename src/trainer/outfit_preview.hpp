// Original nonblocking experimental full-outfit preparation/application controller.
#pragma once
#include "appearance_qualification.hpp"
#include "measured_task.hpp"
#include "script_task.hpp"
#include "replacement_profile.hpp"
#include <cstdio>

namespace mandy {
class OutfitPreview {
public:
    OutfitPreview(const HostApi* api,NativePort& port,MemoryReader reader)
        :api_(api),port_(port),reader_(std::move(reader)),task_(api){}
    bool begin(std::uint64_t qualified_type,std::uint64_t now,bool queued=false) {
        return begin_target(default_mandy_profile(),qualified_type,now,queued);
    }
    bool begin_target(const ReplacementProfile& target,std::uint64_t qualified_type,std::uint64_t now,bool queued=false) {
        if(active_||lease_||task_.active()){message_="An outfit preparation or retained lease is already active";return false;}
        if(!target.valid()){message_="Replacement profile is missing or invalid; no preparation submitted";return false;}
        if(!qualified_type||!outfit_natives_available(port_)||!player_bindings()) {message_="Measured outfit qualification or native capabilities are missing";return false;}
        target_=current_lucia();if(!target_){message_="A valid Lucia player ped is required; no appearance call made";return false;}
        profile_=target;queued_=queued;descriptor_={};candidate_={};success_seen_=cancel_requested_=false;stable_reads_=0;stage_="preparing";qualified_type_=qualified_type;
        const ScriptWrapper wrapper{kAppearanceBuild,kAppearanceProgram,kAppearanceEntry,3,true,true};
        const std::array<std::uint64_t,3> args{profile_.model,profile_.outfit,0};
        auto observer=[this](std::uint64_t object) {
            const auto result=inspect_outfit_task(reader_,object,qualified_type_);
            if(result.state==MeasuredTaskState::Pending)return TaskObservation{};
            if(result.state==MeasuredTaskState::Invalid){message_="Task state/type refused; task remains pinned without guessed descriptor cleanup";return TaskObservation{TaskObservation::State::Refused,"Task state/type refused: "+std::to_string(result.status)};}
            if(result.state!=MeasuredTaskState::Success)return TaskObservation{TaskObservation::State::Failed,"Measured Task canceled/faulted: "+std::to_string(result.status)};
            // The measured writer publishes state 5 before copying its value. Defer the first
            // observation and require stable copies from later script callbacks plus native readiness.
            if(!success_seen_){success_seen_=true;return TaskObservation{};}
            if(static_cast<std::uint32_t>(result.descriptor.low)==0){stable_reads_=0;return TaskObservation{};}
            if(candidate_.low==result.descriptor.low&&candidate_.high==result.descriptor.high)++stable_reads_;
            else {candidate_=result.descriptor;stable_reads_=1;}
            if(stable_reads_<2)return TaskObservation{};
            descriptor_=result.descriptor;
            lease_=true;
            return TaskObservation{TaskObservation::State::Complete,"Prepared packed outfit lease acquired"};
        };
        if(!task_.begin(wrapper,args,std::move(observer),now,30000,120000)){stage_="failed";message_=task_.message();return false;}
        active_=true;next_poll_=now;message_="Preparing full "+profile_.label+" outfit; Lucia story identity is preserved; wardrobe may change";return true;
    }
    void advance(std::uint64_t now) {
        if(!active_||now<next_poll_)return;next_poll_=now+100;
        if(api_->is_blocked()){stop("Host blocked; no appearance apply attempted; descriptor disposal cannot be confirmed",false);return;}
        if(stage_=="cleanup-pending"){stop("Retained outfit descriptor released once after cleanup became available",true);return;}
        if(stage_=="preparing"||stage_=="draining-preparation") {
            task_.poll(now,true);
            if(!task_.active()){stop(task_.message(),false);return;}
            if(task_.expired())cancel_requested_=true;
            if(!task_.ready()){
                if(cancel_requested_){stage_="draining-preparation";message_="Preparation stopped for apply; task remains pinned until its measured terminal result is drained";}
                return;
            }
            if(cancel_requested_){stop("Stopped preparation completed; acquired descriptor released once without apply",true);return;}
            stage_="waiting-assets";ready_deadline_=now+30000;
            char value[96];std::snprintf(value,sizeof(value),"Prepared descriptor %016llX:%08X; awaiting asset readiness",static_cast<unsigned long long>(descriptor_.low),descriptor_.high);message_=value;
            if(descriptor_.low!=profile_.expected_descriptor()||(descriptor_.high&0x040f)!=0x0404){stop("Prepared descriptor identity differed from selected "+profile_.label+" outfit; released without apply",true);return;}
        }
        if(now>=ready_deadline_){stop("Prepared outfit assets timed out; acquired descriptor released once",true);return;}
        const auto current=current_lucia();
        if(!current||current.lo!=target_.lo||current.hi!=target_.hi){stop("Current Lucia ped changed; acquired descriptor released without apply",true);return;}
        if(!outfit_ready(port_,descriptor_))return;
        const auto accepted=outfit_apply(port_,target_,descriptor_,queued_);
        release_once();
        task_.consume(now,[](std::uint64_t){return true;});
        active_=false;stage_=accepted?"apply-accepted":"apply-refused";
        message_=accepted?"Full "+profile_.label+" outfit apply accepted; lease released once; visible face/body/hair and wardrobe require inspection":"Full "+profile_.label+" outfit apply refused; lease released once; no visual replacement claimed";
    }
    void cancel(std::uint64_t now) {
        cancel_requested_=true;
        if(active_&&(stage_=="preparing"||stage_=="draining-preparation")&&!api_->is_blocked())task_.poll(now,true);
        if(active_||lease_)stop("Outfit experiment explicitly stopped; acquired descriptor released once",true);else task_.shutdown();
    }
    bool active() const{return active_;}
    bool lease_held() const{return lease_;}
    const std::string& stage() const{return stage_;}
    const std::string& message() const{return message_;}
    std::uint64_t task_object() const{return task_.object();}
    OutfitDescriptor descriptor() const{return descriptor_;}
    Entity target_player() const{return target_;}
private:
    const HostApi* api_;NativePort& port_;MemoryReader reader_;ScriptTask task_;
    ReplacementProfile profile_=default_mandy_profile();
    Entity target_{};OutfitDescriptor descriptor_{},candidate_{};std::uint64_t qualified_type_{},next_poll_{},ready_deadline_{};
    bool active_{},lease_{},queued_{},success_seen_{},cancel_requested_{};unsigned stable_reads_{};std::string stage_{"idle"},message_{"No measured outfit experiment started"};
    bool player_bindings() const {
        for(auto name:{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_ENTITY_A_PED"})if(!port_.available(name))return false;
        return true;
    }
    Entity current_lucia() {
        const auto player=port_.call("GET_PLAYER_INDEX",{})[0];
        if(static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0])!=0xd058819f)return {};
        const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!ped||!(port_.call("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&0xff)||!(port_.call("IS_ENTITY_A_PED",{ped.lo,ped.hi})[0]&0xff))return {};
        return ped;
    }
    void release_once() {if(lease_){outfit_release(port_,descriptor_);lease_=false;}}
    void stop(std::string message,bool dispose) {
        if(!lease_&&task_.active()&&!task_.ready()){cancel_requested_=true;active_=true;stage_="draining-preparation";message_=std::move(message)+"; unresolved task pin retained until measured terminal cleanup";return;}
        if(lease_&&(!dispose||api_->is_blocked())){active_=true;stage_="cleanup-pending";message_=std::move(message)+"; task pin and descriptor retained for once-only cleanup";return;}
        if(dispose&&!api_->is_blocked())release_once();
        task_.shutdown();active_=false;stage_="stopped";message_=std::move(message);
        if(lease_)message_+="; resource lease disposal unconfirmed; no automatic retry";
    }
};
}
