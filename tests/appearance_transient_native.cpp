#include <windows.h>
#include "appearance/appearance.hpp"
#include "appearance/transient.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace t = pm::appearance::transient;
namespace {
unsigned checks = 0, calls = 0;
bool fixture_accepts = true, fault = false, exact = false;
void* expected_ped = nullptr;
std::uint32_t expected_flags = 0xff030401;
std::uint32_t expected_key = 0xda41b1ae;
std::uint8_t expected_mode = 2;
void check(bool value, const char* message) {
    ++checks;
    if (!value) { std::fprintf(stderr, "FAILED transient: %s\n", message); std::exit(1); }
}
__declspec(noinline) bool selected_fixture(void* ped, const t::Descriptor* descriptor, std::uint8_t mode,
    void* context, const t::EmptyCapture* first, const t::EmptyCapture* second) {
    ++calls;
    const t::EmptyCapture empty{};
    exact = ped == expected_ped && descriptor->key == expected_key && descriptor->state == 0x44e21c90 &&
        descriptor->flags == expected_flags && mode == expected_mode && !context && first && second && first != second &&
        !std::memcmp(first, &empty, sizeof(empty)) && !std::memcmp(second, &empty, sizeof(empty));
    SetLastError(0xdeadbeef);
    if (fault) RaiseException(0xe0000042, 0, 0, nullptr);
    return fixture_accepts;
}
t::FixtureProfile profile() {
    auto* base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    t::FixtureProfile value{base, nt->OptionalHeader.SizeOfImage, nt->FileHeader.TimeDateStamp,
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&selected_fixture) -
            reinterpret_cast<std::uintptr_t>(base)), 64, {}};
    check(pm::appearance::sha256(&selected_fixture, value.bytes, value.fingerprint), "fixture hash");
    return value;
}
int apply(std::uint64_t ped, std::uint32_t key = 0xda41b1ae,
          std::uint32_t state = 0x44e21c90, std::uint32_t flags = 0xff030401) {
    return pm_apply_identity_kit(ped, static_cast<std::uint64_t>(state) << 32 | key, flags);
}
int merge(std::uint64_t ped, std::uint32_t key = 0xda41b1ae,
          std::uint32_t state = 0x44e21c90, std::uint32_t flags = 0xff030401) {
    return pm_merge_identity_kit(ped, static_cast<std::uint64_t>(state) << 32 | key, flags);
}
}

