#include "../src/trainer/selective_preview.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
struct ScriptCall {
    std::uint32_t entry{};
    std::vector<std::uint64_t> args;
    std::uint64_t object{};
};
struct Event {
    std::string kind;
    std::uint64_t key{};
};
struct Harness;
Harness* current{};
struct Harness : mandy::NativePort {
    mandy::HostApi api{};
    mandy::Entity ped{0x123456789abcdef0ull, 0xfedcba9876543210ull};
    std::uint32_t persona{0xd058819f};
    bool blocked{}, assets_ready{true}, next_child_pending{}, fail_apply{}, readback_works{true};
    bool release_throws{};
    bool replace_selections{}, reset_after_first_final_sweep{}, reset_on_provider_release{};
    std::uint64_t type{0x210000}, base_type{0x220000};
    std::map<std::uint64_t, unsigned char> memory;
    std::map<std::uint32_t, std::uint32_t> selected;
    std::map<std::uint64_t, std::uint64_t> pin_objects;
    std::vector<ScriptCall> script_calls;
    std::vector<Event> events;
    std::vector<mandy::OutfitDescriptor> releases;
    std::vector<std::vector<std::uint64_t>> readbacks;
    unsigned applies{};
    unsigned full_sweeps{}, sweep_queries{};

    Harness() {
        current = this;
        api.size = sizeof(api); api.major = 1; api.minor = 7;
        api.game_build = []() -> std::uint32_t { return mandy::kAppearanceBuild; };
        api.is_blocked = []() -> int { return current->blocked ? 1 : 0; };
        api.script_function_call = [](std::uint32_t program, std::uint32_t entry,
                                      const std::uint64_t* args, std::uint32_t count,
                                      std::uint64_t* out, std::uint32_t returns) -> int {
            check(program == mandy::kAppearanceProgram && returns == 1, "fixed program/return contract");
            return current->script(entry, args, count, out);
        };
        api.script_object_pin = [](std::uint64_t object, std::uint64_t* out) -> int {
            *out = object + 0x800000;
            current->pin_objects[*out] = object;
            current->events.push_back({"pin", object}); return 0;
        };
        api.script_object_unpin = [](std::uint64_t pin) -> int {
            auto found = current->pin_objects.find(pin);
            check(found != current->pin_objects.end(), "pin unpinned only once");
            current->events.push_back({"unpin", found->second});
            current->pin_objects.erase(found); return 0;
        };
        put(type + 0x18, std::uint32_t{0x2e391c0b});
        put(type + 0x1c, std::uint32_t{0xf80});
        put(type + 0x20, base_type);
        put(type + 0x34, std::uint32_t{0x8000002f});
        put(type + 0x70, std::uint32_t{0x04030020});
        put(base_type + 0x18, std::uint32_t{0x478e07d0});
        put(base_type + 0x1c, std::uint32_t{0x8000002e});
    }
    template<class T> void put(std::uint64_t address, T value) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
        for (std::size_t i = 0; i < sizeof(T); ++i) memory[address + i] = bytes[i];
    }
    bool read(std::uint64_t address, void* output, std::size_t size) {
        auto* bytes = static_cast<unsigned char*>(output);
        for (std::size_t i = 0; i < size; ++i) {
            auto found = memory.find(address + i);
            if (found == memory.end()) return false;
            bytes[i] = found->second;
        }
        return true;
    }
    mandy::MemoryReader reader() {
        return [this](auto address, auto output, auto size) { return read(address, output, size); };
    }
    mandy::SelectivePreview::Apply adapter() {
        return [this](mandy::Entity target, mandy::OutfitDescriptor descriptor) {
            check(target.lo == ped.lo && target.hi == ped.hi, "full target preserved");
            check(descriptor.low != 0xd7c0cdffefe7506bull, "full provider must never be applied");
            ++applies;
            const auto kit = static_cast<std::uint32_t>(descriptor.low);
            events.push_back({"apply", kit});
            if (fail_apply) return false;
            if (readback_works) {
                // This reproduces the measured pointwise adapter: each call
                // replaces the entire active selection, despite preserving the
                // logical story outfit selector and passing its own readback.
                if (replace_selections) selected.clear();
                selected[kit] = static_cast<std::uint32_t>(descriptor.low >> 32);
            }
            return true;
        };
    }
    int script(std::uint32_t entry, const std::uint64_t* args, std::uint32_t count, std::uint64_t* out) {
        ScriptCall call{entry, {args, args + count}, 0x400000 + 0x100 * (script_calls.size() + 1)};
        const bool provider = entry == mandy::kAppearanceEntry;
        if (provider) {
            check(count == 3 && args[0] == 0x95460bfdb3907738ull && args[1] == 0xefe7506b && !args[2],
                  "fixed provider arguments");
        } else {
            check(entry == 0x13ac0 && count == 5 && !args[0] && args[2] == mandy::SelectivePreview::kState &&
                  !args[3] && !args[4], "fixed owner/state/flags/cancel child arguments");
        }
        put(call.object, type);
        put(call.object + 0x12, static_cast<std::uint8_t>(provider || !next_child_pending ? 5 : 3));
        const auto low = provider ? 0xd7c0cdffefe7506bull :
            (static_cast<std::uint64_t>(mandy::SelectivePreview::kState) << 32) | args[1];
        put(call.object + 0x28, low);
        put(call.object + 0x30, std::uint32_t{provider ? 0x0404u : 0x030401u});
        *out = call.object;
        script_calls.push_back(call);
        events.push_back({provider ? "provider" : "child", call.object});
        return 0;
    }
    bool available(std::string_view) const override { return true; }
    bool available_hash(std::uint64_t) const override { return true; }
    mandy::Slots call(std::string_view name, std::initializer_list<std::uint64_t>) override {
        mandy::Slots out{};
        if (name == "GET_PLAYER_INDEX") out[0] = 0;
        if (name == "VI_GET_PLAYER_CHARACTER_HASH") out[0] = persona;
        if (name == "PLAYER_PED_ID") std::memcpy(out.data(), &ped, sizeof(ped));
        if (name == "DOES_ENTITY_EXIST" || name == "IS_ENTITY_A_PED") out[0] = 1;
        return out;
    }
    mandy::Slots call_hash(std::uint64_t hash, std::span<const std::uint64_t> args) override {
        mandy::Slots out{};
        if (hash == mandy::kOutfitReadyNative) { check(args.size() == 2, "readiness packed ABI"); out[0] = assets_ready; }
        else if (hash == mandy::kOutfitReleaseNative) {
            check(args.size() == 2, "release packed ABI");
            releases.push_back({args[0], static_cast<std::uint32_t>(args[1])});
            events.push_back({"release", args[0]});
            if (reset_on_provider_release && args[0] == 0xd7c0cdffefe7506bull) selected.clear();
            if (release_throws) throw std::runtime_error("uncertain void transport");
        } else if (hash == mandy::SelectivePreview::kReadbackNative) {
            check(args.size() == 3 && args[0] == ped.lo && args[1] == ped.hi, "readback Entity16/kit ABI");
            readbacks.emplace_back(args.begin(), args.end());
            out[0] = selected[static_cast<std::uint32_t>(args[2])];
            if (applies == mandy::SelectivePreview::kIdentityKits.size()) {
                if (args[2] == mandy::SelectivePreview::kIdentityKits.front()) sweep_queries = 1;
                else if (sweep_queries) ++sweep_queries;
                if (sweep_queries == mandy::SelectivePreview::kIdentityKits.size()) { ++full_sweeps; sweep_queries = 0; }
            }
            if (reset_after_first_final_sweep && full_sweeps == 1 && sweep_queries == 0) {
                // Let that first sweep appear correct, then reset before the
                // next callback to test stability rather than a single sample.
                selected.clear();
                selected[mandy::SelectivePreview::kIdentityKits.back()] = mandy::SelectivePreview::kState;
            }
        } else throw std::runtime_error("unexpected native path");
        return out;
    }
};

