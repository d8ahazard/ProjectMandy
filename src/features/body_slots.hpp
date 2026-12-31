// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace pm::features::body_shape {
// Resolve the requested controls in one walk. Never cache an address across
// calls: model changes can replace the store, including during a setter.
struct SlotEntry {
    std::uint32_t key,type;
    std::uint16_t reserved,slot;
};
static_assert(sizeof(SlotEntry)==12 && offsetof(SlotEntry,slot)==10);

template<class Read>
bool find_slots(std::uint32_t length,std::uint32_t type,const std::uint32_t* ids,
                std::uint32_t count,std::uint32_t* offsets,Read read) {
    if(!length||length>50000||!count||count>256||!ids||!offsets)return false;
    constexpr std::uint32_t chunk=128,missing=0xffffffffu;
    std::array<SlotEntry,chunk> buffer{};
    std::uint32_t remaining=count;
    for(std::uint32_t i=0;i<count;++i)offsets[i]=missing;
    for(std::uint32_t pos=0;pos<length&&remaining;pos+=chunk){
        const auto n=length-pos<chunk?length-pos:chunk;
        if(!read(pos,buffer.data(),n))return false;
        for(std::uint32_t j=0;j<n&&remaining;++j){
            const auto& entry=buffer[j];
            if(entry.type!=type)continue;
            for(std::uint32_t i=0;i<count;++i){
                if(ids[i]!=entry.key||offsets[i]!=missing)continue;
                offsets[i]=std::uint32_t(entry.slot)*4;
                --remaining;
            }
        }
    }
    return true;
}
}