unsigned test_transient_appearance() {
    check(pm_identity_apply_capability() == 0, "unconfigured capability refused");
    check(pm_identity_merge_capability() == 0, "unconfigured merge capability refused");
    check(apply(0) == static_cast<int>(t::ApplyResult::Unconfigured), "unconfigured call refused");
    check(merge(0) == static_cast<int>(t::ApplyResult::Unconfigured), "unconfigured merge refused");
    auto value = profile();
    check(!t::configure(value.image_base, value.image_size, true), "production profile refuses fixture image");
    auto bad = value;
    bad.fingerprint[0] ^= 1;
    check(!t::configure_fixture(bad, true), "wrong helper hash refused");
    bad = value; bad.timestamp ^= 1;
    check(!t::configure_fixture(bad, true), "wrong PE timestamp refused");
    bad = value; bad.rva = static_cast<std::uint32_t>(value.image_size - 1);
    check(!t::configure_fixture(bad, true), "out of image helper refused");
    SetLastError(0x12345678);
    check(t::configure_fixture(value, false), "fixture configured without enabling calls");
    check(GetLastError() == 0x12345678, "configuration preserves LastError");
    check(pm_identity_apply_capability() == 1, "profile capability independent of experiment consent");
    check(GetLastError() == 0x12345678, "capability preserves LastError");
    check(apply(0) == static_cast<int>(t::ApplyResult::ExperimentalConsentRequired), "unapproved call refused");
    check(t::configure_fixture(value, true), "fixture enabled");
    alignas(16) std::array<unsigned char, 0xa0> ped{};
    std::uint32_t handle = 0x60001;
    std::memcpy(ped.data() + 0x9c, &handle, sizeof(handle));
    expected_ped = ped.data();
    const auto pointer = reinterpret_cast<std::uint64_t>(ped.data());
    SetLastError(0x33445566);
    check(apply(pointer) == 0 && calls == 1 && exact, "exact six-argument ABI and empty captures");
    check(GetLastError() == 0x33445566, "engine LastError does not leak through bridge");
    for (const auto flags : {0xff030404u, 0xff030411u, 0xff030421u, 0xff0f0401u, 0xff030001u})
        check(apply(pointer, 0xda41b1ae, 0x44e21c90, flags) == static_cast<int>(t::ApplyResult::InvalidDescriptor),
              "outfit, wrong owner, flags and policy rejected");
    check(apply(pointer, 1) == static_cast<int>(t::ApplyResult::InvalidDescriptor), "unowned kit refused");
    check(apply(pointer, 0xda41b1ae, 1) == static_cast<int>(t::ApplyResult::InvalidDescriptor), "unexpected state refused");
    check(apply(0) == static_cast<int>(t::ApplyResult::InvalidPed), "null ped refused");
    check(apply(1) == static_cast<int>(t::ApplyResult::InvalidPed), "unreadable ped refused");
    check(apply(UINT64_MAX) == static_cast<int>(t::ApplyResult::InvalidPed), "overflow pointer refused");
    handle = 0x20001; std::memcpy(ped.data() + 0x9c, &handle, sizeof(handle));
    check(apply(pointer) == static_cast<int>(t::ApplyResult::InvalidPed), "non-ped ECS class refused");
    handle = 0x60001; std::memcpy(ped.data() + 0x9c, &handle, sizeof(handle));
    check(calls == 1, "all invalid calls stopped before engine");
    fixture_accepts = false;
    check(apply(pointer) == static_cast<int>(t::ApplyResult::EngineRejected), "engine refusal reported");
    fixture_accepts = true; fault = true;
    check(apply(pointer) == static_cast<int>(t::ApplyResult::EngineFault), "SEH fault contained");
    check(GetLastError() == 0x33445566, "fault path preserves LastError");
    fault = false;
    check(apply(pointer) == 0 && exact, "bridge remains callable after contained fault");
    check(pm_identity_merge_capability() == 0, "primary helper alone cannot qualify merge");
    check(merge(pointer) == static_cast<int>(t::ApplyResult::UnsupportedImage), "unqualified merge stopped before engine");
    std::array<t::FixtureSpan, 4> spans{};
    for (auto& span : spans) span = {value.rva, value.bytes, value.fingerprint};
    check(t::configure_merge_fixture(value, spans, true), "all five synthetic merge spans configured");
    SetLastError(0x33445566);
    check(pm_identity_merge_capability() == 1, "merge requires all five known spans");
    check(GetLastError() == 0x33445566, "merge capability preserves LastError");
    expected_mode = 1;
    check(merge(pointer) == 0 && exact, "normal queued mode1 ABI and both empty captures forwarded");
    check(GetLastError() == 0x33445566, "merge submission preserves LastError");
    const auto before_invalid_merge = calls;
    check(merge(pointer, 0xda41b1ae, 0x44e21c90, 0xff030404) ==
        static_cast<int>(t::ApplyResult::InvalidDescriptor), "merge rejects full-outfit descriptor");
    check(merge(pointer, 1) == static_cast<int>(t::ApplyResult::InvalidDescriptor), "merge rejects unowned kit");
    check(merge(pointer, 0xda41b1ae, 1) == static_cast<int>(t::ApplyResult::InvalidDescriptor), "merge rejects unexpected state");
    check(merge(0) == static_cast<int>(t::ApplyResult::InvalidPed), "merge rejects missing ped");
    check(calls == before_invalid_merge, "invalid merges stopped before engine");
    fixture_accepts = false;
    check(merge(pointer) == static_cast<int>(t::ApplyResult::EngineRejected), "merge queue refusal reported");
    fixture_accepts = true; fault = true;
    check(merge(pointer) == static_cast<int>(t::ApplyResult::EngineFault), "merge SEH fault contained");
    check(GetLastError() == 0x33445566, "merge fault preserves LastError");
    fault = false;
    for (std::size_t i = 0; i < spans.size(); ++i) {
        auto mismatched = spans;
        mismatched[i].fingerprint[0] ^= 1;
        check(t::configure_merge_fixture(value, mismatched, true), "primary profile remains independently usable");
        check(pm_identity_merge_capability() == 0, "each missing merge fingerprint refuses capability");
        check(merge(pointer) == static_cast<int>(t::ApplyResult::UnsupportedImage), "each missing merge fingerprint blocks submission");
    }
    check(t::configure_merge_fixture(value, spans, false), "merge fixture profile without consent");
    check(merge(pointer) == static_cast<int>(t::ApplyResult::ExperimentalConsentRequired), "merge consent gate enforced");
    check(t::configure_merge_fixture(value, spans, true), "merge fixture restored");
    expected_mode = 2;
    check(apply(pointer) == 0 && exact, "old replacement export remains separate mode2");
    expected_mode = 1;
    check(merge(pointer) == 0 && exact, "new merge export remains mode1 after replacement call");
    expected_key = 0x5d788b10;
    check(merge(pointer, expected_key) == 0 && exact, "measured separate Mandy haircolor leaf accepted through mode1");
    check(merge(pointer, expected_key, 1) == static_cast<int>(t::ApplyResult::InvalidDescriptor),
          "haircolor only accepts the measured Mandy state");
    check(merge(pointer, 0x09002d44) == static_cast<int>(t::ApplyResult::InvalidDescriptor),
          "Lucia haircolor is not an authorized Mandy identity leaf");
    expected_key = 0xda41b1ae;
    bad = value; bad.fingerprint[0] ^= 1;
    check(!t::configure_fixture(bad, true) && pm_identity_apply_capability() == 0 && pm_identity_merge_capability() == 0,
          "failed requalification clears both capabilities");
    std::printf("%u transient checks passed; original native fixture only.\n", checks);
    return checks;
}
