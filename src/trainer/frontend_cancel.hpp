// Original bounded diagnostic. This is not an arbitrary control/native interface.
#pragma once
#include "host_abi.hpp"
#include <cstdint>
#include <limits>
#include <string>

namespace mandy {
struct FrontendCancelProfile {
    inline static constexpr std::uint32_t build=1794606036;
    inline static constexpr std::uint32_t wrapper_rva=0x4bd5e70,wrapper_bytes=90;
    inline static constexpr std::uint32_t handler_rva=0x4be3840,handler_bytes=128;
    inline static constexpr const char* wrapper_sha256="20a8bf6d9f1f0b7096eafa216aaffc7f4f3c50bd61558194075f92823f40c2d6";
    inline static constexpr const char* handler_sha256="dea304f691a7182ff356e36b91fae7c09208b5ffa61dc56c91cd2ca1a06eb5e5";
};
class FrontendCancelPulse {
public:
    explicit FrontendCancelPulse(NativePort& port):port_(port){}
    // Caller must freshly qualify the exact two measured spans in this process.
    // Invoke only from the script callback, with the addon menu closed.
    bool begin(std::uint64_t now,std::uint32_t milliseconds,bool diagnostics_enabled,bool profile_qualified,bool addon_menu_open){
        if(active_)return false;
        if(!diagnostics_enabled||!profile_qualified||addon_menu_open||!milliseconds||milliseconds>3000||
           now>std::numeric_limits<std::uint64_t>::max()-milliseconds||!port_.available(native_name)){
            message_="Frontend cancel diagnostic refused; close the addon and qualify the exact input binding";return false;
        }
        start_=now;end_=now+milliseconds;active_=true;release_attempted_=false;frames_=groups_accepted_=0;
        message_="Finite frontend-cancel pulse armed; modal dismissal is not yet observed";return true;
    }
    void advance(std::uint64_t now,bool profile_qualified,bool addon_menu_open){
        if(!active_)return;
        if(!profile_qualified||!port_.available(native_name)){
            // The API is frame-scoped. Do not call a binding that no longer
            // qualifies, even to release; no subsequent frame is injected.
            active_=false;message_="Input binding lost; no further frame override emitted";return;
        }
        if(addon_menu_open||now<start_||now>=end_){release();return;}
        try{
            for(std::uint64_t group=0;group<3;++group){const auto result=port_.call(native_name,{group,action,fslot(1.f)});if(result[0])groups_accepted_|=1u<<static_cast<unsigned>(group);}
            ++frames_;
        }catch(...){release();message_="Frontend cancel transport failed; bounded release attempted once";}
    }
    void cancel(bool profile_qualified){
        if(!active_)return;
        if(profile_qualified&&port_.available(native_name))release();
        else{active_=false;message_="Pulse stopped without calling an unqualified binding";}
    }
    bool active()const{return active_;}bool release_attempted()const{return release_attempted_;}
    std::uint32_t frames()const{return frames_;}std::uint32_t groups_accepted()const{return groups_accepted_;}
    const std::string& message()const{return message_;}
    inline static constexpr const char* native_name="SET_CONTROL_VALUE_NEXT_FRAME";
    inline static constexpr std::uint32_t action=static_cast<std::uint32_t>(engine_hash("INPUT_FRONTEND_CANCEL"));
private:
    NativePort& port_;std::uint64_t start_{},end_{};std::uint32_t frames_{},groups_accepted_{};bool active_{},release_attempted_{};std::string message_;
    void release(){
        active_=false;if(release_attempted_)return;release_attempted_=true;
        // Fixed groups, fixed cancel action and zero only. Never broad input
        // enabling, key synthesis, another action, or replay of a failed pulse.
        for(std::uint64_t group=0;group<3;++group)try{port_.call(native_name,{group,action,fslot(0.f)});}catch(...){}
        message_="Frontend-cancel pulse released; inspect the actual modal result";
    }
};
}
