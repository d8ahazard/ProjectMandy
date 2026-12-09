// Original bounded read-only mirror of measured persona/model getters.
#pragma once
#include "selection_snapshot.hpp"
namespace pm::appearance {
struct PersonaReadProfile {
    std::uint64_t base{},size{};bool qualified{};
    std::uint32_t stride_rva{0xabbeecc},indices_rva{0xabbeed8},components_rva{0xabbeee8},personas_rva{0xa9ec8f0};
};
struct PersonaSnapshot {
    std::uint64_t ped{},model{},component{},record{};
    std::uint32_t handle{},persona{},selector{};
};
// `qualified` is the current operation's measured layout authority. This helper
// calls no title code, uses no metadata catalogs, and changes no references.
inline bool capture_persona(const SelectionReader& reader,const PersonaReadProfile& profile,std::uint64_t ped,PersonaSnapshot& out,std::string& why){
    out={};why.clear();if(!reader||!profile.qualified||profile.base<0x10000||profile.size<4096||profile.size>UINT32_MAX||ped<0x10000){why="Persona read profile unavailable";return false;}
    struct Receipt{std::uint64_t at;std::vector<unsigned char> bytes;};std::vector<Receipt> receipts;std::size_t bytes=0;
    auto read=[&](std::uint64_t at,void* data,std::size_t n){if(at<0x10000||at>=0x800000000000ull||!n||n>0x800000000000ull-at||receipts.size()>=64||bytes+n>65536)return false;std::vector<unsigned char> raw(n);if(!reader(at,raw.data(),n))return false;std::memcpy(data,raw.data(),n);bytes+=n;receipts.push_back({at,std::move(raw)});return true;};
    auto global=[&](std::uint32_t rva,void* data,std::size_t n){return rva<profile.size&&n<=profile.size-rva&&profile.base<0x800000000000ull-rva&&read(profile.base+rva,data,n);};
    auto reject=[&](const char* text){why=text;out={};return false;};
    PersonaSnapshot value;value.ped=ped;std::uint64_t info=0,indices=0,components=0;std::uint32_t stride=0;
    if(ped>UINT64_MAX-0xa0||!read(ped+0x9c,&value.handle,4)||(value.handle&0x3e0000)!=0x60000||!read(ped+0x20,&info,8)||info>UINT64_MAX-0x68||!read(info+0x60,&value.model,8)||!value.model)return reject("Native ped/model is unavailable");
    if(!global(profile.stride_rva,&stride,4)||!global(profile.indices_rva,&indices,8)||!global(profile.components_rva,&components,8)||stride<0x31||stride>128)return reject("Persona component index pool unavailable");
    const auto offset=(static_cast<std::uint64_t>(value.handle&0x1ffff)*stride+0x30)*2;
    std::uint16_t index=0;std::array<std::uint64_t,2> storage{};
    if(indices>UINT64_MAX-offset||!read(indices+offset,&index,2)||index==0xffff||components>UINT64_MAX-0x310||!read(components+0x300,storage.data(),16)||storage[1]<0x50||storage[1]>0x10000||storage[0]>UINT64_MAX-static_cast<std::uint64_t>(index)*storage[1])return reject("Actual persona ECS component is unavailable");
    const auto proxy=storage[0]+static_cast<std::uint64_t>(index)*storage[1];std::uint32_t ref=0;
    if(proxy>UINT64_MAX-0x4c||!read(proxy+0x48,&ref,4)||ref==0x1ffff)return reject("Actual persona object reference is unavailable");
    std::uint64_t pool=0,base=0,stamps=0;std::uint32_t item_stride=0,mask=0,stamp=0;const auto slot=ref&0x1ffffu;
    if(!global(profile.personas_rva,&pool,8)||pool>UINT64_MAX-0x34||!read(pool,&base,8)||!read(pool+8,&item_stride,4)||!read(pool+0x28,&stamps,8)||!read(pool+0x30,&mask,4)||item_stride<0x58||item_stride>0x10000||stamps>UINT64_MAX-static_cast<std::uint64_t>(slot)*4||!read(stamps+static_cast<std::uint64_t>(slot)*4,&stamp,4)||(ref^stamp)>0x1ffffu||(stamp&mask)!=mask||base>UINT64_MAX-static_cast<std::uint64_t>(slot)*item_stride)return reject("Persona object generation/pool is unavailable");
    value.component=base+static_cast<std::uint64_t>(slot)*item_stride;
    if(value.component>UINT64_MAX-0x58||!read(value.component+0x50,&value.record,8)||value.record>UINT64_MAX-0x18||!read(value.record,&value.persona,4)||!value.persona||!read(value.record+0x14,&value.selector,4))return reject("Actual logical persona/selector is unavailable");
    for(const auto& receipt:receipts){std::vector<unsigned char> again(receipt.bytes.size());if(!reader(receipt.at,again.data(),again.size())||again!=receipt.bytes)return reject("Persona binding changed during read-only snapshot");}
    out=value;return true;
}
}
