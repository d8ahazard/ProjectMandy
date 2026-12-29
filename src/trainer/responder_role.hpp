// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "incident_report.hpp"

namespace mandy {
// The law predicate reads bit zero in component 18. The script setter
// only ORs flags, including when called with zero. Resolve the component
// afresh on the game thread and check the reverse link before changing it.
template<class Resolve,class Compare>
bool change_responder_role(const IncidentRead& read,std::uint64_t base,Resolve resolve,
                           Compare compare,bool enabled){
    constexpr std::uint64_t ceiling=0x800000000000ull;
    if(!read||base<65536||base>=ceiling-0xabbeef0)return false;
    auto get=[&](std::uint64_t address,auto& v){
        return address>=65536&&address<=ceiling-sizeof(v)&&read(address,&v,sizeof(v));
    };
    const std::uint64_t ped=resolve();
    if(ped<65536||ped>=ceiling-256||(ped&15))return false;
    std::uint32_t ref{},stride{},flags{},again{};
    std::uint8_t type{};
    std::uint16_t index{},check{};
    std::uint64_t table{},world{},pool{},size{},owner{};
    if(!get(ped+0x30,type)||type!=3||!get(ped+0x9c,ref)||(ref&0x3e0000)!=0x60000||
       (ref&0x1ffff)>=4096||!get(base+0xabbeecc,stride)||stride!=77||
       !get(base+0xabbeed8,table)||table>=ceiling-4096*154||
       !get(base+0xabbeee8,world)||world>=ceiling-0x130||
       !get(world+0x120,pool)||pool>=ceiling-4096*0x190||(pool&15)||
       !get(world+0x128,size)||size!=0x190)return false;
    const auto slot=table+2*(stride*(ref&0x1ffff)+18);
    if(!get(slot,index)||index>=4096)return false;
    const auto component=pool+index*size;
    if(!get(component+8,owner)||owner!=ped||!get(component+0x3c,flags)||
       bool(flags&1)==enabled||resolve()!=ped||!get(ped+0x9c,again)||again!=ref||
       !get(slot,check)||index!=check||!get(component+8,owner)||owner!=ped)return false;
    return compare(component+0x3c,flags);
}
}
