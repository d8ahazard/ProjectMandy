// SPDX-License-Identifier: GPL-3.0-or-later
// One owner-thread sample per private diagnostic request. No tasks, crime
// reports, changes to the world, or persistent authority over an entity.
#pragma once
#include "host_abi.hpp"
#include "json.hpp"
#include "catalogue_features.hpp"
#include <algorithm>
#include <stdexcept>

namespace mandy {
class PoliceObservation {
    friend class PoliceResponse;
    friend class HeatTransfer;
    using Value=json::Value;
    static constexpr int capacity=600, page_size=32, nearby_limit=8;
    static constexpr float radius=120.f;
    struct Actor { Entity ref; std::uint64_t model; Vec3 at; float distance2; };
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    static std::string key(Entity e){return std::to_string(e.lo)+":"+std::to_string(e.hi);}
    struct Reader {
        NativePort& port;
        Slots read(const char* name,std::initializer_list<std::uint64_t> args)const {
            const auto reply=port.checked_call(name,args);
            if(reply.state!=NativeCallState::Returned)
                throw std::runtime_error(std::string("Police study read unavailable: ")+name);
            return reply.values;
        }
        std::uint64_t scalar(const char* name,Entity e)const{return read(name,{e.lo,e.hi})[0];}
        bool flag(const char* name,Entity e)const{return (scalar(name,e)&255)!=0;}
        Entity player()const{return slot_value<Entity>(read("PLAYER_PED_ID",{}));}
        bool local(Entity e)const {
            return e.lo&&flag("DOES_ENTITY_EXIST",e)&&!flag("NETWORK_GET_ENTITY_IS_NETWORKED",e);
        }
        bool ped(Entity e)const {
            if(!local(e)||!flag("IS_ENTITY_A_PED",e))return false;
            const auto health=scalar("GET_ENTITY_HEALTH",e);
            return health>0&&health<=100000;
        }
        Actor actor(Entity e,Vec3 origin)const {
            const auto p=slot_value<Vec3>(read("GET_ENTITY_COORDS",{e.lo,e.hi,1}));
            const auto model=scalar("GET_ENTITY_MODEL",e);
            const auto x=p.x-origin.x,y=p.y-origin.y,z=p.z-origin.z;
            const auto d=x*x+y*y+z*z;
            if(!model||!std::isfinite(d))throw std::runtime_error("Invalid police study participant");
            return {e,model,p,d};
        }
        void validate(const Actor& a)const {
            if(!ped(a.ref)||scalar("GET_ENTITY_MODEL",a.ref)!=a.model)
                throw std::runtime_error("Police study participant changed");
        }
        Entity vehicle(Entity e)const {
            return slot_value<Entity>(read("GET_VEHICLE_PED_IS_USING",{e.lo,e.hi,0}));
        }
        Value transport(Entity e)const {
            const auto car=vehicle(e);
            if(!car)return {};
            if(!local(car)||!flag("IS_ENTITY_A_VEHICLE",car))
                throw std::runtime_error("Police study vehicle unavailable");
            const auto driver=slot_value<Entity>(read("GET_DRIVER_OF_VEHICLE",{car.lo,car.hi}));
            if(!same(vehicle(e),car)||!local(car)||
               !same(driver,slot_value<Entity>(read("GET_DRIVER_OF_VEHICLE",{car.lo,car.hi}))))
                throw std::runtime_error("Police study seat changed");
            return Value::Object{{"id",key(car)},{"driver",driver?Value(key(driver)):Value{}},
                                 {"mission",flag("IS_ENTITY_A_MISSION_ENTITY",car)}};
        }
        Value observe(const Actor& a,const std::vector<Actor>& actors,bool wanted_qualified)const {
            const auto e=a.ref;
            validate(a);
            // The incident lookup returns a sign-extended int. The count is
            // an unsigned byte. Both default when the component is absent.
            const auto incident=std::bit_cast<std::int64_t>(read("_0xC6083B9EAAA46238",{e.lo,e.hi,0,0})[0]);
            const auto count=scalar("_0x6CD3654A4EA32D06",e);
            if(incident<INT32_MIN||incident>INT32_MAX||count>255)
                throw std::runtime_error("Unexpected police study result width");
            // Only compare the local player and nearby actors. Damage can
            // persist after an encounter. Do not clear the game's history.
            Value melee,from_player,to_player;
            if(a.distance2<=100.f){
                const auto target=slot_value<Entity>(read("GET_MELEE_TARGET_FOR_PED",{e.lo,e.hi}));
                if(target&&!same(target,e)){
                    for(const auto& b:actors)if(same(b.ref,target))melee=key(target);
                }
                const auto player=actors.front().ref;
                if(!same(player,e)){
                    from_player=(read("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY",{e.lo,e.hi,player.lo,player.hi,0,0})[0]&255)!=0;
                    to_player=(read("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY",{player.lo,player.hi,e.lo,e.hi,0,0})[0]&255)!=0;
                }
            }
            Value::Array pairs;
            for(const auto& other:actors){
                const auto t=other.ref;
                if(!same(e,t)&&read("_0x85BB783A449A3082",{e.lo,e.hi,t.lo,t.hi,0})[0])
                    pairs.emplace_back(key(t));
            }
            return Value::Object{{"id",key(e)},{"model",std::to_string(a.model)},
                {"xyz",Value::Array{a.at.x,a.at.y,a.at.z}},{"mission",flag("IS_ENTITY_A_MISSION_ENTITY",e)},
                {"vehicle",transport(e)},{"shooting_signal",flag("IS_PED_SHOOTING",e)},
                {"wanted_raw",wanted_qualified?Value(static_cast<double>(scalar("GET_PLAYER_WANTED_LEVEL",e))):Value{}},
                {"melee_target",melee},{"damage_from_player",from_player},{"damage_to_player",to_player},
                {"health",static_cast<double>(scalar("GET_ENTITY_HEALTH",e))},
                {"incident_raw",static_cast<int>(incident)},{"pursuers_raw",static_cast<int>(count)},
                {"awareness_signal",flag("_0xCCDE4ED762A365A5",e)},{"aim_candidates",std::move(pairs)}};
        }
    };
public:
    const Value& snapshot()const{return snapshot_;}
    const std::string& message()const{return message_;}
    template<class Toggle>
    bool capture(NativePort& port,const HostApi* api,const FeatureQualification& q,
                 std::uint64_t now,bool allowed,Toggle enabled){
        snapshot_={};actors_.clear();
        if(!allowed||!api||api->major!=1||api->size<kBaseHostApiSize||!api->world_get_all||
           !api->game_build||api->game_build()!=1794606036||!api->is_blocked||api->is_blocked()||
           !q.native_profile_verified||!q.police_observation_verified||!port.checked_calls_available())
            return fail("Police study requires private diagnostics, closed menus and qualified native reads");
        if(now<next_)return fail("Police study sampling is limited to five requests per second");
        next_=now+200;
        for(auto id:{"wanted.never","wanted.lock","player.policeignore","player.everyoneignore",
                     "world.nocops","world.keepclear","player.god","player.autoheal","player.invisible",
                     "player.animal.intimidation","vehicle.god","world.controls.traffic.enabled",
                     "world.controls.peds.enabled","world.controls.ambient.enabled"})
            if(enabled(id))return fail(std::string("Police study conflicts with ")+id);
        try{
            const Reader reader{port};
            const auto player=reader.player();
            if(!reader.ped(player))return fail("Police study requires a local live player");
            const auto subject=reader.actor(player,{});
            const auto wanted=reader.scalar("GET_PLAYER_WANTED_LEVEL",player);
            if(wanted>6)return fail("Invalid player wanted level");
            std::array<Entity,capacity+1> refs{};
            const Entity sentinel{0x72747a618834341full,0x3453511527d177cfull};
            refs[capacity]=sentinel;
            const int total=api->world_get_all(0,refs.data(),capacity);
            if(total<0||!same(refs[capacity],sentinel))return fail("Police study world scan failed");
            const int count=std::min(total,capacity);
            std::vector<Actor> nearby;
            // Continuity is just a hint. Only full references enumerated
            // again this request may be inspected, including retained actors.
            auto consider=[&](Entity e){
                if(same(e,player)||std::any_of(nearby.begin(),nearby.end(),[&](const Actor& a){return same(a.ref,e);}))return;
                if(!reader.ped(e)||reader.flag("IS_PED_A_PLAYER",e))return;
                const auto a=reader.actor(e,subject.at);
                if(a.distance2<=radius*radius)nearby.push_back(a);
            };
            if(same(previous_,player)&&now-last_<=2000){
                for(auto e:retained_)
                    if(std::any_of(refs.begin(),refs.begin()+count,[&](Entity other){return same(e,other);}))consider(e);
            }else cursor_=0;
            const auto start=count?cursor_%count:0;
            for(int i=0;i<std::min(count,page_size);++i)consider(refs[(start+i)%count]);
            std::stable_sort(nearby.begin(),nearby.end(),[](const Actor& a,const Actor& b){return a.distance2<b.distance2;});
            const bool limited=nearby.size()>nearby_limit;
            if(limited)nearby.resize(nearby_limit);
            nearby.insert(nearby.begin(),subject);
            Value::Array observations;
            for(const auto& a:nearby)observations.emplace_back(reader.observe(a,nearby,q.power_crime_verified));
            for(const auto& a:nearby)reader.validate(a);
            if(api->is_blocked()||!same(player,reader.player()))return fail("Player changed during police study");
            snapshot_=Value::Object{{"schema",1},{"tick_ms",static_cast<double>(now)},{"player",key(player)},
                {"wanted",static_cast<int>(wanted)},{"world_count",total},{"page_start",start},
                {"partial",total>=capacity||count>page_size||limited},{"actors",std::move(observations)}};
            retained_.clear();
            for(const auto& a:nearby)if(!same(player,a.ref))retained_.push_back(a.ref);
            cursor_=count>page_size?(start+page_size)%count:0;
            actors_=nearby;previous_=player;last_=now;
            message_="Captured signals only. Officer identity, incidents and pursuit need visual confirmation";
            return true;
        }catch(const std::exception& e){return fail(e.what());}
    }
private:
    bool fail(std::string reason){message_=std::move(reason);snapshot_={};retained_.clear();return false;}
    Value snapshot_;
    std::vector<Actor> actors_;
    std::string message_;
    std::vector<Entity> retained_;
    Entity previous_{};
    int cursor_{};
    std::uint64_t next_{},last_{};
};
}