void tick(mandy::SelectivePreview& preview, std::uint64_t& now, unsigned count = 1) {
    for (unsigned i = 0; i < count; ++i) { preview.advance(now); now += 100; }
}
void finish(mandy::SelectivePreview& preview, std::uint64_t& now) {
    for (unsigned i = 0; preview.active() && i < 2000; ++i) tick(preview, now);
    check(!preview.active(), "operation reaches measured terminal cleanup");
}
void until_child(mandy::SelectivePreview& preview, Harness& h, std::uint64_t& now) {
    for (unsigned i = 0; h.script_calls.size() < 2 && i < 20; ++i) tick(preview, now);
    check(h.script_calls.size() == 2, "provider completed before first child");
}

void completed_sequence() {
    check(mandy::SelectivePreview::kIdentityKits.back() == 0x5d788b10, "measured Mandy hair color is included as an identity leaf");
    Harness h;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{};
    check(preview.begin(h.type, now), "qualified sequence starts");
    finish(preview, now);
    check(preview.stage() == "states-confirmed" && preview.confirmed_leaves() == mandy::SelectivePreview::kIdentityKits.size() && preview.coexistence_verified(),
          "all identity selections coexist across stable final sweeps");
    check(preview.completed_steps() == mandy::SelectivePreview::kIdentityKits.size() && h.full_sweeps == 4,
          "fresh full sweeps before and after provider cleanup are independent of historical checks");
    check(h.applies == mandy::SelectivePreview::kIdentityKits.size() && h.script_calls.size() == (mandy::SelectivePreview::kIdentityKits.size() + 1) && h.releases.size() == (mandy::SelectivePreview::kIdentityKits.size() + 1), "two-level lease accounting");
    check(h.pin_objects.empty() && !preview.lease_held(), "all terminal pins and leases drained");
    check(h.releases.back().low == 0xd7c0cdffefe7506bull, "catalogue provider released last");
    for (std::size_t i = 0; i < mandy::SelectivePreview::kIdentityKits.size(); ++i) {
        check(h.script_calls[i + 1].args[1] == mandy::SelectivePreview::kIdentityKits[i], "fixed kit order");
        check(std::count_if(h.readbacks.begin(), h.readbacks.end(), [&](const auto& row) {
            return row[2] == mandy::SelectivePreview::kIdentityKits[i]; }) >= 6,
            "each kit has precheck, post-apply readback and four final sweep reads");
        const auto key = h.releases[i].low;
        const auto object = h.script_calls[i + 1].object;
        auto release = std::find_if(h.events.begin(), h.events.end(), [&](const auto& e) { return e.kind == "release" && e.key == key; });
        auto unpin = std::find_if(h.events.begin(), h.events.end(), [&](const auto& e) { return e.kind == "unpin" && e.key == object; });
        check(release < unpin, "each child resource released before its Task unpin");
    }
}
void missing_adapter_refuses() {
    Harness h;
    mandy::SelectivePreview preview(&h.api, h, h.reader());
    check(!preview.begin(h.type, 0) && h.script_calls.empty(), "no fallback to selector-mutating public apply");
}
void cancel_pending_child() {
    Harness h; h.next_child_pending = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "cancel test starts");
    until_child(preview, h, now);
    preview.cancel(now); now += 100;
    tick(preview, now, 4);
    check(preview.active() && h.releases.empty() && h.pin_objects.size() == 2, "provider and pending child retained on cancel");
    h.put(h.script_calls[1].object + 0x12, std::uint8_t{5});
    finish(preview, now);
    check(h.applies == 0 && h.releases.size() == 2, "canceled preparation drained without applying");
    check(h.releases.back().low == 0xd7c0cdffefe7506bull, "cancel drains child before provider");
}
void changed_target_stops() {
    Harness h; h.next_child_pending = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "target test starts");
    until_child(preview, h, now);
    h.ped.hi ^= 1;
    tick(preview, now);
    check(preview.active() && h.applies == 0, "full Entity change blocks apply");
    h.put(h.script_calls[1].object + 0x12, std::uint8_t{6});
    finish(preview, now);
    check(h.releases.size() == 1, "canceled child has no guessed result release");
}
void blocked_cleanup_waits() {
    Harness h; h.next_child_pending = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "blocked test starts");
    until_child(preview, h, now);
    h.blocked = true; preview.cancel(now); now += 100;
    h.put(h.script_calls[1].object + 0x12, std::uint8_t{5});
    tick(preview, now, 4);
    check(preview.active() && h.releases.empty() && h.pin_objects.size() == 2, "no release/unpin while blocked");
    h.blocked = false; finish(preview, now);
    check(h.applies == 0 && h.releases.size() == 2, "cleanup resumes without applying after unblock");
}
void partial_apply_refusal() {
    Harness h;
    auto apply = h.adapter();
    mandy::SelectivePreview preview(&h.api, h, h.reader(), [&](auto ped, auto descriptor) {
        if (h.applies == 1) h.fail_apply = true;
        return apply(ped, descriptor);
    });
    std::uint64_t now{}; check(preview.begin(h.type, now), "partial test starts");
    finish(preview, now);
    check(preview.stage() == "partial" && preview.completed_steps() == 1 && preview.confirmed_leaves() == 0 &&
          !preview.coexistence_verified(), "historical partial progress is separate from final coexistence");
    check(h.applies == 2 && h.releases.size() == 3 && h.pin_objects.empty(), "refused apply still releases its child then provider");
}
void failed_readback_is_not_success() {
    Harness h; h.readback_works = false;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "readback test starts");
    finish(preview, now);
    check(preview.confirmed_leaves() == 0 && h.applies == 1 && h.releases.size() == 2, "accepted apply alone is insufficient");
}
void invalid_task_retains_ownership() {
    Harness h; h.next_child_pending = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "invalid type test starts");
    until_child(preview, h, now);
    h.put(h.script_calls[1].object, std::uint64_t{0x999999});
    preview.cancel(now); now += 100; tick(preview, now, 5);
    check(preview.active() && h.releases.empty() && h.pin_objects.size() == 2, "invalid payload never guessed or disposed");
    h.put(h.script_calls[1].object, h.type);
    h.put(h.script_calls[1].object + 0x12, std::uint8_t{7});
    finish(preview, now);
}
void uncertain_release_never_retries() {
    Harness h; h.release_throws = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "uncertain release test starts");
    for (unsigned i = 0; h.releases.empty() && i < 30; ++i) tick(preview, now);
    tick(preview, now, 5); preview.cancel(now); now += 100; tick(preview, now, 3);
    check(preview.active() && h.releases.size() == 1 && h.pin_objects.size() == 2,
          "uncertain void release is not repeated or treated as completed cleanup");
}
void replacing_adapter_fails_final_coexistence() {
    Harness h; h.replace_selections = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "replacement regression starts");
    finish(preview, now);
    check(h.applies == mandy::SelectivePreview::kIdentityKits.size() && preview.completed_steps() == mandy::SelectivePreview::kIdentityKits.size(), "replacement passes every historical step");
    check(preview.stage() == "partial" && preview.confirmed_leaves() == 1 && !preview.coexistence_verified(),
          "only the last identity kit remains; historical checks cannot report simultaneous success");
    check(preview.message().find("replacement semantics") != std::string::npos,
          "final failure identifies replacement or lost selections");
    check(h.releases.size() == (mandy::SelectivePreview::kIdentityKits.size() + 1) && h.pin_objects.empty(), "replacement failure still drains all resources");
}
void a_single_good_final_sweep_is_insufficient() {
    Harness h; h.reset_after_first_final_sweep = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "stability regression starts");
    finish(preview, now);
    check(preview.completed_steps() == mandy::SelectivePreview::kIdentityKits.size() && preview.confirmed_leaves() == 1 && !preview.coexistence_verified(),
          "a later reset defeats the first apparently complete final sweep");
    check(preview.stage() == "partial", "unstable final set never reaches states-confirmed");
}
void provider_cleanup_must_not_remove_final_selections() {
    Harness h; h.reset_on_provider_release = true;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "released ownership regression starts");
    finish(preview, now);
    check(preview.completed_steps() == mandy::SelectivePreview::kIdentityKits.size() && preview.confirmed_leaves() == 0 && !preview.coexistence_verified(),
          "final state must survive the provider lease release");
    check(preview.stage() == "partial" && h.releases.size() == (mandy::SelectivePreview::kIdentityKits.size() + 1) && h.pin_objects.empty(),
          "post-release state failure is partial without duplicate resource disposal");
}
void child_lease_survives_until_readback() {
    Harness h; h.readback_works = false;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "queued lease regression starts");
    for (unsigned i = 0; preview.stage() != "checking-leaf-state" && i < 30; ++i) tick(preview, now);
    check(preview.stage() == "checking-leaf-state" && h.applies == 1 && h.releases.empty() &&
          h.pin_objects.size() == 2, "applied child lease stays held while selected state is pending");
    tick(preview, now, 2);
    check(h.releases.empty(), "readback delay never releases a pending child resource");
    h.selected[mandy::SelectivePreview::kIdentityKits.front()] = mandy::SelectivePreview::kState;
    tick(preview, now);
    check(h.releases.size() == 1 && h.releases.front().low != 0xd7c0cdffefe7506bull,
          "matched child readback releases that child, retaining provider");
    preview.cancel(now); now += 100; finish(preview, now);
}
void existing_matching_identity_is_not_reapplied() {
    Harness h;
    for (auto kit : mandy::SelectivePreview::kIdentityKits) h.selected[kit] = mandy::SelectivePreview::kState;
    mandy::SelectivePreview preview(&h.api, h, h.reader(), h.adapter());
    std::uint64_t now{}; check(preview.begin(h.type, now), "already matching regression starts");
    finish(preview, now);
    check(preview.coexistence_verified() && preview.skipped_leaves() == mandy::SelectivePreview::kIdentityKits.size() && preview.confirmed_leaves() == mandy::SelectivePreview::kIdentityKits.size(),
          "already matching selections still require final stable coexistence");
    check(h.applies == 0 && h.script_calls.size() == 1 && h.releases.size() == 1 && h.pin_objects.empty(),
          "already matching leaves issue no child preparation or apply calls");
}
}

int main() {
    try {
        completed_sequence(); missing_adapter_refuses(); cancel_pending_child(); changed_target_stops();
        blocked_cleanup_waits(); partial_apply_refusal(); failed_readback_is_not_success();
        invalid_task_retains_ownership(); uncertain_release_never_retries();
        replacing_adapter_fails_final_coexistence(); a_single_good_final_sweep_is_insufficient();
        provider_cleanup_must_not_remove_final_selections();
        child_lease_survives_until_readback(); existing_matching_identity_is_not_reapplied();
        std::cout << "Selective preview synthetic scenarios passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
