// Original request policy only. It owns no native resources and calls no engine API.
// Not wired to a menu, timer or mutation path until retained-clothes live qualification.
#pragma once
#include "host_abi.hpp"
#include <cstdint>
#include <limits>
#include <string>

namespace mandy {
enum class MandyCoreObservation { Unknown,Complete,Missing };
struct MandyWatchSubject {
    Entity entity{};
    std::uint64_t ped_pointer{},model{},process_token{};
    std::uint32_t persona{},selector{};
};
struct MandyWatchSample {
    MandyWatchSubject subject;
    bool actual_qualified{},retained_route_qualified{};
    MandyCoreObservation core{MandyCoreObservation::Unknown};
    // Digest of freshly observed selected key/state/category data, not saved
    // clothing or a menu revision. It is used only to debounce scene changes.
    std::uint64_t appearance_revision{};
};
enum class MandyWatchAction { None,StartFreshRetainedClothes,CancelPending };
struct MandyWatchDecision {
    MandyWatchAction action{MandyWatchAction::None};
    std::uint64_t attempt{};
    MandyWatchSubject subject{};
};
class MandyKeepClothesWatch {
public:
    bool arm(const MandyWatchSample& actual,std::uint64_t now){
        if(pending_){message_="Finish the pending appearance cleanup before arming";return false;}
        if(!eligible(actual)){enabled_=false;stage_="unqualified";message_="Explicit retained-clothes visual and current-target qualification required";return false;}
        enabled_=true;bound_=actual.subject;attempts_=loss_samples_=0;candidate_revision_=0;candidate_selector_=actual.subject.selector;
        next_sample_=retry_after_=stable_since_=last_now_=now;cancel_sent_=false;stage_="watching";
        message_="Armed for this actual Lucia actor; current clothes will be captured per attempt";return true;
    }
    void disable(std::uint64_t now){
        enabled_=false;next_sample_=now;
        stage_=pending_?"draining":"off";
        message_=pending_?"Disabled; pending native ownership still requires normal cleanup":"Keep Mandy watcher is OFF";
    }
    bool due(std::uint64_t now)const{return (enabled_||pending_)&&now>=next_sample_;}
    MandyWatchDecision poll(const MandyWatchSample& sample,std::uint64_t now,bool other_busy){
        if(!due(now))return {};
        next_sample_=after(now,500);
        if(now<last_now_){enabled_=false;message_="Clock moved backwards; explicit rearm required";}
        last_now_=now;
        if(pending_){
            // Even after a disable or target drift, the outstanding attempt is
            // retained until its controller independently confirms lease cleanup.
            if(!enabled_||!eligible(sample)||!same_target(attempt_subject_,sample.subject)||attempt_subject_.selector!=sample.subject.selector){
                if(!eligible(sample)||!same_target(attempt_subject_,sample.subject))enabled_=false;
                stage_="draining";message_="Pending target or qualification changed; cancel and drain without redirecting the request";
                if(!cancel_sent_){cancel_sent_=true;return {MandyWatchAction::CancelPending,attempt_id_,attempt_subject_};}
            }
            return {};
        }
        if(!enabled_)return {};
        if(!eligible(sample)||!same_target(bound_,sample.subject)){
            enabled_=false;stage_="target-changed";message_="Actual actor or qualification changed; no fallback target and no automatic rebind";return {};
        }
        if(other_busy||sample.core==MandyCoreObservation::Unknown||!sample.appearance_revision){reset_debounce(now);stage_="waiting";message_="Waiting for a stable, qualified and idle actual appearance";return {};}
        if(sample.core==MandyCoreObservation::Complete){reset_debounce(now);stage_="watching";message_="Mandy core is present; no appearance request needed";return {};}
        if(candidate_revision_!=sample.appearance_revision||candidate_selector_!=sample.subject.selector){
            candidate_revision_=sample.appearance_revision;candidate_selector_=sample.subject.selector;stable_since_=now;loss_samples_=1;stage_="debouncing";return {};
        }
        if(loss_samples_<3)++loss_samples_;
        if(loss_samples_<2||now<stable_since_||now-stable_since_<1000||now<retry_after_)return {};
        if(attempts_>=3){stage_="exhausted";message_="Three attempts used; inspect the scene and explicitly rearm";return {};}
        ++attempts_;++attempt_id_;if(!attempt_id_)++attempt_id_;
        pending_=true;cancel_sent_=false;attempt_subject_=sample.subject;stage_="request-pending";
        message_="Request a new retained-clothes transaction from the current actual source; no old clothing recipe is supplied";
        return {MandyWatchAction::StartFreshRetainedClothes,attempt_id_,attempt_subject_};
    }
    bool completed(std::uint64_t attempt,bool states_verified,bool resources_clean,std::uint64_t now){
        if(!pending_||attempt!=attempt_id_)return false;
        if(!resources_clean){stage_="draining";message_="Attempt is not clean; native ownership remains with its controller";return false;}
        pending_=false;cancel_sent_=false;reset_debounce(now);
        retry_after_=after(now,5000ull<<(attempts_-1));next_sample_=after(now,500);
        stage_=enabled_?(states_verified?"watching":"backoff"):"off";
        message_=states_verified?"Retained-clothes states confirmed and resources clean; visual coverage remains separately qualified":"Attempt ended cleanly; no visual success claimed";
        return true;
    }
    bool enabled()const{return enabled_;}
    bool pending()const{return pending_;}
    unsigned attempts()const{return attempts_;}
    const std::string& stage()const{return stage_;}
    const std::string& message()const{return message_;}
private:
    MandyWatchSubject bound_{},attempt_subject_{};
    bool enabled_{},pending_{},cancel_sent_{};
    unsigned attempts_{},loss_samples_{};
    std::uint64_t next_sample_{},retry_after_{},stable_since_{},last_now_{},candidate_revision_{},attempt_id_{};
    std::uint32_t candidate_selector_{};
    std::string stage_{"off"},message_{"Keep Mandy watcher is OFF"};
    static std::uint64_t after(std::uint64_t now,std::uint64_t delay){return now>(std::numeric_limits<std::uint64_t>::max)()-delay?(std::numeric_limits<std::uint64_t>::max)():now+delay;}
    static bool eligible(const MandyWatchSample& sample){return sample.actual_qualified&&sample.retained_route_qualified&&sample.subject.entity&&sample.subject.ped_pointer>=0x10000&&sample.subject.process_token&&sample.subject.persona==0xd058819f&&
        (sample.subject.model==0x6b13b6b43f959856ull||sample.subject.model==0x95460bfdb3907738ull);}
    static bool same_target(const MandyWatchSubject& a,const MandyWatchSubject& b){return a.entity.lo==b.entity.lo&&a.entity.hi==b.entity.hi&&a.ped_pointer==b.ped_pointer&&a.model==b.model&&a.process_token==b.process_token&&a.persona==b.persona;}
    void reset_debounce(std::uint64_t now){candidate_revision_=0;loss_samples_=0;stable_since_=now;}
};
}
