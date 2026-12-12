// SPDX-License-Identifier: GPL-3.0-or-later
// Original bounded door service. Door predicates/call semantics corroborated by
// AvixWinner/open-all-interiors; no location tables or story flags are used.
#pragma once
#include "host_abi.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
namespace mandy {
struct NearbyDoorProfile {std::uint64_t process{};bool verified{};};
class NearbyDoors {
public:
    NearbyDoors(NativePort& port,std::function<NearbyDoorProfile()> profile):port_(port),profile_(std::move(profile)){}
    bool enabled()const{return enabled_;}
    const std::string& message()const{return message_;}
    bool enable(bool value){
        if(!value){enabled_=false;release();message_="Nearby-door opening off; previously opened doors follow the game's normal state";return true;}
        if(!ready()){message_="Nearby-door contracts are not qualified for this process";return false;}
        enabled_=true;next_=0;message_="Nearby-door opening on (6 m); existing doors only";return true;
    }
    // Called only on the owning gameplay callback. No work while disabled;
    // menus/focus suspension discard the itemset rather than retain stale doors.
    void advance(std::uint64_t now,bool allowed){
        if(!enabled_)return;
        if(!allowed){release();return;}
        if(now<next_)return;
        try{
            const auto q=profile_();
            if(!ready()||(process_&&q.process!=process_)){enabled_=false;release();message_="Nearby-door opening stopped after qualification/process changed";return;}
            process_=q.process;
            auto actor=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(!actor||!exists(actor)){release();return;}
            if(set_&&!same(actor,actor_))release();
            actor_=actor;const auto origin=position(actor);
            if(!finite(origin)){release();return;}
            if(!set_){
                set_=port_.call("CREATE_ITEMSET",{1})[0];
                if(!set_||!port_.call("IS_ITEMSET_VALID",{set_})[0]){set_=0;enabled_=false;message_="Nearby-door scan could not create an itemset";return;}
                port_.call("_CLEAR_ITEMSET",{set_});
                port_.call("_GET_ENTITIES_NEAR_POINT",{xy_slot(origin),fslot(origin.z),fslot(6.f),set_,3});
                const auto count=port_.call("GET_ITEMSET_SIZE",{set_})[0];
                count_=static_cast<unsigned>(std::min<std::uint64_t>(count,256));index_=0;partial_=count>256;
                opened_=0;observed_=0;
            }
            // At most eight candidates and two door mutations per callback.
            unsigned doors=0;
            for(unsigned work=0;index_<count_&&work<8&&doors<2;++work){
                const auto item=port_.call("GET_INDEXED_ITEM_IN_ITEMSET",{index_++,set_})[0];
                if(!item)continue;
                const auto entity=slot_value<Entity>(port_.call("_GET_ENTITY_FROM_ITEM",{item}));
                if(!eligible(entity,origin))continue;
                const auto door=call(kDoor,{entity.lo,entity.hi})[0];if(!door)continue;
                const auto ratio=float_value(call(kRatio,{door})[0]);
                if(!std::isfinite(ratio))continue;
                ++observed_;if(std::abs(ratio)>=.5f){++opened_;continue;}
                // Revalidate the original actor, GUID, predicates and handle
                // immediately before mutation; handles are never cached.
                if(!same(actor_,slot_value<Entity>(port_.call("PLAYER_PED_ID",{})))||!eligible(entity,position(actor_))||call(kDoor,{entity.lo,entity.hi})[0]!=door)continue;
                ++doors;
                call(kUnlock,{door,0});
                call(kOpen,{door,fslot(ratio<0?-1.f:1.f),0,1});
            }
            if(index_>=count_){
                message_="Nearby doors: "+std::to_string(opened_)+" open / "+std::to_string(observed_)+" observed"+(partial_?" (scan capped)":"");
                release();next_=now+1000;
            }else next_=now+50;
        }catch(...){enabled_=false;release();message_="Nearby-door call failed; service stopped without retrying that operation";}
    }
private:
    static constexpr std::uint64_t kProp=0xB462B7D1CCF5FD3Eull,kDoor=0x00D31BCE46639701ull,
        kUnlock=0x1DE879FD25AF2169ull,kOpen=0xD86113579EC79365ull,kRatio=0x568293CB26F4DBBCull;
    NativePort& port_;std::function<NearbyDoorProfile()> profile_;bool enabled_{},partial_{};
    std::uint64_t set_{},process_{},next_{};Entity actor_{};unsigned count_{},index_{},observed_{},opened_{};
    std::string message_{"Nearby-door opening off"};
    static bool same(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}
    static bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
    Slots call(std::uint64_t hash,std::initializer_list<std::uint64_t> args){return port_.call_hash(hash,{args.begin(),args.size()});}
    bool exists(Entity e){return e&&port_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0];}
    Vec3 position(Entity e){return slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{e.lo,e.hi,1}));}
    bool eligible(Entity e,Vec3 origin){
        if(!finite(origin)||!exists(e)||same(e,actor_)||!port_.call("IS_ENTITY_AN_OBJECT",{e.lo,e.hi})[0]||port_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{e.lo,e.hi})[0])return false;
        const auto at=position(e);const float x=at.x-origin.x,y=at.y-origin.y,z=at.z-origin.z;
        return finite(at)&&x*x+y*y+z*z<=36.f&&(call(kProp,{e.lo,e.hi})[0]&255);
    }
    bool ready()const{
        const auto q=profile_?profile_():NearbyDoorProfile{};if(!q.process||!q.verified)return false;
        for(auto hash:{kProp,kDoor,kUnlock,kOpen,kRatio})if(!port_.available_hash(hash))return false;
        for(auto name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_COORDS","IS_ENTITY_AN_OBJECT","NETWORK_GET_ENTITY_IS_NETWORKED","CREATE_ITEMSET","DESTROY_ITEMSET","IS_ITEMSET_VALID","_CLEAR_ITEMSET","_GET_ENTITIES_NEAR_POINT","GET_ITEMSET_SIZE","GET_INDEXED_ITEM_IN_ITEMSET","_GET_ENTITY_FROM_ITEM"})if(!port_.available(name))return false;
        return true;
    }
    void release(){const auto owned=std::exchange(set_,0);count_=index_=0;if(owned)try{port_.call("DESTROY_ITEMSET",{owned});}catch(...){} }
};
}
