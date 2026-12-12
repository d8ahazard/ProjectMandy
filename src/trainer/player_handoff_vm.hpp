// Original synchronous VM adapter. No Task object, game bytecode or assets.
#pragma once
#include "host_abi.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace mandy {
inline constexpr std::uint32_t kPlayerHandoffProgram=0x48391b87;
inline constexpr std::uint32_t kPlayerHandoffNativeRva=0x44fcea0;
inline constexpr std::uint32_t kPlayerHandoffBuild=1794606036;

inline std::vector<std::uint8_t> player_handoff_thunk(bool encoded){
    std::vector<std::uint8_t> out;out.reserve(17);
    std::uint16_t inverse=1;
    for(unsigned i=0;i<16;++i)inverse=static_cast<std::uint16_t>(inverse*(2u-0x3315u*inverse));
    const auto emit=[&](std::uint16_t operation,std::initializer_list<std::uint8_t> operand){
        const auto op=encoded?static_cast<std::uint16_t>(operation*inverse):operation;
        out.push_back(static_cast<std::uint8_t>(op));out.push_back(static_cast<std::uint8_t>(op>>8));
        constexpr std::array<std::uint8_t,8> keys{0x85,0x94,0xa7,0xb6,0xc1,0xd0,0xe3,0xf2};unsigned i=0;
        for(auto byte:operand){out.push_back(encoded?static_cast<std::uint8_t>(static_cast<std::uint8_t>(byte*0x65u)^keys[i]):byte);++i;}
    };
    emit(131,{0x60});                      // six caller cells, zero locals
    emit(7,{0,6});                         // copy all six cells, not one four-cell block
    emit(139,{0xa0,0xce,0x4f,0x04,6,1});  // original six-cell native, one BOOL result
    emit(145,{});                          // return BOOL; never a managed Task
    return out;
}

struct PlayerHandoffVmProfile {
    bool verified{};
    std::uint64_t process_token{},program_address{};
    std::uint32_t code_offset{};
};
enum class PlayerHandoffVmState {NotSubmitted,Returned,Unknown};
struct PlayerHandoffVmResult {
    PlayerHandoffVmState state{PlayerHandoffVmState::NotSubmitted};
    bool value{};int host_result{};
    bool guards_intact{true};
};
using PlayerHandoffVmValidator=std::function<bool(std::uint64_t,std::uint32_t)>;

// Call only on the host script callback. Validation rechecks the host-owned
// immutable arena against this exact linked program immediately before entry.
// Once submitted, any nonzero return, exception or altered guard is UNKNOWN,
// with no direct native fallback and no Task/pin/observer interpretation.
inline PlayerHandoffVmResult invoke_player_handoff_vm(const HostApi* api,
    const PlayerHandoffVmProfile& profile,std::uint64_t expected_process,
    const std::array<std::uint64_t,6>& arguments,const PlayerHandoffVmValidator& validate){
    PlayerHandoffVmResult result;
    if(!profile.verified||!expected_process||profile.process_token!=expected_process
       ||profile.program_address<0x10000||profile.program_address>=0x800000000000ull||profile.code_offset<=0x30528||!host_script_call_available(api)
       ||!api->is_blocked||!api->game_build||api->is_blocked()||api->game_build()!=kPlayerHandoffBuild
       ||arguments[0]>255||!arguments[1]||arguments[3]>1||arguments[4]>1||arguments[5]>1||!validate)return result;
    try{if(!validate(profile.program_address,profile.code_offset))return result;}
    catch(...){return result;}
    // Arrays make both guard cells part of their owning allocation, including
    // in synthetic callbacks that intentionally corrupt a boundary.
    constexpr std::uint64_t guard=0x504d564d48414e44ull;
    std::array<std::uint64_t,8> input{guard,arguments[0],arguments[1],arguments[2],arguments[3],arguments[4],arguments[5],~guard};
    const auto original=input;
    std::array<std::uint64_t,3> output{guard,0xfeedfacecafebeefull,~guard};
    result.state=PlayerHandoffVmState::Unknown;
    try{result.host_result=api->script_function_call(kPlayerHandoffProgram,profile.code_offset,input.data()+1,6,output.data()+1,1);}
    catch(...){return result;}
    result.guards_intact=input==original&&output.front()==guard&&output.back()==~guard;
    if(result.host_result||!result.guards_intact||output[1]>1)return result;
    result.state=PlayerHandoffVmState::Returned;result.value=output[1]!=0;return result;
}
}
