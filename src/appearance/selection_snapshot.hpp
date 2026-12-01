// Original bounded read-only mirror of the measured appearance selection query.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace pm::appearance {
using SelectionReader=std::function<bool(std::uint64_t,void*,std::size_t)>;
struct SelectedPart {std::uint32_t key{},state{},category{};bool operator==(const SelectedPart&)const=default;};
struct SelectionSnapshot {std::uint64_t ped{},component{};std::uint32_t handle{};std::vector<SelectedPart> parts;};
struct SelectionReadProfile {
    std::uint64_t image_base{},image_size{};bool qualified{};
    std::uint32_t stride_rva{0xabbeecc},indices_rva{0xabbeed8},pool_rva{0xabbeee8};
};
// `qualified` belongs to the host's measured mapped-title fingerprint, not a UI
// checkbox. This helper executes no engine code and never mutates references.
inline bool capture_selection(const SelectionReader& reader,const SelectionReadProfile& profile,
    std::uint64_t ped,SelectionSnapshot& out,std::string& why){
    out={};why.clear();
    if(!reader||!profile.qualified||!profile.image_base||profile.image_size<4096||profile.image_size>UINT32_MAX||ped<0x10000){why="Selection reader or mapped-title profile is not qualified";return false;}
    struct Receipt{std::uint64_t address;std::vector<unsigned char> bytes;};
    std::vector<Receipt> receipts;std::size_t bytes_read=0;
    auto read=[&](std::uint64_t address,void* target,std::size_t size){
        if(address<0x10000||!size||address>=0x800000000000ull||size>0x800000000000ull-address||receipts.size()>=512||bytes_read+size>(1u<<20))return false;
        std::vector<unsigned char> bytes(size);if(!reader(address,bytes.data(),size))return false;
        std::memcpy(target,bytes.data(),size);bytes_read+=size;receipts.push_back({address,std::move(bytes)});return true;
    };
    auto global=[&](std::uint32_t rva,void* target,std::size_t bytes){return rva<profile.image_size&&bytes<=profile.image_size-rva&&profile.image_base<0x800000000000ull-rva&&read(profile.image_base+rva,target,bytes);};
    auto reject=[&](const char* message){why=message;out={};return false;};
    std::uint32_t handle=0,stride=0;std::uint64_t indices=0,pool=0;
    if(ped>UINT64_MAX-0xa0||!read(ped+0x9c,&handle,4)||(handle&0x3e0000)!=0x60000)return reject("Target is not a measured native ped");
    if(!global(profile.stride_rva,&stride,4)||!global(profile.indices_rva,&indices,8)||!global(profile.pool_rva,&pool,8)||stride<8||stride>128)return reject("Appearance component index pool is unavailable");
    const auto index_offset=(static_cast<std::uint64_t>(handle&0x1ffff)*stride+7)*2;
    if(indices>UINT64_MAX-index_offset)return reject("Appearance index address overflow");
    std::uint16_t index=0;
    if(!read(indices+index_offset,&index,2)||index==0xffff)return reject("Target has no appearance component");
    std::array<std::uint64_t,2> storage{};
    if(pool>UINT64_MAX-0x80||!read(pool+0x70,storage.data(),16)||storage[1]<0x300||storage[1]>0x10000||storage[0]>UINT64_MAX-static_cast<std::uint64_t>(index)*storage[1])return reject("Appearance component storage is invalid");
    const auto component=storage[0]+static_cast<std::uint64_t>(index)*storage[1];
    std::uint32_t count=0;
    if(component>UINT64_MAX-0x2c0||!read(component+0x160,&count,4)||count>128)return reject("Selected component count exceeds the recipe bound");
    std::vector<std::uint64_t> chunks((count+2)/3);
    if(count&&!read(component+0x168,chunks.data(),chunks.size()*8))return reject("Selected component chunk table is unreadable");
    std::set<std::uint32_t> keys;std::vector<SelectedPart> parts;
    for(std::uint32_t i=0;i<count;++i){
        std::array<unsigned char,40> entry{};
        if(chunks[i/3]>UINT64_MAX-static_cast<std::uint64_t>(i%3)*40||!read(chunks[i/3]+static_cast<std::uint64_t>(i%3)*40,entry.data(),entry.size()))return reject("Selected component entry is unreadable");
        std::uint64_t definition=0,object=0;std::memcpy(&definition,entry.data(),8);std::memcpy(&object,entry.data()+8,8);
        std::array<unsigned char,16> selected{};std::array<unsigned char,128> resolved{};
        if(!read(object,selected.data(),selected.size())||!read(definition,resolved.data(),resolved.size()))return reject("Selected object or resolved definition is unavailable");
        SelectedPart part{};std::uint32_t definition_key=0,definition_state=0;
        std::memcpy(&part.key,selected.data(),4);std::memcpy(&part.state,selected.data()+8,4);
        std::memcpy(&definition_key,resolved.data()+0x50,4);std::memcpy(&definition_state,resolved.data()+0x3c,4);std::memcpy(&part.category,resolved.data()+0x54,4);
        if(!part.key||!part.state||part.key!=definition_key||part.state!=definition_state||!keys.insert(part.key).second)return reject("Selected key/state definition is stale or duplicated");
        parts.push_back(part);
    }
    // A second identical pass binds the result to this ped, pool, table,
    // selected objects and definitions. It does not pretend to pause the game.
    for(const auto& receipt:receipts){std::vector<unsigned char> again(receipt.bytes.size());if(!reader(receipt.address,again.data(),again.size())||again!=receipt.bytes)return reject("Appearance changed during read-only snapshot");}
    std::sort(parts.begin(),parts.end(),[](const auto& a,const auto& b){return a.key<b.key;});
    out={ped,component,handle,std::move(parts)};return true;
}
}
