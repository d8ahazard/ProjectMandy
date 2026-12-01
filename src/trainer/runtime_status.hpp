// Original read-only sampler. A non-advancing timer is not a pause/cutscene proof.
#pragma once
#include "host_abi.hpp"

namespace mandy {
struct RuntimeClockSnapshot {
    bool timer_available{},clock_available{},comparison_available{},advancing{};
    std::uint32_t timer_ms{},game_delta_ms{};
    std::uint64_t host_ms{},host_delta_ms{};
    int hours{},minutes{};
};
class RuntimeClockProbe {
public:
    RuntimeClockSnapshot sample(NativePort& native,bool qualified,std::uint64_t host_ms){
        RuntimeClockSnapshot result;result.host_ms=host_ms;
        if(!qualified||!native.available("GET_GAME_TIMER")){previous_=false;return result;}
        result.timer_ms=static_cast<std::uint32_t>(native.call("GET_GAME_TIMER",{})[0]);result.timer_available=true;
        if(previous_&&host_ms>=previous_host_){
            result.host_delta_ms=host_ms-previous_host_;
            result.game_delta_ms=static_cast<std::uint32_t>(result.timer_ms-previous_game_);
            result.comparison_available=result.host_delta_ms>=100;
            result.advancing=result.comparison_available&&result.game_delta_ms!=0;
        }
        previous_=true;previous_host_=host_ms;previous_game_=result.timer_ms;
        if(native.available("GET_CLOCK_HOURS")&&native.available("GET_CLOCK_MINUTES")){
            result.hours=static_cast<std::int32_t>(native.call("GET_CLOCK_HOURS",{})[0]);
            result.minutes=static_cast<std::int32_t>(native.call("GET_CLOCK_MINUTES",{})[0]);
            result.clock_available=result.hours>=0&&result.hours<24&&result.minutes>=0&&result.minutes<60;
        }
        return result;
    }
private:
    bool previous_{};std::uint64_t previous_host_{};std::uint32_t previous_game_{};
};
}
