// Original optional host-owned VM thunk installation. No code/import/table is replaced.
#pragma once
#include <cstdint>
#include <array>
namespace pm::features {
bool configure_item_thunk(void* title,std::uint64_t image_bytes,bool experimental,bool allow_qualified_zero_tail) noexcept;
#ifdef PM_FEATURE_TEST
struct ItemThunkFixture {void* title{};std::uint64_t image_bytes{};std::uint32_t native_rva{},native_bytes{},native_base_rva{};std::array<unsigned char,32> native_hash{},donor_hash{};bool refuse_owned_allocation{};std::uint32_t vehicle_rva{},vehicle_bytes{};std::array<unsigned char,32> vehicle_hash{};std::uint32_t player_rva{},player_bytes{};std::array<unsigned char,32> player_hash{};};
bool configure_item_thunk_fixture(const ItemThunkFixture&,bool experimental,bool allow_tail) noexcept;
#endif
}
extern "C" __declspec(dllexport) std::uint32_t pm_item_thunk_prepare(std::uint64_t native_program) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_item_thunk_capability() noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_thunk_prepare(std::uint64_t native_program) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_thunk_capability() noexcept;

extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_thunk_prepare(std::uint64_t native_program) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_thunk_capability() noexcept;
