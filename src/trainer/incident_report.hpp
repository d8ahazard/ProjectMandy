// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "host_abi.hpp"
#include <array>
#include <algorithm>
#include <cstring>
#include <functional>
#include <optional>

namespace mandy {
// The title looks up its wanted-escalation class (30, no extra flags)
// in the loaded scenario table. Check that the result also exists in the
// sorted crime definitions. Never hard-code a crime from a different build.
using IncidentRead=std::function<bool(std::uint64_t,void*,std::size_t)>;
// Both the incident list and the allocator reached by heavy dispatch need
// headroom. Treat an unreadable, changing or exhausted pool as unavailable.
inline bool report_capacity(const IncidentRead& read,std::uint64_t base){
    constexpr std::uint64_t ceiling=0x800000000000ull;
    if(!read||base<0x10000||base>ceiling-0xa02cec0)return false;
    for(auto offset:{0x9296ea8ull,0xa02ceb8ull}){
        std::uint64_t at{},again{},data{},freelist{},flags{};
        std::uint32_t capacity{},used{};
        if(!read(base+offset,&at,8)||at<0x10000||at>=ceiling-0x38||
           !read(at,&data,8)||!data||!read(at+0xc,&capacity,4)||!read(at+0x10,&used,4)||
           !read(at+0x20,&freelist,8)||!read(at+0x28,&flags,8)||!flags||
           !read(base+offset,&again,8)||again!=at)return false;
        if(capacity<4||capacity>0x100000||used>=capacity||
           (freelist&0xffffff)>=capacity||capacity-used<=std::max(2u,capacity/4))return false;
    }
    return true;
}
inline std::optional<std::uint32_t> incident_class(const IncidentRead& read,std::uint64_t base){
    constexpr std::uint64_t ceiling=0x800000000000ull;
    constexpr std::uint64_t registry=0x98f7fb8;
    if(!read||base<0x10000||base>ceiling-registry-sizeof(std::uint64_t))return {};
    auto get=[&](std::uint64_t a,auto& value){
        return a>=0x10000&&a<=ceiling-sizeof(value)&&read(a,&value,sizeof(value));
    };
    // No loaded table is larger than 16384 definitions of 0xb28 bytes.
    auto valid=[](std::uint64_t address){return address>=0x10000&&address<=ceiling-16384ull*0xb28;};
    std::uint64_t table{},classes{},definitions{};
    std::uint16_t n{},count{};
    if(!get(base+registry,table)||!valid(table)||
       !get(table+0x28,classes)||!valid(classes)||!get(table+0x30,n)||!n||n>4096||
       !get(table+0x10,definitions)||!valid(definitions)||!get(table+0x18,count)||!count||count>16384)return {};
    auto find=[&](std::uint64_t start,unsigned size,unsigned stride,std::uint32_t key)->std::uint64_t{
        unsigned lo=0,hi=size;
        while(lo<hi){
            const auto i=lo+(hi-lo)/2;
            const auto at=start+static_cast<std::uint64_t>(i)*stride;
            std::uint32_t value{};
            if(!get(at,value))return 0;
            if(value==key)return at;
            if(value<key)lo=i+1;else hi=i;
        }
        return 0;
    };
    const auto entry=find(classes,n,0x30,30);
    if(!entry)return {};
    std::uint32_t key{};
    std::uint16_t variants{};
    if(!get(entry+0x28,key)||!get(entry+0x20,variants)||variants>256)return {};
    if(variants){
        std::uint64_t items{};
        if(!get(entry+0x18,items)||!valid(items))return {};
        for(unsigned i=0;i<variants;++i){
            const auto at=items+0x28ull*i;
            std::array<std::uint32_t,3> flags{};
            if(!get(at,flags))return {};
            if(!flags[0]&&!flags[1]&&!flags[2]){
                if(!get(at+0x20,key))return {};
                break;
            }
        }
    }
    std::uint64_t check{};
    if(!key||!find(definitions,count,0xb28,key)||!get(base+registry,check)||table!=check)return {};
    return key;
}

// REPORT_CRIME skips an eight-byte prefix. The following body includes
// aligned vectors and an unaligned two-cell subject. Use byte copies only.
class IncidentReport {
    alignas(16) std::array<std::byte,0xc0> bytes_{};
    template<class T> void put(std::size_t offset,const T& value){
        std::memcpy(bytes_.data()+16+offset,&value,sizeof(value));
    }
public:
    IncidentReport(Entity subject,std::uint32_t key,std::uint16_t score){
        static_assert(sizeof(Entity)==16);
        put(0x20,key);put(0x24,subject);put(0x74,score);
        put(0x84,std::int32_t{-1});
        // Use the subject's own position and appearance, no other actor.
        for(auto flag:{0x88,0x8f,0x92,0x95})put(flag,std::uint8_t{1});
    }
    std::uintptr_t argument()const{return reinterpret_cast<std::uintptr_t>(bytes_.data()+8);}
};
}
