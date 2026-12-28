// SPDX-License-Identifier: GPL-3.0-or-later
// Original guarded access to story data in the mapped title. Every address is
// title-relative, the image identity and the code that owns each field are
// checked first, and every write compares the bytes it replaces.
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string>

namespace mandy {
inline constexpr std::uint32_t kStoryImageStamp=0x6AF783D4u,kStoryImageSize=0x0B06D000u;
struct StoryMemory {
    std::uint64_t title{};
    std::function<bool(std::uint64_t,void*,std::size_t)> read;
    // Writes `desired` only while the bytes still equal `expected`, under SEH.
    std::function<bool(std::uint64_t,const void*,const void*,std::size_t)> exchange;
    // The whole range is committed private or mapped memory, plainly read-write.
    std::function<bool(std::uint64_t,std::size_t)> writable;
    bool configured()const{return title>=0x10000&&title<0x800000000000ull&&read&&exchange&&writable;}
    template<class T> bool load(std::uint64_t address,T& value)const{return address>=0x10000&&read&&read(address,&value,sizeof(value));}
    template<class T> bool swap(std::uint64_t address,const T& expected,const T& desired)const{
        return address>=0x10000&&writable&&exchange&&writable(address,sizeof(T))&&exchange(address,&expected,&desired,sizeof(T));
    }
};
inline std::string story_image_refusal(const StoryMemory& memory){
    if(!memory.configured())return "The game image is not available to this session";
    std::uint32_t pe{},stamp{},size{};
    if(!memory.load(memory.title+0x3c,pe)||pe<0x40||pe>0x1000||!memory.load(memory.title+pe+8,stamp)||!memory.load(memory.title+pe+0x18+0x38,size))
        return "The game image cannot be read";
    if(stamp!=kStoryImageStamp||size!=kStoryImageSize)return "Needs the supported game build (image stamp/size differ)";
    return {};
}
inline bool story_signature(const StoryMemory& memory,std::uint32_t rva,std::span<const std::uint8_t> expected){
    std::uint8_t now[96]{};
    return expected.size()<=sizeof(now)&&memory.read&&memory.read(memory.title+rva,now,expected.size())&&std::memcmp(now,expected.data(),expected.size())==0;
}
}
