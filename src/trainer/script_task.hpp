// Original task owner for a measured script-side wrapper. No game task memory layout is assumed.
#pragma once
#include "host_abi.hpp"
#include <functional>
#include <span>
#include <string>
#include <utility>

namespace mandy {
struct ScriptWrapper {
    std::uint32_t game_build{},program_hash{},code_offset{},argument_cells{};
    // Set only in an authored, independently measured build profile. Never from a menu textbox.
    bool wrapper_verified{},task_observer_verified{};
};
struct TaskObservation {
    enum class State { Pending, Complete, Failed, Refused } state{State::Pending};
    std::string detail;
};
class ScriptTask {
public:
    using Observer=std::function<TaskObservation(std::uint64_t)>;
    explicit ScriptTask(const HostApi* api):api_(api){}
    ScriptTask(const ScriptTask&)=delete;
    ScriptTask& operator=(const ScriptTask&)=delete;
    // Methods must be called from the host's script callback. The destructor never calls the host
    // because destruction may happen on an arbitrary loader thread; call shutdown() on script exit.
    bool begin(const ScriptWrapper& spec,std::span<const std::uint64_t> args,Observer observer,std::uint64_t now,std::uint32_t timeout_ms=30000,std::uint32_t hold_ms=30000) {
        if(active_||pin_){message_="A script task or unreleased pin is already pending";return false;}
        if(!spec.wrapper_verified||!spec.task_observer_verified||!observer){message_="Appearance wrapper/task observer is not verified; no script call made";return false;}
        if(!host_script_call_available(api_)||!host_strong_pins_available(api_)||!api_->is_blocked||!api_->game_build){message_="Host lacks script-call/strong-pin capabilities";return false;}
        if(api_->is_blocked()){message_="Host is blocked; no script call made";return false;}
        if(api_->game_build()!=spec.game_build||!spec.program_hash||spec.argument_cells!=args.size()||args.size()>64||timeout_ms<1||timeout_ms>120000||hold_ms<1||hold_ms>120000){message_="Measured script wrapper build/argument contract mismatch";return false;}
        object_=pin_=0;const int rc=api_->script_function_call(spec.program_hash,spec.code_offset,args.data(),static_cast<std::uint32_t>(args.size()),&object_,1);
        if(rc!=0||!object_){message_="Script wrapper refused or returned no task: "+std::to_string(rc);object_=0;return false;}
        const int pinned=api_->script_object_pin(object_,&pin_);
        if(pinned!=0||!pin_){message_="Task returned but strong pin failed: "+std::to_string(pinned)+"; task memory will not be read";object_=pin_=0;return false;}
        observer_=std::move(observer);active_=true;ready_=expired_=false;hold_ms_=hold_ms;deadline_=now+timeout_ms;next_poll_=now;message_="Script task strongly pinned; awaiting measured completion";return true;
    }
    void poll(std::uint64_t now,bool retain_unresolved=false) {
        if(!active_||now<next_poll_)return;
        next_poll_=now+100;
        if(api_->is_blocked()){
            if(retain_unresolved){message_="Host blocked; unresolved task pin retained for measured cleanup";return;}
            finish("Host blocked; released task pin");return;
        }
        if(now>=deadline_){
            if(!retain_unresolved){finish(ready_?"Prepared task lease expired; released pin without applying result":"Script task timed out; released pin; underlying operation cancellation is not established");return;}
            expired_=true;message_="Task deadline passed; task pin retained until terminal result can be drained";
        }
        if(ready_)return;
        try{
            auto result=observer_(object_);
            if(result.state==TaskObservation::State::Pending)return;
            if(result.state==TaskObservation::State::Refused){
                if(retain_unresolved){message_="Task observer refused; pin retained without guessed payload cleanup: "+result.detail;return;}
                finish("Task observer refused: "+result.detail);return;
            }
            if(result.state==TaskObservation::State::Failed){finish("Task failure observed: "+result.detail);return;}
            ready_=true;deadline_=now+hold_ms_;observer_={};
            message_="Task completion observed; result remains strongly held until explicit consumption: "+result.detail;
        }catch(...){if(retain_unresolved)message_="Task observer failed; pin retained without guessed payload cleanup";else finish("Measured task observer failed; pin released without further task reads");}
    }
    // The consumer must use the measured result contract or independently retain the result.
    // Its success is the explicit boundary after which the task's strong pin may be released.
    bool consume(std::uint64_t now,const std::function<bool(std::uint64_t)>& consumer) {
        if(!active_||!ready_||!pin_||!consumer){message_="No completed, strongly held task result is ready";return false;}
        if(api_->is_blocked()||now>=deadline_){finish("Completed task no longer eligible for consumption; pin released");return false;}
        try{
            if(!consumer(object_)){message_="Result consumer refused; completed task remains strongly held until bounded expiry";return false;}
        }catch(...){message_="Result consumer failed; completed task remains strongly held until bounded expiry";return false;}
        finish("Prepared task result consumed; strong pin released");return true;
    }
    void discard() { if(active_||pin_)finish("Prepared task result explicitly discarded; no apply claimed"); }
    void shutdown() { if(active_||pin_)finish("Script callback cleanup requested"); }
    bool active() const {return active_;}
    bool ready() const {return ready_;}
    bool expired() const {return expired_;}
    const std::string& message() const {return message_;}
    std::uint64_t object() const {return object_;}
private:
    const HostApi* api_{};bool active_{},ready_{},expired_{};std::uint32_t hold_ms_{};std::uint64_t object_{},pin_{},deadline_{},next_poll_{};Observer observer_;
    std::string message_{"No measured appearance script wrapper is enabled"};
    void finish(std::string message) {
        active_=ready_=false;const auto pin=pin_;observer_={};
        const int rc=pin?api_->script_object_unpin(pin):0;
        if(rc==0){pin_=0;object_=0;}
        message_=std::move(message);if(rc!=0)message_+="; unpin returned "+std::to_string(rc)+"; pin retained for script-thread cleanup retry";
    }
};
}
