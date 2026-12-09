// Original read-only resolver for an already existing, genuine Jason actor.
#pragma once
#include "host_abi.hpp"
#include <optional>
#include <string>

namespace mandy {
struct ActorTargetSnapshot {
    Entity reference{},entity{};
    std::uint64_t ped{},model{},process_token{};
    std::uint32_t persona{},selector{};
};
inline bool same_actor_target(const ActorTargetSnapshot& a,const ActorTargetSnapshot& b) {
    return a.reference.lo==b.reference.lo&&a.reference.hi==b.reference.hi&&
        a.entity.lo==b.entity.lo&&a.entity.hi==b.entity.hi&&a.ped==b.ped&&a.model==b.model&&
        a.process_token==b.process_token&&a.persona==b.persona&&a.selector==b.selector;
}
// Call only from the qualified host's script callback. The process token binds
// the caller's current session; no UI body/model choice supplies this identity.
// Zero outfit selectors are legitimate and are retained without interpretation.
inline std::optional<ActorTargetSnapshot> resolve_existing_jason(
    const HostApi* api,NativePort& port,std::uint64_t process_token,std::string* why=nullptr) {
    constexpr std::uint32_t persona=0x072b3ff4;
    constexpr std::uint64_t model=0xfbf1dae41545b75dull;
    constexpr std::string_view names[]={"VI_GET_PERSISTENT_CHARACTER","_IS_PERSISTENT_CHARACTER_VALID",
        "VI_GET_PERSCHAR_CHARACTER_HASH","_GET_PERSCHAR_PED_INDEX","DOES_ENTITY_EXIST",
        "IS_ENTITY_A_PED","GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"};
    if(why)why->clear();
    auto refuse=[&](const char* reason)->std::optional<ActorTargetSnapshot>{if(why)*why=reason;return std::nullopt;};
    if(!process_token||!api||api->major!=1||
       api->size<offsetof(HostApi,entity_ptr)+sizeof(api->entity_ptr)||!api->entity_ptr)
        return refuse("Existing actor host/session interface is unavailable");
    try {
        if(api->is_blocked&&api->is_blocked())return refuse("The host is blocking script calls");
        for(auto name:names)if(!port.available(name))return refuse("An existing actor read binding is unavailable");
        auto read=[&]()->std::optional<ActorTargetSnapshot>{
            ActorTargetSnapshot value{};value.process_token=process_token;
            value.reference=slot_value<Entity>(port.call("VI_GET_PERSISTENT_CHARACTER",{persona}));
            if(!value.reference)return refuse("Jason has no existing persistent character reference");
            const auto ref=value.reference;
            if(!port.call("_IS_PERSISTENT_CHARACTER_VALID",{ref.lo,ref.hi})[0])
                return refuse("The existing Jason reference is invalid");
            value.persona=static_cast<std::uint32_t>(port.call("VI_GET_PERSCHAR_CHARACTER_HASH",{ref.lo,ref.hi})[0]);
            if(value.persona!=persona)return refuse("The existing reference is not the Jason persona");
            value.entity=slot_value<Entity>(port.call("_GET_PERSCHAR_PED_INDEX",{ref.lo,ref.hi}));
            const auto entity=value.entity;
            if(!entity||!port.call("DOES_ENTITY_EXIST",{entity.lo,entity.hi})[0]||
               !port.call("IS_ENTITY_A_PED",{entity.lo,entity.hi})[0])
                return refuse("The existing Jason entity is not a live ped");
            value.model=port.call("GET_ENTITY_MODEL",{entity.lo,entity.hi})[0];
            if(value.model!=model)return refuse("The existing Jason ped does not have the qualified Jason model");
            value.selector=static_cast<std::uint32_t>(port.call("_GET_PERSCHAR_OUTFIT",{persona})[0]);
            value.ped=reinterpret_cast<std::uintptr_t>(api->entity_ptr(&value.entity));
            if(value.ped<0x10000||value.ped>=0x800000000000ull)
                return refuse("The existing Jason native ped pointer is unavailable");
            return value;
        };
        auto first=read();if(!first)return std::nullopt;
        auto second=read();if(!second)return std::nullopt;
        if(!same_actor_target(*first,*second))return refuse("The existing Jason actor identity changed during resolution");
        if(api->is_blocked&&api->is_blocked())return refuse("The host blocked the actor snapshot");
        return second;
    } catch(...) {return refuse("The existing actor read transport refused the snapshot");}
}
}
