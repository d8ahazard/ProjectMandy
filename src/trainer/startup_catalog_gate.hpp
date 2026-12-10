// A display-readiness gate only. Never grants native or gameplay authority.
#pragma once
#include "json.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace mandy {
enum class StartupCatalogGate { Pending, Ready, Failed };
inline bool startup_catalog_nonce(std::string_view nonce) {
    return nonce.size()==32&&std::all_of(nonce.begin(),nonce.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline StartupCatalogGate startup_catalog_gate(std::string_view raw,std::uint32_t pid,std::string_view nonce,std::string_view expected_state="continue") {
    if(!pid||!startup_catalog_nonce(nonce))return StartupCatalogGate::Failed;
    if(raw.empty())return StartupCatalogGate::Pending;
    try {
        const auto value=json::parse(raw,4096);
        const auto* schema=value.get("schema");const auto* version=value.get("version");
        const auto* owner=value.get("pid");const auto* token=value.get("nonce");const auto* state=value.get("state");
        if(!schema||schema->text()!="ProjectMandy.MetadataPreparation"||!version||version->number(-1)!=1||
            !owner||owner->number(-1)!=pid||!token||token->text()!=nonce||!state)return StartupCatalogGate::Failed;
        return state->text()==expected_state?StartupCatalogGate::Ready:StartupCatalogGate::Failed;
    }catch(...){return StartupCatalogGate::Failed;}
}

// Callbacks own no TrainerModel or process state. The small lock also makes
// release and a simultaneous key-down one ordered operation, without losing a
// queued F4 or replaying a held power key after preparation completes.
class StartupCatalogInputGate {
public:
    void prepare(bool required){std::lock_guard lock(mutex_);held_.fill(false);blocked_.store(required,std::memory_order_release);open_queued_=pad_neutral_required_=false;}
    bool blocked()const{return blocked_.load(std::memory_order_acquire);}
    bool keyboard(std::uint32_t key,bool down){
        std::lock_guard lock(mutex_);
        if(blocked_.load(std::memory_order_relaxed)){
            if(key==0x73&&down)open_queued_=true;
            if(key<held_.size())held_[key]=down;
            return true;
        }
        if(key<held_.size()&&held_[key]){if(!down)held_[key]=false;return true;}
        return false;
    }
    bool pads(const std::array<std::uint32_t,4>& buttons){
        std::lock_guard lock(mutex_);const bool pressed=std::any_of(buttons.begin(),buttons.end(),[](auto value){return value!=0;});
        if(blocked_.load(std::memory_order_relaxed)){pad_neutral_required_|=pressed;return true;}
        if(pad_neutral_required_){if(!pressed)pad_neutral_required_=false;return true;}
        return false;
    }
    bool release(){std::lock_guard lock(mutex_);blocked_.store(false,std::memory_order_release);const bool open=open_queued_;open_queued_=false;return open;}
private:
    std::atomic<bool> blocked_{};std::mutex mutex_;std::array<bool,256> held_{};
    bool open_queued_{},pad_neutral_required_{};
};
}
