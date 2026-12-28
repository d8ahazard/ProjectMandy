// Project Mandy - binds the body-shape sliders to the played lead and to the
// host's byte-verified body-control exports. Original code.
#pragma once
#include "body_shape.hpp"
#include "host_abi.hpp"
#include "../appearance/replacement_identity.hpp"
#include <cstdint>
#include <functional>
#include <string>

namespace mandy {
inline constexpr std::uint64_t kBodyJasonModel=0xfbf1dae41545b75dull;
// The host exports (ProjectMandyHost.dll); any may be null when absent.
struct BodyShapeExports {
    std::uint32_t(*capability)() noexcept{};
    int(*read)(std::uint64_t,const std::uint32_t*,std::uint32_t,float*,std::uint8_t*) noexcept{};
    int(*write)(std::uint64_t,std::uint32_t,float,float,float*) noexcept{};
    int(*size_read)(std::uint64_t,float*) noexcept{};
    int(*size_write)(std::uint64_t,float,float,float*) noexcept{};
    bool complete()const{return capability&&read&&write&&size_read&&size_write;}
};
inline BodyWrite body_write_code(int code){
    switch(code){case 0:return BodyWrite::Applied;case 1:return BodyWrite::Stale;case 2:return BodyWrite::NotApplied;case 4:return BodyWrite::Fault;default:return BodyWrite::Refused;}
}
// gate: "" when qualification, consent and host capability all pass.
// pointer: the player ped's object, or 0.
inline BodyShapeBackend native_body_shape_backend(NativePort& port,BodyShapeExports host,std::function<std::string()> gate,std::function<std::uint64_t(Entity)> pointer){
    BodyShapeBackend out;
    out.unavailable=[host,gate=std::move(gate)]()->std::string{
        if(!host.complete())return "The host's body-shape profile is not loaded";
        if(const auto why=gate?gate():std::string("Body shape is not qualified for this session");!why.empty())return why;
        if(host.capability()!=1)return "The game's body-shape routines did not match this build, or a call faulted; body shape is off";
        return {};
    };
    out.subject=[&port,pointer=std::move(pointer)](std::string& why)->std::optional<BodySubject>{
        for(const char* name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH"})
            if(!port.available(name)){why=std::string("Missing native: ")+name;return std::nullopt;}
        try{
            const auto ped=slot_value<Entity>(port.call("PLAYER_PED_ID",{}));
            if(!ped||!(port.call("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&0xff)){why="Waiting for the played character";return std::nullopt;}
            const auto persona=static_cast<std::uint32_t>(port.call("VI_GET_PLAYER_CHARACTER_HASH",{port.call("GET_PLAYER_INDEX",{})[0]})[0]);
            const auto model=port.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];
            BodyLead lead{};
            if(persona==kBodyLuciaPersona&&pm::appearance::replacement_identity::player_model(model))lead=BodyLead::Lucia;
            else if(persona==kBodyJasonPersona&&model==kBodyJasonModel)lead=BodyLead::Jason;
            else{why="Body shape works on Jason and Lucia (including Lucia as Mandy or Vicki)";return std::nullopt;}
            const auto object=pointer?pointer(ped):0;
            if(!object){why="The played character's body is not reachable yet";return std::nullopt;}
            return BodySubject{object,model,lead};
        }catch(...){why="The played character could not be read";return std::nullopt;}
    };
    out.read=[host](std::uint64_t ped,std::span<const std::uint32_t> ids,std::span<float> values,std::span<std::uint8_t> present){
        return host.read&&ids.size()==values.size()&&ids.size()==present.size()&&host.read(ped,ids.data(),static_cast<std::uint32_t>(ids.size()),values.data(),present.data())==0;
    };
    out.write=[host](std::uint64_t ped,std::uint32_t id,float expected,float value,float& readback){
        return host.write?body_write_code(host.write(ped,id,expected,value,&readback)):BodyWrite::Refused;
    };
    out.read_size=[host](std::uint64_t ped)->std::optional<float>{float size{};if(host.size_read&&host.size_read(ped,&size)==0)return size;return std::nullopt;};
    out.write_size=[host](std::uint64_t ped,float expected,float value,float& readback){
        return host.size_write?body_write_code(host.size_write(ped,expected,value,&readback)):BodyWrite::Refused;
    };
    return out;
}
}
