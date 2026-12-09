#pragma once
#include <cstdint>
#include "vehicle_reference_status.hpp"
namespace pm::features::vehicle {
bool configure(void* title,std::uint64_t image_bytes,bool experimental) noexcept;
}
extern "C" {
__declspec(dllexport) std::uint32_t pm_vehicle_reference_capability() noexcept;
// Caller must retain its own strong Task pin until forget, on the script callback.
__declspec(dllexport) int pm_vehicle_track(std::uint64_t task,std::uint64_t model) noexcept;
__declspec(dllexport) int pm_vehicle_reference(std::uint64_t task,void* entity16_out) noexcept;
__declspec(dllexport) void pm_vehicle_forget(std::uint64_t task) noexcept;
__declspec(dllexport) std::uint32_t pm_vehicle_reference_stats(pm::features::vehicle::ReferenceStats*,std::uint32_t bytes) noexcept;
}
