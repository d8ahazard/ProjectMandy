// Original optional targeted-clothing removal interface.
#pragma once
#include "clothing_remove.hpp"
#include "clothing_leaf_native.hpp"
namespace pm::appearance::remove_clothing {
bool configure_backend(Backend) noexcept;
bool configure_runtime(void*,std::uint64_t,bool,leaf::RecoveryHooks) noexcept;
}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_remove_registered_capability() noexcept;
extern "C" __declspec(dllexport) int pm_begin_clothing_remove(std::uint64_t ped,std::uint32_t key,std::uint32_t state) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_observe_clothing_remove() noexcept;
extern "C" __declspec(dllexport) int pm_finish_clothing_remove(std::uint32_t recovery) noexcept;
