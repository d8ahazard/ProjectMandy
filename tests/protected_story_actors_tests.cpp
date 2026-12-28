#include "../src/trainer/protected_story_actors.hpp"
#include <cstring>
#include <iostream>
#include <map>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool v,const char* reason){++checks;if(!v)throw std::runtime_error(reason);}
Slots entity(Entity e){Slots s{};std::memcpy(s.data(),&e,sizeof(e));return s;}
struct N:NativePort {
    Entity lucia{11,101},jason{22,202},vehicle{33,303};
    std::uint64_t lucia_model{777},jason_model{888};unsigned reads{},writes{},pers_reads{};
    bool fault{},absent{},wrong_persona{},changing{},stale_actor{},signed_persona{},upper_persona{};
    bool available(std::string_view)const override{return true;}
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        if(fault)return {{},NativeCallState::Failed};return {call(name,args),NativeCallState::Returned};
    }
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        ++reads;const std::vector<std::uint64_t>a(args);Slots out{};
        if(name=="VI_GET_PERSISTENT_CHARACTER"){
            ++pers_reads;if(absent)return out;
            return entity({a[0]==0xd058819fu?1ull:2ull,changing?pers_reads:500ull});
        }
        if(name=="DOES_ENTITY_EXIST")out[0]=stale_actor?0:1;
        else if(name=="_IS_PERSISTENT_CHARACTER_VALID"||name=="IS_ENTITY_A_PED")out[0]=1;
        else if(name=="VI_GET_PERSCHAR_CHARACTER_HASH"){
            out[0]=wrong_persona?123:a[0]==1?0xd058819fu:0x072b3ff4u;
            if(signed_persona&&a[0]==1)out[0]|=0xffffffff00000000ull;
            if(upper_persona)out[0]|=0xabcdef1200000000ull;
        }
        else if(name=="_GET_PERSCHAR_PED_INDEX")return entity(a[0]==1?lucia:jason);
        else if(name=="GET_ENTITY_MODEL")out[0]=a[0]==lucia.lo?lucia_model:jason_model;
        else if(name=="GET_VEHICLE_PED_IS_USING")return entity(a[0]==jason.lo?vehicle:Entity{});
        else ++writes;
        return out;
    }
};
SandboxSubject target(Entity e,std::uint64_t process=9){return {e,1234,process,{}};}
void run(){
 N n;StoryProtectionProfile q{9,true};StoryPowerProtection g(n,[&]{return q;});
 check(story_protected_persona(0xd058819f)&&story_protected_persona(0x072b3ff4)&&!story_protected_persona(123),"exact story personas");
 check(!g.block_reason(target(n.jason)).empty(),"inactive Jason excluded even when not a player ped");
 check(!g.block_reason(target(n.lucia)).empty(),"Lucia excluded independent of appearance model");
 check(!g.block_reason(target(n.vehicle)).empty(),"Jason's occupied vehicle excluded");
 check(g.block_reason(target({99,999})).empty(),"ordinary NPC remains available");
 n.signed_persona=true;
 check(g.block_reason(target({99,999})).empty(),"signed 32-bit Lucia persona cannot block ordinary NPCs");
 check(!g.block_reason(target(n.lucia)).empty(),"signed 32-bit Lucia identity stays protected");n.signed_persona=false;
 n.upper_persona=true;
 check(g.block_reason(target({99,999})).empty(),"upper ABI-cell bits are not part of a 32-bit persona");
 check(!g.block_reason(target(n.jason)).empty(),"upper ABI-cell bits cannot remove Jason protection");n.upper_persona=false;
 n.lucia_model=991;n.jason_model=992;
 check(!g.block_reason(target(n.jason)).empty(),"appearance replacement cannot remove story protection");
 const auto old=n.jason;n.jason={23,203};
 check(!g.block_reason(target(old)).empty(),"previously observed story body remains protected after registry changes");
 check(g.block_reason(target({old.lo,old.hi+1})).empty(),"different entity generation is not the old actor");
 q.retained_actor={44,404};q.retained_process=9;
 check(!g.block_reason(target(q.retained_actor)).empty(),"animal owner body explicitly retained");
 q.retained_actor={};q.retained_process=0;
 check(!g.block_reason(target({44,404})).empty(),"retained story body stays protected after later transform result");
 q.process=10;
 check(g.block_reason(target({44,404},10)).empty(),"old process denial handles are not carried forward");
 q.qualified=false;check(!g.block_reason(target({99,999},10)).empty(),"missing qualification refuses effects");q.qualified=true;
 check(!g.block_reason(target({99,999},9)).empty(),"process mismatch refused");
 n.fault=true;check(!g.block_reason(target({99,999},10)).empty(),"failed checked read cannot masquerade as absent story actor");
 check(g.last_failure().find("VI_GET_PERSISTENT_CHARACTER")!=std::string::npos,"read failure identifies its exact native for diagnostics");n.fault=false;
 n.wrong_persona=true;check(!g.block_reason(target({99,999},10)).empty(),"wrong persistent persona refused");n.wrong_persona=false;
 n.changing=true;check(!g.block_reason(target({99,999},10)).empty(),"changing generation refused");n.changing=false;
 n.stale_actor=true;
 check(g.block_reason(target({99,999},10)).empty(),"retired canonical body is known absent and does not block unrelated powers");
 check(!g.block_reason(target(n.jason,10)).empty(),"retired full GUID remains protected without actor getters");
 n.absent=true;check(g.block_reason(target({99,999},10)).empty(),"genuinely absent reference permits ordinary targets");
 check(n.writes==0,"protection performs no gameplay mutations");
}
}
int main(){try{run();std::cout<<checks<<" story-protection checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
