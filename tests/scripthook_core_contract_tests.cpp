// Original synthetic CPU checks; no game data, threads, natives or VM bytecode.
#include "../src/features/thunk_arena_policy.hpp"
#include "../src/trainer/host_abi.hpp"
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
unsigned checks{};
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
int context_enter(std::uint32_t){return 0;}
int nothing(){return 0;}
int pin(std::uint64_t,std::uint64_t*){return 0;}
int unpin(std::uint64_t){return 0;}
int task(std::uint64_t,std::uint64_t,const std::uint64_t*,std::uint32_t,std::uint64_t*){return 0;}
int completed(std::uint64_t,std::int32_t*){return 0;}
void api_tests(){
    using namespace mandy;
    HostApi api{};api.major=1;api.size=184;api.script_object_pin=pin;api.script_object_unpin=unpin;
    api.script_context_enter=context_enter;api.script_context_leave=nothing;
    api.script_native_task=task;api.script_task_is_completed=completed;api.script_owner_tick=nothing;
    check(host_strong_pins_available(&api),"old pin contract remains unchanged");
    check(!host_script_context_available(&api)&&!host_native_task_available(&api)&&!host_owner_tick_available(&api),"old core must not acquire later capabilities from adjacent memory");
    api.size=224;check(!host_script_context_available(&api),"both context slots must exist");
    api.size=232;check(host_script_context_available(&api)&&!host_native_task_available(&api),"context-only append is accepted without task access");
    api.size=240;check(!host_native_task_available(&api),"task completion slot must exist");
    api.size=248;check(host_native_task_available(&api)&&!host_owner_tick_available(&api),"complete1.9 contract does not imply1.10 owner ticks");
    api.size=256;check(host_owner_tick_available(&api),"optional owner-tick capability can be detected");
    api.script_object_pin=nullptr;check(!host_native_task_available(&api),"async initiation without strong pin support is unavailable");
    api.script_context_leave=nullptr;check(!host_script_context_available(&api),"null context exit is unavailable");
    api.major=2;check(!host_owner_tick_available(&api),"a different major ABI is refused");
    check(!host_script_context_available(nullptr)&&!host_native_task_available(nullptr)&&!host_owner_tick_available(nullptr),"null host remains unavailable");
}
void arena_tests(){
    using namespace pm::features;
    std::array<unsigned char,4096> expected{},empty{},changed{};expected[0]=7;expected[64]=9;
    check(classify_thunk_arena(expected,expected,expected,false)==ThunkArenaState::Unchanged,"matching tail reuses wrappers");
    check(classify_thunk_arena(empty,empty,expected,false)==ThunkArenaState::ClearedTail,"fully zero same-address tail can be reinstalled");
    check(classify_thunk_arena(empty,empty,expected,true)==ThunkArenaState::Refused,"owned allocation reset is not a game-program reload");
    changed[64]=9;check(classify_thunk_arena(changed,changed,expected,false)==ThunkArenaState::Refused,"partly reset tail is not zero");
    changed=expected;changed[300]=1;check(classify_thunk_arena(changed,changed,expected,false)==ThunkArenaState::Refused,"foreign nonzero page byte remains protected");
    check(classify_thunk_arena(empty,expected,expected,false)==ThunkArenaState::Refused,"changing snapshots cannot authorize writes");
    check(classify_thunk_arena(empty,empty,empty,false)==ThunkArenaState::Unchanged,"fresh zero arena has no cached lease to invalidate");
    check(classify_thunk_arena({},empty,expected,false)==ThunkArenaState::Refused,"empty or mismatched observation extents refuse");
}
}
int main(){try{api_tests();arena_tests();std::cout<<checks<<" ScriptHook core contract checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
