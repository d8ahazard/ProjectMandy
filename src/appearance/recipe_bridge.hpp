#pragma once
#include <array>
#include <cstdint>

namespace pm::appearance::recipe {
// Original interoperability row layout. Catalog data stays outside this repo.
struct SourceRow { std::uint32_t key,state,selected_state,category,context; };
static_assert(sizeof(SourceRow)==20);
struct Span { std::uint32_t rva,bytes; std::array<unsigned char,32> hash; };
inline constexpr unsigned profile_parts=14;
bool configure(void* base,std::uint64_t size,bool consent) noexcept;
#ifdef PM_APPEARANCE_TEST
struct FixtureProfile {
    void* base;std::uint64_t size;std::uint32_t timestamp;
    std::array<Span,profile_parts> spans;
    std::uint32_t cache_count_rva,cache_data_rva;
};
bool configure_fixture(const FixtureProfile&,bool consent) noexcept;
#endif
}

// Callback-thread only. Accepted prepare owns ONE direct engine lease, no Task.
// The descriptor is a kind2 recipe hash, not a body kit's hash. Keep it intact.
// EngineFault means ownership is uncertain and blocks retries for this run.
// Caller must retain its provider until child readiness/apply/release complete.
extern "C" __declspec(dllexport) std::uint32_t pm_body_recipe_capability() noexcept;
extern "C" __declspec(dllexport) int pm_prepare_body_recipe(
    std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_body_recipe_matches(
    std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_body_recipe_definition_present(
    std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_merge_body_recipe(
    std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_release_body_recipe(
    std::uint64_t low,std::uint32_t high) noexcept;
