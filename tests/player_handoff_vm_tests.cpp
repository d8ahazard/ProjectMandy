// Original invented callbacks only. No VM/game execution in this CPU fixture.
#include "../src/trainer/player_handoff_vm.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{},calls{};int behavior{},blocked{};
void check(bool good,const char* reason){++checks;if(!good)throw std::runtime_error(reason);}
int execute(std::uint32_t program,std::uint32_t offset,const std::uint64_t* args,std::uint32_t count,std::uint64_t* ret,std::uint32_t returns){
    ++calls;check(program==kPlayerHandoffProgram&&offset==0x40000&&count==6&&returns==1,"exact BOOL VM call shape");
    check(args[0]==5&&args[1]==11&&args[2]==12&&args[3]==0&&args[4]==0&&args[5]==1,"six cells preserve player, full GUID and original flags");
    if(behavior==1)return -2;
    if(behavior==2)throw std::runtime_error("uncertain submission");
    *ret=behavior==3?2:behavior==4?0:1;
    if(behavior==5)ret[-1]^=1;
    if(behavior==6)ret[1]^=1;
    if(behavior==7)const_cast<std::uint64_t*>(args)[-1]^=1;
    if(behavior==8)const_cast<std::uint64_t*>(args)[6]^=1;
    if(behavior==9)const_cast<std::uint64_t*>(args)[2]^=1;
    return 0;
}
HostApi host(){HostApi api{};api.size=sizeof(api);api.major=1;api.game_build=[](){return kPlayerHandoffBuild;};api.is_blocked=[](){return blocked;};api.script_function_call=&execute;return api;}
const std::array<std::uint64_t,6> args{5,11,12,0,0,1};
PlayerHandoffVmProfile profile(){return {true,123,0x100000,0x40000};}
PlayerHandoffVmValidator validator(){return [](auto p,auto o){return p==0x100000&&o==0x40000;};}
void generator(){
    const std::vector<std::uint8_t> expected{131,0,0x60,7,0,0,6,139,0,0xa0,0xce,0x4f,4,6,1,145,0};
    check(player_handoff_thunk(false)==expected,"six-cell synchronous wrapper has no Task-type instruction");
    const auto bytes=player_handoff_thunk(true);check(bytes.size()==17,"encoded BOOL wrapper has17bytes");
    constexpr std::array<std::uint8_t,8> key{0x85,0x94,0xa7,0xb6,0xc1,0xd0,0xe3,0xf2};
    for(auto [at,length]:std::array<std::pair<unsigned,unsigned>,4>{{{0,3},{3,4},{7,8},{15,2}}}){
        const auto opcode=static_cast<std::uint16_t>(bytes[at]|bytes[at+1]<<8);
        check(static_cast<std::uint16_t>(opcode*0x3315u)==static_cast<std::uint16_t>(expected[at]|expected[at+1]<<8),"encoded opcode roundtrip");
        for(unsigned i=2;i<length;++i)check(static_cast<std::uint8_t>((bytes[at+i]^key[i-2])*0x6du)==expected[at+i],"encoded argument roundtrip");
    }
}
void negative(){
    auto api=host();auto p=profile();const auto no=[&](auto a,auto q,auto cells,auto v){const auto prior=calls;check(invoke_player_handoff_vm(a,q,123,cells,v).state==PlayerHandoffVmState::NotSubmitted&&calls==prior,"failed preflight submits nothing");};
    no(nullptr,p,args,validator());p.verified=false;no(&api,p,args,validator());p=profile();p.process_token=124;no(&api,p,args,validator());p=profile();p.program_address=0;no(&api,p,args,validator());p=profile();p.code_offset=0;no(&api,p,args,validator());p=profile();p.code_offset=0x1000;no(&api,p,args,validator());p=profile();p.program_address=0x800000000000ull;no(&api,p,args,validator());p=profile();
    no(&api,p,args,PlayerHandoffVmValidator{});no(&api,p,args,PlayerHandoffVmValidator{[](auto,auto){return false;}});no(&api,p,args,PlayerHandoffVmValidator{[](auto,auto)->bool{throw 1;}});
    for(auto cell:{0u,1u,3u,4u,5u}){auto invalid=args;invalid[cell]=cell==0?256:cell==1?0:2;no(&api,p,invalid,validator());}
    api.major=2;no(&api,p,args,validator());api=host();api.size=160;no(&api,p,args,validator());api=host();api.script_function_call=nullptr;no(&api,p,args,validator());api=host();api.game_build=[](){return 1u;};no(&api,p,args,validator());api=host();blocked=1;no(&api,p,args,validator());blocked=0;
}
void outcomes(){
    const auto api=host();
    for(behavior=0;behavior<=9;++behavior){const auto prior=calls;const auto result=invoke_player_handoff_vm(&api,profile(),123,args,validator());check(calls==prior+1,"exactly one host call, never a direct fallback or retry");
        if(behavior==0||behavior==4)check(result.state==PlayerHandoffVmState::Returned&&result.value==(behavior==0),"strict boolean result is distinct from Task/object success");
        else check(result.state==PlayerHandoffVmState::Unknown,"failure, exception, invalid bool or corrupt boundary remains unknown");
        if(behavior>=5)check(!result.guards_intact,"all boundary/input corruption detected");
    }
}
}
int main(){try{generator();negative();outcomes();std::cout<<checks<<" player BOOL VM checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
