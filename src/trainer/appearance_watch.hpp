// Original opt-in policy: sample player identity, never force an outfit every frame.
#pragma once
#include "host_abi.hpp"
#include <string>

namespace mandy {
class AppearanceWatch {
public:
    void enable(bool value) {enabled_=value;candidate_={};attempts_=0;stable_since_=next_sample_=next_attempt_=missing_since_=identity_after_=0;requested_=value;missing_=identity_fault_=false;lost_samples_=healthy_samples_=0;message_=value?"Automatic full outfit reapplication armed; changes clothes":"Automatic full outfit reapplication is OFF";}
    bool enabled() const{return enabled_;}
    unsigned attempts() const{return attempts_;}
    void request_reapply(){requested_=true;attempts_=0;next_attempt_=0;++generation_;}
    bool due(std::uint64_t now)const{return enabled_&&now>=next_sample_;}
    bool observe(Entity player,std::uint64_t now,bool busy,int identity=0) {
        if(!due(now))return false;next_sample_=now+500;
        if(!player){
            if(!missing_){missing_=true;missing_since_=now;}
            if(now-missing_since_>=1000){candidate_={};requested_=true;attempts_=0;}
            return false;
        }
        missing_=false;
        if(candidate_.lo!=player.lo||candidate_.hi!=player.hi){candidate_=player;stable_since_=now;attempts_=0;next_attempt_=0;requested_=true;identity_fault_=false;lost_samples_=healthy_samples_=0;++generation_;return false;}
        if(!busy&&now>=identity_after_){
            if(identity<0){healthy_samples_=0;if(lost_samples_<2)++lost_samples_;if(lost_samples_>=2&&!identity_fault_){identity_fault_=true;request_reapply();message_="Debounced Mandy head/body/hair reset detected; one reapply generation requested";}}
            else if(identity>0){lost_samples_=0;if(healthy_samples_<2)++healthy_samples_;if(healthy_samples_>=2)identity_fault_=false;}
            else {lost_samples_=healthy_samples_=0;}
        }
        return requested_&&!busy&&attempts_<3&&now-stable_since_>=1000&&now>=next_attempt_;
    }
    void attempted(std::uint64_t now,bool started) {
        if(attempts_<3)++attempts_;next_attempt_=now+(5000ull<<(attempts_-1));
        message_=started?"Automatic full outfit preparation started":"Automatic full outfit preparation refused; retry budget/backoff applies";
    }
    void completed(bool accepted) {if(accepted){requested_=false;message_="Full outfit applied for this player generation";}else message_="Full outfit attempt ended without acceptance; bounded retry policy applies";}
    void applied(Entity player,std::uint64_t now) {candidate_=player;stable_since_=now;missing_=false;identity_after_=now+5000;lost_samples_=healthy_samples_=0;completed(true);}
    std::uint64_t generation()const{return generation_;}
    const std::string& message()const{return message_;}
private:
    Entity candidate_{};bool enabled_{},requested_{},missing_{},identity_fault_{};unsigned attempts_{},lost_samples_{},healthy_samples_{};
    std::uint64_t stable_since_{},next_sample_{},next_attempt_{},missing_since_{},generation_{},identity_after_{};
    std::string message_{"Automatic full outfit reapplication is OFF"};
};
}
