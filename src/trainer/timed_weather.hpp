// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "runtime_status.hpp"
#include <cstdint>

namespace mandy {
// The host clock limits polling only. Elapsed time comes from the qualified
// clock in the world. A missed sample must not replay weather after loading.
class TimedWeather {
public:
    bool enabled()const{return enabled_;}
    bool paused()const{return paused_;}
    void stop(){enabled_=paused_=false;elapsed_=0;probe_={};}
    void reset_interval(unsigned hours){
        if(hours<1||hours>24){stop();return;}
        interval_=static_cast<int>(hours)*60;elapsed_=0;paused_=true;
    }
    bool start(NativePort& port,bool verified,std::uint64_t now,unsigned hours){
        stop();
        if(!verified||hours<1||hours>24)return false;
        const auto clock=probe_.sample(port,verified,now);
        if(!clock.clock_available||!clock.timer_available)return false;
        enabled_=true;interval_=static_cast<int>(hours)*60;
        previous_=clock.hours*60+clock.minutes;last_=now;
        return true;
    }
    bool needs_sample(std::uint64_t now)const{return enabled_&&(now<last_||now-last_>=2000);}
    bool advance(NativePort& port,bool verified,std::uint64_t now,bool safe){
        if(!enabled_)return false;
        if(!verified){stop();return false;}
        if(!needs_sample(now))return false;
        last_=now;
        if(!safe){paused_=true;elapsed_=0;probe_={};return false;}
        const auto clock=probe_.sample(port,verified,now);
        if(!clock.clock_available||!clock.timer_available){stop();return false;}
        const int minutes=clock.hours*60+clock.minutes;
        const int delta=(minutes+1440-previous_)%1440;
        previous_=minutes;
        // Small forward steps across midnight count normally. With no verified
        // date binding, backwards edits and large skips must start a new interval.
        if(paused_||!clock.comparison_available||clock.host_delta_ms>5000||
           clock.game_delta_ms>30000||delta>10){
            paused_=false;elapsed_=0;return false;
        }
        if(!clock.advancing)return false;
        elapsed_+=delta;
        if(elapsed_<interval_)return false;
        elapsed_-=interval_;return true;
    }
private:
    RuntimeClockProbe probe_;
    bool enabled_{},paused_{};
    int interval_{},elapsed_{},previous_{};
    std::uint64_t last_{};
};
}
