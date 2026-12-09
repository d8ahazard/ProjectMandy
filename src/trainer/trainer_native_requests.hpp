// Native frontend callbacks enqueue intent; only the script thread executes it.
#pragma once
#include <atomic>
#include <cstdint>
namespace mandy {
class NativeTrainerRequests {
public:
    static std::uint64_t packet(std::uint32_t id,std::uint32_t action,std::uint32_t value){
        return (static_cast<std::uint64_t>(id)<<32)|(static_cast<std::uint64_t>(action)<<8)|value;
    }
    int submit(std::uint32_t id,std::uint32_t action,std::uint32_t value){
        if(!id||action<1||action>4||value>1)return -1;
        const auto next=packet(id,action,value),done=completed_.load(),running=active_.load();
        if(next==done||next==running||next==pending_.load())return 1;
        if(id<=(done>>32)||(running>>32)==id)return -1;
        if(running)return 0;
        std::uint64_t empty{};
        return pending_.compare_exchange_strong(empty,next)?1:0;
    }
    std::uint64_t take(){
        const auto value=pending_.load();if(!value||active_.load())return 0;
        active_.store(value);auto expected=value;
        if(!pending_.compare_exchange_strong(expected,0)){active_.store(0);return 0;}
        return value;
    }
    void complete(std::uint64_t value){completed_.store(value);active_.store(0);}
    std::uint32_t completed_id()const{return static_cast<std::uint32_t>(completed_.load()>>32);}
private:
    std::atomic<std::uint64_t> pending_{},active_{},completed_{};
};
}
