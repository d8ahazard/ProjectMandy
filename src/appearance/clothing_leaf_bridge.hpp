// Original dynamic clothing-leaf C ABI; adapters are configured by host code.
#pragma once
#include "clothing_leaf.hpp"
namespace pm::appearance::leaf {
// Refuses reconfiguration while a native lease/reservation is held. A backend
// must supply composition's exclusive reservation and exact recovery hooks.
bool configure_backend(Backend) noexcept;
}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_capability() noexcept;
extern "C" __declspec(dllexport) int pm_prepare_clothing_leaf(std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_hairstyle_leaf(std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_owned(std::uint64_t low,std::uint32_t high) noexcept;
//0 pending/1 exact ready-F single definition/2 empty/MAX invalid or composite.
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_definitions(std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_merge_clothing_leaf(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_verified(std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_attached(std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_release_clothing_leaf(std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_abandon_clothing_leaf(std::uint64_t low,std::uint32_t high) noexcept;
