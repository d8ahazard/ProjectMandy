// Passive discovery only. A different persistent actor is NOT mutation authority.
#pragma once
#include "host_abi.hpp"
#include <string>
namespace mandy {
struct AppearanceContextObservation {bool available{},same_active_player{},other_existing_actor{};std::string message{"Scene/cutscene actor binding not observed"};};
inline AppearanceContextObservation observe_lucia_scene_actor(NativePort& native,Entity active){
    AppearanceContextObservation out;
    constexpr std::string_view names[]{"VI_GET_PERSISTENT_CHARACTER","_IS_PERSISTENT_CHARACTER_VALID","VI_GET_PERSCHAR_CHARACTER_HASH","_GET_PERSCHAR_PED_INDEX","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","GET_ENTITY_MODEL"};
    for(auto name:names)if(!native.available(name)){out.message="Persistent-character discovery binding unavailable; scene clones unqualified";return out;}
    struct Sample {Entity reference{},entity{};std::uint64_t model{};};
    auto read=[&]()->Sample{
        Sample s;s.reference=slot_value<Entity>(native.call("VI_GET_PERSISTENT_CHARACTER",{0xd058819f}));
        if(!s.reference||!native.call("_IS_PERSISTENT_CHARACTER_VALID",{s.reference.lo,s.reference.hi})[0]||
           native.call("VI_GET_PERSCHAR_CHARACTER_HASH",{s.reference.lo,s.reference.hi})[0]!=0xd058819f)return {};
        s.entity=slot_value<Entity>(native.call("_GET_PERSCHAR_PED_INDEX",{s.reference.lo,s.reference.hi}));
        if(!s.entity||!native.call("DOES_ENTITY_EXIST",{s.entity.lo,s.entity.hi})[0]||!native.call("IS_ENTITY_A_PED",{s.entity.lo,s.entity.hi})[0])return {};
        s.model=native.call("GET_ENTITY_MODEL",{s.entity.lo,s.entity.hi})[0];return s;
    };
    try{const auto first=read(),last=read();
        if(!first.entity||first.reference.lo!=last.reference.lo||first.reference.hi!=last.reference.hi||first.entity.lo!=last.entity.lo||first.entity.hi!=last.entity.hi||first.model!=last.model||
           (last.model!=0x6b13b6b43f959856ull&&last.model!=0x95460bfdb3907738ull)){out.message="No stable qualified persistent Lucia actor; cutscene clones unqualified";return out;}
        out.available=true;out.same_active_player=active&&active.lo==last.entity.lo&&active.hi==last.entity.hi;out.other_existing_actor=!out.same_active_player;
        out.message=out.same_active_player?"Persistent Lucia is the active player; separate cutscene-clone rendering is not proven":"Different genuine persistent Lucia discovered read-only; camera/cutscene binding unqualified, no appearance write allowed";
    }catch(...){out.message="Scene-actor discovery refused; no fallback actor";}
    return out;
}
}
