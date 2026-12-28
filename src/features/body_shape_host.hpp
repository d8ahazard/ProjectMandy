#pragma once
#include <cstdint>
// Body-control and body-size access for the played lead. Method: Modmee
// Character Editor (used with its author's permission), built on the research
// of KLVS and Z-ROX. Credit: "KLVS and Z-ROX". See docs/BODY_SHAPE.md.
namespace pm::features::body_shape {
bool configure(void* title,std::uint64_t image_bytes,bool experimental) noexcept;
enum Code : int {Applied=0,Stale=1,NotApplied=2,Refused=3,Fault=4};
}
extern "C" {
// 1 while every span matched at attach and no game call has faulted since.
__declspec(dllexport) std::uint32_t pm_body_shape_capability() noexcept;
// Reads the ped's body controls by id; present[i] is 1 when the id exists.
__declspec(dllexport) int pm_body_shape_read(std::uint64_t ped,const std::uint32_t* ids,std::uint32_t count,float* values,std::uint8_t* present) noexcept;
// Writes one control only if it still equals expected; readback is re-read.
__declspec(dllexport) int pm_body_shape_write(std::uint64_t ped,std::uint32_t id,float expected,float value,float* readback) noexcept;
__declspec(dllexport) int pm_body_shape_size_read(std::uint64_t ped,float* size) noexcept;
__declspec(dllexport) int pm_body_shape_size_write(std::uint64_t ped,float expected,float value,float* readback) noexcept;
}
