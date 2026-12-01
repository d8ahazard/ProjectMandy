// Original read-only mirror of the qualified mutable CHealth component accessor.
#pragma once
#include "measured_task.hpp"
#include <array>
#include <cstring>
#include <optional>
namespace mandy {
inline std::optional<std::uint32_t> armor_profile_override(const MemoryReader& read,std::uint64_t title,std::uint64_t ped){
    if(!read||title<0x10000||title>0x800000000000ull-0xabc8000||ped<0x10000||ped>0x800000000000ull-0xa0)return {};
    auto bytes=[&](std::uint64_t at,void* out,std::size_t size){return at>=0x10000&&at<0x800000000000ull-size&&read(at,out,size);};
    auto dword=[](const auto& data,std::size_t at){std::uint32_t value{};std::memcpy(&value,data.data()+at,4);return value;};
    auto qword=[](const auto& data,std::size_t at){std::uint64_t value{};std::memcpy(&value,data.data()+at,8);return value;};
    std::uint32_t handle{};if(!bytes(ped+0x9c,&handle,4)||(handle&0x3e0000)!=0x60000)return {};
    const auto address=title+0xabbf3b0+static_cast<std::uint64_t>((handle>>17)&31)*0x238;
    std::array<unsigned char,80> header{},again{};if(!bytes(address,header.data(),header.size()))return {};
    const auto stride=dword(header,0x14);const auto slot=header[0x4d];const auto indices=qword(header,0x20),pools=qword(header,0x30);
    if(!stride||stride>256||slot==255||slot>=stride)return {};
    const auto index_delta=(static_cast<std::uint64_t>(handle&0x1ffff)*stride+slot)*2;
    if(indices>=0x800000000000ull-index_delta||pools>=0x800000000000ull-static_cast<std::uint64_t>(slot)*16)return {};
    const auto index_address=indices+index_delta;
    std::uint16_t index{},index_again{};if(!bytes(index_address,&index,2)||index==65535)return {};
    std::array<std::uint64_t,2> pool{},pool_again{};const auto pool_address=pools+static_cast<std::uint64_t>(slot)*16;
    if(!bytes(pool_address,pool.data(),sizeof(pool))||pool[1]<0x260||pool[1]>65536)return {};
    const auto component_delta=static_cast<std::uint64_t>(index)*pool[1];
    if(pool[0]>=0x800000000000ull-component_delta-0x260)return {};
    const auto component=pool[0]+component_delta;std::uint32_t value{},verify{},handle_again{};
    if(!bytes(component+0x25c,&value,4)||!bytes(ped+0x9c,&handle_again,4)||handle_again!=handle||!bytes(address,again.data(),again.size())||again!=header||
       !bytes(index_address,&index_again,2)||index_again!=index||!bytes(pool_address,pool_again.data(),sizeof(pool_again))||pool_again!=pool||!bytes(component+0x25c,&verify,4)||value!=verify)return {};
    return value;
}
}
