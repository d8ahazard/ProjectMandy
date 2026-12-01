#include "transient.hpp"
#include "appearance.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>

namespace pm::appearance::transient {
namespace {
struct Profile {
    std::uint32_t timestamp, rva, bytes;
    std::array<unsigned char, 32> fingerprint;
};
// Interoperability identities only: no title instructions or extracted objects.
constexpr Profile supported{1794606036, 0x19e4e60, 151,
    {0xcd,0x35,0xa9,0xfb,0x4a,0x45,0x1c,0xea,0x19,0x86,0x53,0xcd,0x79,0xd9,0x6e,0x9a,
     0x13,0xb7,0x05,0x00,0x9b,0x6a,0x2b,0xc7,0x60,0xc6,0x8b,0xb5,0x22,0x10,0x59,0x02}};
struct Span {
    std::uint32_t rva, bytes;
    std::array<unsigned char, 32> fingerprint;
};
// Mode copying, dispatcher and merge constructor, separately fingerprinted.
constexpr std::array<Span, 4> merge_profile{{
    {0x6fbc0, 33,
     {0xcd,0x89,0x2a,0x20,0x17,0xa6,0x93,0xb1,0xe0,0xbb,0xf3,0x97,0xfa,0x07,0x6b,0xb8,0xab,0xdd,0xd8,0x15,0x96,0xbb,0xc0,0x43,0xeb,0xfe,0x72,0xc2,0x6c,0xa4,0xf9,0xa9}},
    {0xfe8650, 231,
     {0xd0,0xf1,0xa0,0xd9,0x02,0x62,0x39,0xe1,0xd8,0x77,0xa1,0x25,0xc8,0x6c,0xc7,0x1b,0x0e,0x76,0xc1,0x4c,0xae,0x53,0xc2,0xc0,0x12,0x7c,0xfa,0x16,0x44,0x6f,0xbf,0x5a}},
    {0x118dd90, 121,
     {0x82,0xd3,0x49,0x3f,0x93,0x69,0xca,0xb0,0x20,0xfc,0xbc,0x08,0xcd,0x0e,0xa9,0x9a,0x0c,0x49,0x95,0x7f,0xaa,0x13,0x17,0xe8,0xc0,0x96,0x37,0x34,0x9b,0xea,0xa1,0x2d}},
    {0x118e2b0, 1275,
     {0x46,0xb6,0x8c,0xec,0x02,0xd1,0xb7,0xae,0x23,0x6b,0x75,0x28,0x0a,0xb3,0x77,0xf5,0x76,0x33,0x57,0x37,0xc9,0xa9,0x71,0x9a,0x54,0xda,0xaf,0x92,0x25,0x6d,0x49,0x9e}}
}};
constexpr std::array<std::uint32_t, 27> identity_kits{
    0xda41b1ae,0x9342c964,0xadb206b7,0x9a20772d,0x806b7d17,0x2d338191,
    0x7733f39e,0x8ee41e40,0xbdee046e,0xa28df068,0x14e0819e,0xe50b1137,
    0xe2cf81e3,0x78dbdd55,0x1959e557,0xa58d2940,0xe98904df,0x75d96b01,
    0xca9a0cef,0xba26c63b,0xe180d739,0x03ff7512,0x53f9a174,0x0a2d00a2,
    0x72c83830,0x4f8b73eb,0x5d788b10}; // Hair shape and separate Mandy haircolor leaf.
struct Binding {
    std::uintptr_t base = 0;
    std::uint64_t size = 0;
    Profile profile = supported;
    std::array<Span, 4> merge_spans = merge_profile;
    bool consent = false;
};
Binding binding;
std::mutex access;
struct PreserveError {
    DWORD value = GetLastError();
    ~PreserveError() { SetLastError(value); }
};

bool readable(const void* address, std::size_t bytes) noexcept {
    auto cursor = reinterpret_cast<std::uintptr_t>(address);
    if (!bytes || cursor < 0x10000 || cursor > (std::numeric_limits<std::uintptr_t>::max)() - bytes)
        return false;
    const auto end = cursor + bytes;
    for (unsigned regions = 0; cursor < end && regions < 64; ++regions) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(cursor), &info, sizeof(info)) || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(info.Protect &
              (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
               PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return false;
        const auto region = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        if (!info.RegionSize || region > (std::numeric_limits<std::uintptr_t>::max)() - info.RegionSize)
            return false;
        const auto next = region + info.RegionSize;
        if (next <= cursor) return false;
        cursor = (std::min)(next, end);
    }
    return cursor == end;
}
bool copy_read(const void* source, void* destination, std::size_t bytes) noexcept {
    if (!readable(source, bytes)) return false;
    __try {
        std::memcpy(destination, source, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool valid_span(const Binding& value, const Span& span) noexcept {
    if (!span.bytes || span.bytes > 2048 || span.rva > value.size || span.bytes > value.size - span.rva)
        return false;
    MEMORY_BASIC_INFORMATION code_region{};
    if (!VirtualQuery(reinterpret_cast<void*>(value.base + span.rva), &code_region, sizeof(code_region)) ||
        code_region.State != MEM_COMMIT || (code_region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
        !(code_region.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
        return false;
    std::array<unsigned char, 2048> bytes{};
    if (!copy_read(reinterpret_cast<void*>(value.base + span.rva), bytes.data(), span.bytes)) return false;
    std::array<unsigned char, 32> digest{};
    return pm::appearance::sha256(bytes.data(), span.bytes, digest) && digest == span.fingerprint;
}
bool valid_profile(const Binding& value) noexcept {
    if (!value.base || value.size < sizeof(IMAGE_DOS_HEADER) || value.size > UINT32_MAX ||
        value.base > (std::numeric_limits<std::uintptr_t>::max)() - value.size || value.profile.bytes == 0 ||
        value.profile.bytes > 256 || value.profile.rva > value.size ||
        value.profile.bytes > value.size - value.profile.rva) return false;
    IMAGE_DOS_HEADER dos{};
    if (!copy_read(reinterpret_cast<void*>(value.base), &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < 0 || dos.e_lfanew > 4096 || static_cast<std::uint64_t>(dos.e_lfanew) > value.size ||
        sizeof(IMAGE_NT_HEADERS64) > value.size - static_cast<std::uint64_t>(dos.e_lfanew)) return false;
    IMAGE_NT_HEADERS64 nt{};
    if (!copy_read(reinterpret_cast<void*>(value.base + static_cast<std::uint32_t>(dos.e_lfanew)), &nt, sizeof(nt)) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt.FileHeader.TimeDateStamp != value.profile.timestamp || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.OptionalHeader.SizeOfImage != value.size) return false;
    return valid_span(value, Span{value.profile.rva, value.profile.bytes, value.profile.fingerprint});
}
bool valid_merge_profile(const Binding& value) noexcept {
    if (!valid_profile(value)) return false;
    for (const auto& span : value.merge_spans)
        if (!valid_span(value, span)) return false;
    return true;
}
bool owned_descriptor(const Descriptor& value) noexcept {
    // The measured Mandy catalogue is owner0, false-policy Kind1.
    // A full outfit or arbitrary category/state can never pass this boundary.
    return value.state == 0x44e21c90 && value.flags == 0xff030401 &&
        std::find(identity_kits.begin(), identity_kits.end(), value.key) != identity_kits.end();
}
using EngineApply = bool (*)(void*, const Descriptor*, std::uint8_t, void*,
                             const EmptyCapture*, const EmptyCapture*);
int call_engine(EngineApply call, void* ped, const Descriptor* descriptor, std::uint8_t mode,
                const EmptyCapture* first, const EmptyCapture* second) noexcept {
    __try {
        // Exact existing engine caller shape. The public native's subsequent
        // perschar/outfit-selector mutation is intentionally outside this call.
        return static_cast<int>(call(ped, descriptor, mode, nullptr, first, second)
            ? ApplyResult::Accepted : ApplyResult::EngineRejected);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return static_cast<int>(ApplyResult::EngineFault);
    }
}
bool configure_profile(void* base, std::uint64_t size, const Profile& profile, bool consent,
                       const std::array<Span, 4>& spans = merge_profile) noexcept {
    std::lock_guard lock(access);
    binding = {};
    const Binding proposed{reinterpret_cast<std::uintptr_t>(base), size, profile, spans, consent};
    if (!valid_profile(proposed)) return false;
    HMODULE owner = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&pm_apply_identity_kit), &owner)) return false;
    binding = proposed;
    return true;
}
}

bool configure(void* base, std::uint64_t size, bool consent) noexcept {
    PreserveError error;
    return configure_profile(base, size, supported, consent);
}
std::uint32_t capability() noexcept {
    PreserveError error;
    std::lock_guard lock(access);
    return valid_profile(binding) ? 1u : 0u;
}
std::uint32_t merge_capability() noexcept {
    PreserveError error;
    std::lock_guard lock(access);
    return valid_merge_profile(binding) ? 1u : 0u;
}
int apply(std::uint64_t pointer, std::uint64_t low, std::uint32_t high, bool merging = false) noexcept {
    PreserveError error;
    std::lock_guard lock(access);
    if (!binding.base) return static_cast<int>(ApplyResult::Unconfigured);
    if (!(merging ? valid_merge_profile(binding) : valid_profile(binding)))
        return static_cast<int>(ApplyResult::UnsupportedImage);
    if (!binding.consent) return static_cast<int>(ApplyResult::ExperimentalConsentRequired);
    const Descriptor descriptor{static_cast<std::uint32_t>(low), static_cast<std::uint32_t>(low >> 32), high};
    if (!owned_descriptor(descriptor)) return static_cast<int>(ApplyResult::InvalidDescriptor);
    if (pointer > (std::numeric_limits<std::uintptr_t>::max)() - 0xa0)
        return static_cast<int>(ApplyResult::InvalidPed);
    auto* ped = reinterpret_cast<void*>(static_cast<std::uintptr_t>(pointer));
    std::uint32_t handle = 0;
    if (!readable(ped, 0xa0) || !copy_read(static_cast<unsigned char*>(ped) + 0x9c, &handle, sizeof(handle)) ||
        (handle & 0x3e0000) != 0x60000) return static_cast<int>(ApplyResult::InvalidPed);
    const EmptyCapture first{}, second{};
    return call_engine(reinterpret_cast<EngineApply>(binding.base + binding.profile.rva), ped, &descriptor,
                       static_cast<std::uint8_t>(merging ? 1 : 2), &first, &second);
}

#ifdef PM_APPEARANCE_TEST
bool configure_fixture(const FixtureProfile& profile, bool consent) noexcept {
    PreserveError error;
    return configure_profile(profile.image_base, profile.image_size,
        Profile{profile.timestamp, profile.rva, profile.bytes, profile.fingerprint}, consent);
}
bool configure_merge_fixture(const FixtureProfile& profile, const std::array<FixtureSpan, 4>& input,
                             bool consent) noexcept {
    PreserveError error;
    std::array<Span, 4> spans{};
    for (std::size_t i = 0; i < spans.size(); ++i)
        spans[i] = Span{input[i].rva, input[i].bytes, input[i].fingerprint};
    return configure_profile(profile.image_base, profile.image_size,
        Profile{profile.timestamp, profile.rva, profile.bytes, profile.fingerprint}, consent, spans);
}
#endif
}

extern "C" __declspec(dllexport) std::uint32_t pm_identity_apply_capability() noexcept {
    return pm::appearance::transient::capability();
}
extern "C" __declspec(dllexport) int pm_apply_identity_kit(
    std::uint64_t ped_pointer, std::uint64_t descriptor_low, std::uint32_t descriptor_high) noexcept {
    return pm::appearance::transient::apply(ped_pointer, descriptor_low, descriptor_high);
}
extern "C" __declspec(dllexport) std::uint32_t pm_identity_merge_capability() noexcept {
    return pm::appearance::transient::merge_capability();
}
extern "C" __declspec(dllexport) int pm_merge_identity_kit(
    std::uint64_t ped_pointer, std::uint64_t descriptor_low, std::uint32_t descriptor_high) noexcept {
    return pm::appearance::transient::apply(ped_pointer, descriptor_low, descriptor_high, true);
}
