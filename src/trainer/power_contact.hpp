// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "host_abi.hpp"
#include <functional>
#include <string>
namespace mandy {
struct PowerContactProfile {std::uint64_t process{};bool verified{};};
// One small, player-attributed contact after a successfully submitted grab, throw or blast.
// The game's damage system decides reactions/crime. No fabricated wanted stars,
// global relationship changes, repeated damage or calls to REPORT_CRIME.
class PowerContact {
public:
    PowerContact(NativePort& port,std::function<PowerContactProfile()> profile):port_(port),profile_(std::move(profile)){}
    const std::string& message()const{return message_;}
    void submit(Entity target,std::uint64_t model,std::uint64_t process){
        try{
            const auto q=profile_?profile_():PowerContactProfile{};
            if(!q.verified||!q.process||q.process!=process)return;
            for(auto name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","IS_ENTITY_A_PED","IS_PED_A_PLAYER","NETWORK_GET_ENTITY_IS_NETWORKED","GET_ENTITY_HEALTH","APPLY_DAMAGE_TO_PED"})if(!port_.available(name))return;
            const auto source=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(!source||!target||same(source,target)||!exists(source)||!exists(target))return;
            if(port_.call("GET_ENTITY_MODEL",{target.lo,target.hi})[0]!=model||!port_.call("IS_ENTITY_A_PED",{target.lo,target.hi})[0]||port_.call("IS_PED_A_PLAYER",{target.lo,target.hi})[0]||port_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{target.lo,target.hi})[0])return;
            const auto health=port_.call("GET_ENTITY_HEALTH",{target.lo,target.hi})[0];if(!health||health>100000)return;
            if(!same(source,slot_value<Entity>(port_.call("PLAYER_PED_ID",{}))))return;
            // Reviewed wrapper consumes victim GUID2, integer damage/component,
            // attacker GUID2, bool and damage cause. Component/cause -1 take
            // the engine's explicit no-component/default-cause branches.
            message_="Player-attributed power contact submitted; reaction/crime unconfirmed";
            port_.call("APPLY_DAMAGE_TO_PED",{target.lo,target.hi,1,0xffffffffu,source.lo,source.hi,0,0xffffffffu});
            if(exists(target)&&port_.call("GET_ENTITY_MODEL",{target.lo,target.hi})[0]==model&&port_.call("GET_ENTITY_HEALTH",{target.lo,target.hi})[0]<health)
                message_="Power contact reduced NPC health; game reaction/crime remains separately observed";
        }catch(...){message_="Power contact outcome uncertain; damage was not repeated";}
    }
private:
    NativePort& port_;std::function<PowerContactProfile()> profile_;std::string message_{"No attributed power contact"};
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    bool exists(Entity e){return (port_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255)!=0;}
};
}
