// Original read-only observer for the independently measured closed Task in one game build.
#pragma once
#include "outfit_descriptor.hpp"
#include <functional>

namespace mandy {
using MemoryReader=std::function<bool(std::uint64_t,void*,std::size_t)>;
enum class MeasuredTaskState { Pending,Success,Canceled,Faulted,Invalid };
struct MeasuredTaskResult {
    MeasuredTaskState state{MeasuredTaskState::Invalid};
    OutfitDescriptor descriptor{};
    std::uint8_t status{};
};
inline MeasuredTaskResult inspect_outfit_task(const MemoryReader& read,std::uint64_t object,std::uint64_t expected_type) {
    MeasuredTaskResult result;
    if(!read||object<0x10000||expected_type<0x10000)return result;
    std::uint64_t type{},base{};std::uint32_t name{},handle{},base_name{},base_handle{},closed_base{},layout{};
    if(!read(object,&type,sizeof(type))||type!=expected_type||
       !read(type+0x18,&name,4)||name!=0x2e391c0b||!read(type+0x1c,&handle,4)||handle!=0xf80||
       !read(type+0x20,&base,8)||base<0x10000||!read(base+0x18,&base_name,4)||base_name!=0x478e07d0||
       !read(base+0x1c,&base_handle,4)||base_handle!=0x8000002e||
       !read(type+0x34,&closed_base,4)||closed_base!=0x8000002f||
       !read(type+0x70,&layout,4)||layout!=0x04030020||!read(object+0x12,&result.status,1))return result;
    if(result.status<=4){result.state=MeasuredTaskState::Pending;return result;}
    if(result.status==6){result.state=MeasuredTaskState::Canceled;return result;}
    if(result.status==7){result.state=MeasuredTaskState::Faulted;return result;}
    if(result.status!=5)return result;
    // The result-copy helper's measured formula puts this type's 12-byte value at +0x28.
    // The packed metadata is validated as a fingerprint, not interpreted as object allocation size.
    if(!read(object+0x28,&result.descriptor.low,8)||!read(object+0x30,&result.descriptor.high,4))return result;
    result.state=MeasuredTaskState::Success;return result;
}
}
