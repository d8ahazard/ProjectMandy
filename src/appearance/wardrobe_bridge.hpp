#pragma once
#include <array>
#include <cstdint>

namespace pm::appearance::wardrobe {
// Interoperability constants independently observed in active selections.
// Named categories identify garments; the explicitly annotated coverage layer
// has a controlled visual identification. All other unknown leaves stay protected.
struct Clothing { std::uint32_t key, state, category; };
inline constexpr std::array<Clothing, 15> clothing{{
    {0xf7b47268, 0x0ca9532a, 0x917311a8}, // Shorts
    {0x2bef8f94, 0x44e21c90, 0xd7c6badd}, // Shoes
    {0x4c8626cc, 0x44e21c90, 0x7fe84e9e}, // Watch
    {0x9a933fc0, 0x44e21c90, 0xe42fa6f7}, // Bracelet
    {0x00f906ae, 0x44e21c90, 0x3f50f104}, // Tank top
    {0xbcb9eef9, 0x44e21c90, 0x284f1925}, // Necklace
    {0xdc09f658, 0x1e2f0834, 0xd7c6badd}, // Original Lucia scene shoes
    {0x7ed8f429, 0x9ed83011, 0x70d4be6a}, // Original scene hoodie
    {0xaf27cfab, 0x44e21c90, 0x4e347dc1}, // Original scene base bottoms
    {0x12510f45, 0x44e21c90, 0x7b420f92}, // Original scene socks
    {0xe043fc8f, 0x44e21c90, 0x768bc00a}, // Native coverage layer (controlled visual identification)
    {0x5f119040, 0x1e2f0834, 0xd7c6badd}, // Jason default shoes
    {0x683e9b0a, 0x44e21c90, 0x917311a8}, // Jason default shorts
    {0xafec22c6, 0x44e21c90, 0xb7174333}, // Jason default T-shirt
    {0xf454bfe1, 0x6d3254dc, 0x284f1925}, // Jason default necklace
}};
constexpr std::uint32_t category(std::uint32_t key, std::uint32_t state) noexcept {
    for (const auto& item : clothing)
        if (item.key == key && item.state == state) return item.category;
    return 0;
}
constexpr std::uint32_t body_detail_category(std::uint32_t key,std::uint32_t state) noexcept {
    if(key==0xc4a50ff5 && state==0x44e21c90) return 0x560bfb65;
    if(key==0x7d49e472 && state==0x339ebdba) return 0x2a7a13a4;
    return 0;
}
bool configure(void* image_base, std::uint64_t image_size, bool experimental_consent) noexcept;
#ifdef PM_APPEARANCE_TEST
struct FixtureSpan { std::uint32_t rva, bytes; std::array<unsigned char,32> hash; };
struct FixtureProfile {
    void* base; std::uint64_t size; std::uint32_t timestamp;
    std::array<FixtureSpan,5> merge;
    std::array<FixtureSpan,4> remove;
    FixtureSpan lookup;
    std::uint32_t cache_count_rva{},cache_data_rva{};
};
bool configure_fixture(const FixtureProfile&, bool consent) noexcept;
#endif
}

// Game/script callback only. These report profile support and queue acceptance,
// never visual success, ownership or compatibility with an arbitrary body.
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_merge_capability() noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_remove_capability() noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_policy(
    std::uint32_t key, std::uint32_t state) noexcept;
extern "C" __declspec(dllexport) int pm_merge_clothing_kit(
    std::uint64_t ped_pointer, std::uint64_t descriptor_low, std::uint32_t descriptor_high) noexcept;
extern "C" __declspec(dllexport) int pm_remove_clothing_kit(
    std::uint64_t ped_pointer, std::uint32_t key, std::uint32_t state) noexcept;

// Separate, explicit native body-detail experiments. Neither pair is a garment
// or a required Mandy identity selection. The caller must verify the actual
// logical persona, model and body markers before selecting a subject's recipe.
// Merge accepts exact legacy flagsFF030401 or actor-derived experimentFF0F0401;
// the caller records the requested mask. Clothing/identity flags stay unchanged.
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_capability() noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_policy(
    std::uint32_t key, std::uint32_t state) noexcept;
// Read-only preflight while the caller holds the prepared Task pin AND lease.
// Zero is a valid empty request; UINT32_MAX means invalid/unqualified/unstable.
// No engine function, queue, callback or reference count is changed.
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_definition_count(
    std::uint64_t descriptor_low,std::uint32_t descriptor_high) noexcept;
// 1 = one exact key/state/category resolved record, 0 = absent, MAX = invalid.
extern "C" __declspec(dllexport) std::uint32_t pm_body_detail_definition_present(
    std::uint64_t descriptor_low,std::uint32_t descriptor_high) noexcept;
extern "C" __declspec(dllexport) int pm_merge_body_detail(
    std::uint64_t ped_pointer, std::uint64_t descriptor_low, std::uint32_t descriptor_high) noexcept;
extern "C" __declspec(dllexport) int pm_remove_body_detail(
    std::uint64_t ped_pointer, std::uint32_t key, std::uint32_t state) noexcept;
