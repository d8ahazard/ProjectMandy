// SPDX-License-Identifier: GPL-3.0-or-later
// Original fixed ABI and once-only client for the native player-update stage.
#pragma once
#include "host_abi.hpp"
#include <cstdint>
#include <atomic>
#include <limits>
#include <functional>
#include <optional>
#include <type_traits>
namespace mandy {
enum class PlayerHandoffScheduleState:std::uint32_t {Pending=1,Executing=2,Returned=3,Refused=4,Unknown=5};
struct PlayerHandoffScheduleRequest {
    std::uint32_t size{sizeof(PlayerHandoffScheduleRequest)},version{1};
    std::uint64_t process_token{},correlation{};
    Entity expected_actor{};std::uint64_t expected_model{};
    std::uint32_t expected_index{},expected_persona{};
    Entity target{};std::uint64_t target_model{};
    std::uint32_t flags[3]{};
    // Zero: new owned candidate (strict <=0.5m fresh pose at dispatch).
    // Canonical story hash: return to that existing registered story body.
    std::uint32_t target_persona{};
};
struct PlayerHandoffScheduleReceipt {
    std::uint32_t size{sizeof(PlayerHandoffScheduleReceipt)},version{1};
    PlayerHandoffScheduleState state{PlayerHandoffScheduleState::Unknown};std::uint32_t reason{};
    std::uint64_t process_token{},correlation{};
    std::uint32_t value{},reserved{};
};
static_assert(sizeof(PlayerHandoffScheduleRequest)==96&&sizeof(PlayerHandoffScheduleReceipt)==40);
static_assert(std::is_standard_layout_v<PlayerHandoffScheduleRequest>&&std::is_trivially_copyable_v<PlayerHandoffScheduleRequest>);
static_assert(offsetof(PlayerHandoffScheduleRequest,target)==56&&offsetof(PlayerHandoffScheduleRequest,flags)==80&&offsetof(PlayerHandoffScheduleRequest,target_persona)==92);
inline std::uint64_t next_player_handoff_correlation(std::uint64_t clock){
    static std::atomic<std::uint64_t> last{};auto previous=last.load(std::memory_order_relaxed);
    for(;;){if(previous==std::numeric_limits<std::uint64_t>::max())return 0;const auto next=clock>previous?clock:previous+1;
        if(last.compare_exchange_weak(previous,next,std::memory_order_relaxed))return next;}
}
struct PlayerHandoffScheduleTransport {
    std::function<bool()> ready;
    std::function<std::optional<PlayerHandoffScheduleReceipt>(const PlayerHandoffScheduleRequest&)> submit;
    std::function<std::optional<PlayerHandoffScheduleReceipt>(std::uint64_t,std::uint64_t)> poll;
};
class PlayerHandoffScheduleClient {
public:
    explicit PlayerHandoffScheduleClient(PlayerHandoffScheduleTransport transport={}):transport_(std::move(transport)){}
    bool ready()const{try{return transport_.ready&&transport_.ready()&&transport_.submit&&transport_.poll;}catch(...){return false;}}
    const PlayerHandoffScheduleReceipt& receipt()const{return receipt_;}
    bool pending()const{return active_&&receipt_.state!=PlayerHandoffScheduleState::Returned&&receipt_.state!=PlayerHandoffScheduleState::Refused;}
    bool submit(const PlayerHandoffScheduleRequest& request){
        if(pending()||!ready()||!valid(request)||request.correlation<=last_correlation_)return false;
        request_=request;last_correlation_=request.correlation;active_=true;
        receipt_={};receipt_.process_token=request.process_token;receipt_.correlation=request.correlation;
        // Unknown BEFORE the boundary: a missing/malformed reply never permits
        // resending the operation, regardless of elapsed time or cancellation.
        try{accept(transport_.submit(request_));}catch(...){}
        return true;
    }
    void poll(){if(!pending()||!transport_.poll)return;try{accept(transport_.poll(request_.process_token,request_.correlation));}catch(...){}}
private:
    PlayerHandoffScheduleTransport transport_;PlayerHandoffScheduleRequest request_{};PlayerHandoffScheduleReceipt receipt_{};
    bool active_{};std::uint64_t last_correlation_{};
    static bool valid(const PlayerHandoffScheduleRequest& r){return r.size==sizeof(r)&&r.version==1&&r.process_token&&r.correlation&&r.expected_actor&&r.target&&r.expected_model&&r.target_model&&r.expected_index<=255&&r.flags[0]<=1&&r.flags[1]<=1&&r.flags[2]<=1&&(r.target_persona==0||r.target_persona==0xd058819fu||r.target_persona==0x072b3ff4u);}
    void accept(const std::optional<PlayerHandoffScheduleReceipt>& value){
        if(!value)return;const auto& r=*value;
        if(r.size!=sizeof(r)||r.version!=1||r.reserved||r.process_token!=request_.process_token||r.correlation!=request_.correlation)return;
        switch(r.state){case PlayerHandoffScheduleState::Pending:case PlayerHandoffScheduleState::Executing:case PlayerHandoffScheduleState::Refused:case PlayerHandoffScheduleState::Unknown:break;
            case PlayerHandoffScheduleState::Returned:if(r.value>1)return;break;default:return;}
        receipt_=r;
    }
};
using PlayerHandoffScheduleSubmit=std::uint32_t(*)(const PlayerHandoffScheduleRequest*,PlayerHandoffScheduleReceipt*);
using PlayerHandoffSchedulePoll=std::uint32_t(*)(std::uint64_t,std::uint64_t,PlayerHandoffScheduleReceipt*);
using PlayerHandoffScheduleCapability=std::uint32_t(*)();
}
