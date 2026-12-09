#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// Original Project Mandy hook adapter. No engine objects or proprietary layouts
// are declared here. A model-key alias is a diagnostic, NOT wardrobe retention.
namespace pm::appearance {
inline constexpr std::uint64_t lucia_key = 0x6b13b6b43f959856ull;
inline constexpr std::uint64_t mandy_key = 0x95460bfdb3907738ull;
enum class Mode : std::uint32_t { Off, Observe, ExperimentalModelAlias, ExperimentalCallerAlias };
enum class Status : std::uint32_t {
    Disabled, Installed, AlreadyInstalled, InvalidArgument, UnsupportedImage,
    FingerprintMismatch, ExperimentalConsentRequired, CallerScopeRequired,
    HashFailure, HookInitializeFailed, HookCreateFailed, PinFailed, HookEnableFailed,
    RequestScopeRequired
};
struct Config {
    void* image_base = nullptr;
    std::uint64_t image_size = 0;
    Mode mode = Mode::Off;
    bool experimental_consent = false;
    // Return-address RVAs, not call-instruction RVAs. Copied at startup. Max 64.
    const std::uint32_t* appearance_return_rvas = nullptr;
    std::size_t appearance_return_rva_count = 0;
    const std::uint32_t* request_return_rvas = nullptr;
    std::size_t request_return_rva_count = 0;
};
struct Result { Status status = Status::Disabled; int hook_status = 0; };
struct Snapshot {
    Mode mode = Mode::Off;
    bool installed = false;
    bool wardrobe_retention_verified = false; // Deliberately never inferred from a lookup.
    bool global_scene_coverage_verified = false;
    std::uint64_t lucia_requests = 0, mandy_requests = 0, remapped = 0;
    std::uint64_t fallback = 0, recursive_passthrough = 0, event_overflow = 0;
    std::uint64_t in_flight = 0;
    std::uint64_t model_requests = 0, model_requests_remapped = 0;
};
struct Event {
    std::uint64_t requested_key = 0, effective_key = 0;
    std::uint32_t caller_return_rva = 0;
    bool remapped = false, fallback = false, found = false, out_index_present = false;
    std::uint8_t query_mode = 0;
    bool streaming_request = false;
    std::uint32_t request_flags = 0;
};
inline constexpr unsigned event_capacity = 512;
// Call before guest entry, not from DllMain. Module is pinned on installation.
// If the existing ScriptHook lookup observer is on, this hook can conflict;
// explicitly leave SHVI_MODEL_LOOKUP_TRACE=0 in a Project Mandy run.
Result attach(const Config&) noexcept;
Status set_mode(Mode, bool experimental_consent) noexcept;
// Captured once per outer lookup/request. Caller supplies locally qualified
// interoperability metadata; this grants no visual or wardrobe authority.
bool select_replacement(std::uint64_t model,bool experimental_consent) noexcept;
std::uint64_t selected_replacement() noexcept;
Snapshot snapshot() noexcept;
bool event(unsigned index, Event& out) noexcept;
const char* status_name(Status) noexcept;
const char* mode_name(Mode) noexcept;
bool sha256(const void*, std::size_t, std::array<unsigned char,32>&) noexcept;

#ifdef PM_APPEARANCE_TEST
struct FixtureProfile {
    void* image_base;
    std::uint64_t image_size;
    std::uint32_t timestamp, rva, bytes;
    std::array<unsigned char,32> fingerprint;
    std::uint32_t request_rva = 0, request_bytes = 0;
    std::array<unsigned char,32> request_fingerprint{};
};
Result attach_fixture(const Config&, const FixtureProfile&) noexcept;
// Test only. All callers must have joined before this is invoked.
bool detach_fixture_when_quiescent() noexcept;
#endif
}
