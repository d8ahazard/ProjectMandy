// Original host-side reads of the game's vehicle part tables and its own
// add-part routine. Every function is byte-verified before its first use and
// every call into the game is guarded; a fault switches that group off.
#pragma once
#include <cstdint>

struct PmVehicleCatalogItem {std::uint32_t hash,slot,flags;};
namespace pm::features::vehicle_mods {
// Capability bits returned by pm_vehicle_mods_capability.
enum : std::uint32_t {Read=1,Lists=2,Catalog=4,Add=8,Nitrous=16};
// Result codes shared by every export.
enum : int {Ok=0,Unavailable=1,Refused=2,Fault=3,NotTaken=4,AlreadyFitted=5};
bool configure(void* title,std::uint64_t image_bytes,bool experimental) noexcept;
#ifdef PM_FEATURE_TEST
struct Fixture {
    void* resolve{};void* component{};void* component_ecs{};void* slot_item{};
    void* slot_list{};void* slot_parts{};void* list_free{};void* add_part{};void* nitrous_component{};
    const std::uint64_t* catalog{};const std::uint64_t* database{};
};
bool configure_fixture(const Fixture&) noexcept;
#endif
}
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_mods_capability() noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_slots(const void* entity,std::uint32_t* out,std::uint32_t capacity,std::uint32_t* count) noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_slot_parts(const void* entity,std::uint32_t slot,std::uint32_t* out,std::uint32_t capacity,std::uint32_t* count) noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_slot_item(const void* entity,std::uint32_t slot,std::uint32_t* item) noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_kit(const void* entity,std::uint32_t* kit) noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_fitted(const void* entity,std::uint32_t* out,std::uint32_t capacity,std::uint32_t* count) noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_catalog(PmVehicleCatalogItem* out,std::uint32_t capacity,std::uint32_t* count) noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_add(const void* entity,std::uint32_t item) noexcept;
extern "C" __declspec(dllexport) int pm_vehicle_mods_nitrous(const void* entity,float* level,float* capacity) noexcept;
