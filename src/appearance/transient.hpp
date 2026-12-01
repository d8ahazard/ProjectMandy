#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace pm::appearance::transient {
struct Descriptor {
    std::uint32_t key, state, flags;
};
static_assert(sizeof(Descriptor) == 12);
struct alignas(32) EmptyCapture {
    std::array<std::uint8_t, 32> bytes{};
};
static_assert(sizeof(EmptyCapture) == 32);

enum class ApplyResult : int {
    Accepted = 0, Unconfigured, UnsupportedImage, InvalidDescriptor,
    InvalidPed, EngineRejected, EngineFault, ExperimentalConsentRequired
};

// Called by the host once the prepared title is mapped, before guest entry.
// This installs no hook and writes no title memory.
bool configure(void* image_base, std::uint64_t image_size, bool experimental_consent) noexcept;

#ifdef PM_APPEARANCE_TEST
struct FixtureProfile {
    void* image_base;
    std::uint64_t image_size;
    std::uint32_t timestamp, rva, bytes;
    std::array<unsigned char, 32> fingerprint;
};
bool configure_fixture(const FixtureProfile&, bool experimental_consent) noexcept;
struct FixtureSpan {
    std::uint32_t rva, bytes;
    std::array<unsigned char, 32> fingerprint;
};
bool configure_merge_fixture(const FixtureProfile&, const std::array<FixtureSpan, 4>&,
                             bool experimental_consent) noexcept;
#endif
}

// Only invoke from the host's game/script callback. CPed comes from the SDK's
// entity_ptr(ref), never a guessed or stored cross-session engine pointer.
extern "C" __declspec(dllexport) std::uint32_t pm_identity_apply_capability() noexcept;
extern "C" __declspec(dllexport) int pm_apply_identity_kit(
    std::uint64_t ped_pointer, std::uint64_t descriptor_low,
    std::uint32_t descriptor_high) noexcept;

// Profile capability only: acceptance and garment retention require live checks.
// This separate route submits the normal queued merge operation (mode1).
extern "C" __declspec(dllexport) std::uint32_t pm_identity_merge_capability() noexcept;
extern "C" __declspec(dllexport) int pm_merge_identity_kit(
    std::uint64_t ped_pointer, std::uint64_t descriptor_low,
    std::uint32_t descriptor_high) noexcept;
