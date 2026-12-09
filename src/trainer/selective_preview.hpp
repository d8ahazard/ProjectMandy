// Original bounded controller for measured identity leaves; no game graphs or assets.
#pragma once
#include "appearance_qualification.hpp"
#include "measured_task.hpp"
#include "script_task.hpp"
#include <array>
#include <functional>
#include <string>
#include <utility>

namespace mandy {
class SelectivePreview {
public:
    // The caller must qualify genuine merging AND logical selector preservation.
    // A selector-preserving replacement adapter is insufficient. Final fresh
    // coexistence sweeps also reject it; no public Kind-1 fallback is provided.
    using Apply = std::function<bool(Entity, OutfitDescriptor)>;
    inline static constexpr std::uint32_t kState = 0x44e21c90;
    inline static constexpr std::array<std::uint32_t, 27> kIdentityKits{
        0xda41b1ae, 0x9342c964, 0xadb206b7, 0x9a20772d,
        0x806b7d17, 0x2d338191, 0x7733f39e, 0x8ee41e40,
        0xbdee046e, 0xa28df068, 0x14e0819e, 0xe50b1137,
        0xe2cf81e3, 0x78dbdd55, 0x1959e557, 0xa58d2940,
        0xe98904df, 0x75d96b01, 0xca9a0cef, 0xba26c63b,
        0xe180d739, 0x03ff7512, 0x53f9a174, 0x0a2d00a2,
        0x72c83830, 0x4f8b73eb, 0x5d788b10,
    };
    inline static constexpr auto kReadbackNative = engine_hash("_0x8822848B713C385E");

    SelectivePreview(const HostApi* api, NativePort& port, MemoryReader reader, Apply apply = {})
        : api_(api), port_(port), reader_(std::move(reader)), apply_(std::move(apply)),
          provider_task_(api), child_task_(api) {}

    // The caller must qualify both fixed script wrappers for this process before
    // supplying its closed Task type. No menu-provided kit or wrapper is accepted.
    bool begin(std::uint64_t qualified_type, std::uint64_t now) {
        if (active_ || lease_held() || provider_task_.object() || child_task_.object()) {
            message_ = "Selective work or retained cleanup is already active";
            return false;
        }
        if (!apply_) {
            message_ = "No qualified merging apply adapter; no script call made";
            return false;
        }
        if (!api_ || !api_->is_blocked || api_->is_blocked() || !qualified_type ||
            !reader_ || !bindings()) {
            message_ = "Selective wrapper qualification or required capabilities are missing";
            return false;
        }
        target_ = current_lucia();
        if (!target_) {
            message_ = "A valid logical Lucia player ped is required; no script call made";
            return false;
        }
        provider_ = {};
        child_ = {};
        qualified_type_ = qualified_type;
        index_ = completed_steps_ = confirmed_ = skipped_ = 0;
        final_stable_passes_ = 0;
        final_scan_started_ = false;
        stopping_ = finished_sequence_ = false;
        stop_reason_.clear();
        deadline_ = now + 120000;
        next_poll_ = now;
        const ScriptWrapper wrapper{kAppearanceBuild, kAppearanceProgram, kAppearanceEntry, 3, true, true};
        const std::array<std::uint64_t, 3> args{0x95460bfdb3907738ull, 0xefe7506b, 0};
        if (!provider_task_.begin(wrapper, args, observer(provider_), now, 30000, 120000)) {
            stage_ = "failed";
            message_ = provider_task_.message();
            return false;
        }
        active_ = true;
        stage_ = "preparing-provider";
        message_ = "Preparing Mandy catalogue without applying its full outfit";
        return true;
    }

    void advance(std::uint64_t now) {
        if (!active_ || now < next_poll_) return;
        next_poll_ = now + 100;
        try {
            if (api_->is_blocked()) {
                request_stop("Host blocked; no further leaf apply attempted");
                stage_ = "cleanup-pending";
                message_ = stop_reason_ + "; child and provider ownership retained";
                return;
            }
            if (!stopping_ && now >= deadline_) request_stop("Selective apply deadline reached");
            if (!stopping_) {
                const auto current = current_lucia();
                if (!same(current, target_)) request_stop("Logical Lucia or target ped changed");
            }
            if (stopping_) { drain(now); return; }

            if (stage_ == "preparing-provider") {
                provider_task_.poll(now, true);
                if (!provider_task_.active()) {
                    request_stop(provider_task_.message()); drain(now); return;
                }
                if (provider_task_.expired()) {
                    request_stop("Provider preparation timed out"); drain(now); return;
                }
                if (!provider_task_.ready()) return;
                if (provider_.value.low != 0xd7c0cdffefe7506bull ||
                    (provider_.value.high & 0x04ff) != 0x0404) {
                    request_stop("Provider descriptor differed from measured Mandy identity");
                    drain(now); return;
                }
                stage_ = "waiting-provider-assets";
                asset_deadline_ = now + 30000;
            }
            if (stage_ == "waiting-provider-assets") {
                if (now >= asset_deadline_) {
                    request_stop("Provider asset readiness timed out"); drain(now); return;
                }
                if (!outfit_ready(port_, provider_.value)) return;
                start_child(now);
                return;
            }
            if (stage_ == "preparing-leaf") {
                child_task_.poll(now, true);
                if (!child_task_.active()) {
                    request_stop(child_task_.message()); drain(now); return;
                }
                if (child_task_.expired()) {
                    request_stop("Identity leaf preparation timed out"); drain(now); return;
                }
                if (!child_task_.ready()) return;
                const auto expected = (static_cast<std::uint64_t>(kState) << 32) | kIdentityKits[index_];
                if (child_.value.low != expected || (child_.value.high & 0x04ff) != 0x0401) {
                    request_stop("Identity leaf descriptor did not match its fixed kit/state");
                    drain(now); return;
                }
                stage_ = "waiting-leaf-assets";
                asset_deadline_ = now + 30000;
            }
            if (stage_ == "waiting-leaf-assets") {
                if (now >= asset_deadline_) {
                    request_stop("Identity leaf asset readiness timed out"); drain(now); return;
                }
                if (!outfit_ready(port_, child_.value)) return;
                const bool accepted = apply_(target_, child_.value);
                if (!accepted) {
                    request_stop("Selector-preserving leaf apply was refused"); drain(now); return;
                }
                // A queued merge can still need this prepared resource. Keep
                // the child lease AND its pin until selected-state readback,
                // or drain them explicitly on refusal/cancel/timeout.
                stage_ = "checking-leaf-state";
                readback_deadline_ = now + 2000;
                message_ = progress() + "; awaiting the selected kit state";
                return;
            }
            if (stage_ == "checking-leaf-state") {
                const std::array<std::uint64_t, 3> args{target_.lo, target_.hi, kIdentityKits[index_]};
                const auto selected = static_cast<std::uint32_t>(port_.call_hash(kReadbackNative, args)[0]);
                if (selected == kState) {
                    if (!release_task(child_task_, child_)) {
                        request_stop("Leaf readback matched, but once-only cleanup is pending");
                        drain(now); return;
                    }
                    ++completed_steps_;
                    ++index_;
                    if (index_ == kIdentityKits.size()) {
                        stage_ = "checking-final-coexistence";
                        final_deadline_ = now + 2000;
                        final_stable_passes_ = 0;
                        message_ = progress() + "; checking all " + std::to_string(kIdentityKits.size()) + " selections together";
                    } else start_child(now);
                } else if (now >= readback_deadline_) {
                    request_stop("Selected kit state did not match after apply; earlier changes remain in place");
                    drain(now);
                }
            }
            else if (stage_ == "checking-final-coexistence" || stage_ == "checking-released-coexistence") {
                verify_coexistence(now, stage_ == "checking-released-coexistence");
            }
        } catch (...) {
            request_stop("Selective operation raised an exception; no further apply attempted");
            stage_ = "cleanup-pending";
            message_ = stop_reason_ + "; ownership retained for a later script callback";
        }
    }

    void cancel(std::uint64_t now) {
        if (!active_ && !lease_held() && !provider_task_.object() && !child_task_.object()) return;
        active_ = true;
        request_stop("Selective preview explicitly stopped; earlier changes are not rolled back");
        next_poll_ = now;
        advance(now);
    }
    bool active() const { return active_; }
    bool lease_held() const { return provider_.held || child_.held; }
    const std::string& stage() const { return stage_; }
    const std::string& message() const { return message_; }
    // Only fresh full sweeps populate confirmed_leaves. Per-step historical
    // matches are exposed separately and never authorize states-confirmed.
    std::size_t confirmed_leaves() const { return confirmed_; }
    std::size_t completed_steps() const { return completed_steps_; }
    std::size_t skipped_leaves() const { return skipped_; }
    bool coexistence_verified() const { return finished_sequence_; }
    Entity target_player() const { return target_; }
    std::uint64_t task_object() const {
        return child_task_.object() ? child_task_.object() : provider_task_.object();
    }

private:
    struct Lease {
        OutfitDescriptor value{}, candidate{};
        bool success_seen{}, held{}, release_uncertain{};
        unsigned stable_reads{};
    };
    const HostApi* api_;
    NativePort& port_;
    MemoryReader reader_;
    Apply apply_;
    ScriptTask provider_task_, child_task_;
    Lease provider_, child_;
    Entity target_{};
    std::uint64_t qualified_type_{}, deadline_{}, next_poll_{}, asset_deadline_{}, readback_deadline_{}, final_deadline_{};
    std::size_t index_{}, completed_steps_{}, confirmed_{}, skipped_{};
    unsigned final_stable_passes_{};
    bool active_{}, stopping_{}, finished_sequence_{}, final_scan_started_{};
    std::string stage_{"idle"}, message_{"No selective identity preview started"}, stop_reason_;

    static bool same(Entity a, Entity b) { return a && b && a.lo == b.lo && a.hi == b.hi; }
    bool bindings() const {
        for (auto name : {"GET_PLAYER_INDEX", "VI_GET_PLAYER_CHARACTER_HASH", "PLAYER_PED_ID",
                          "DOES_ENTITY_EXIST", "IS_ENTITY_A_PED"})
            if (!port_.available(name)) return false;
        return port_.available_hash(kOutfitReadyNative) && port_.available_hash(kOutfitReleaseNative) &&
            port_.available_hash(kReadbackNative);
    }
    Entity current_lucia() {
        const auto player = port_.call("GET_PLAYER_INDEX", {})[0];
        if (static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH", {player})[0]) != 0xd058819f) return {};
        const auto ped = slot_value<Entity>(port_.call("PLAYER_PED_ID", {}));
        if (!ped || !(port_.call("DOES_ENTITY_EXIST", {ped.lo, ped.hi})[0] & 0xff) ||
            !(port_.call("IS_ENTITY_A_PED", {ped.lo, ped.hi})[0] & 0xff)) return {};
        return ped;
    }
    ScriptTask::Observer observer(Lease& lease) {
        return [this, &lease](std::uint64_t object) {
            const auto result = inspect_outfit_task(reader_, object, qualified_type_);
            if (result.state == MeasuredTaskState::Pending) return TaskObservation{};
            if (result.state == MeasuredTaskState::Invalid)
                return TaskObservation{TaskObservation::State::Refused, "Measured Task identity/status refused"};
            if (result.state != MeasuredTaskState::Success)
                return TaskObservation{TaskObservation::State::Failed, "Measured Task canceled or faulted"};
            if (!lease.success_seen) { lease.success_seen = true; return TaskObservation{}; }
            if (static_cast<std::uint32_t>(result.descriptor.low) == 0) {
                lease.stable_reads = 0;
                return TaskObservation{};
            }
            if (lease.candidate.low == result.descriptor.low && lease.candidate.high == result.descriptor.high)
                ++lease.stable_reads;
            else { lease.candidate = result.descriptor; lease.stable_reads = 1; }
            if (lease.stable_reads < 2) return TaskObservation{};
            lease.value = result.descriptor;
            lease.held = true;
            return TaskObservation{TaskObservation::State::Complete, "Stable packed resource lease acquired"};
        };
    }
    void start_child(std::uint64_t now) {
        // Existing selections must not be replaced just to re-establish an
        // already matching identity. Final coexistence is still checked afresh.
        while (index_ < kIdentityKits.size()) {
            const std::array<std::uint64_t, 3> selected_args{target_.lo, target_.hi, kIdentityKits[index_]};
            if (static_cast<std::uint32_t>(port_.call_hash(kReadbackNative, selected_args)[0]) != kState) break;
            ++index_; ++completed_steps_; ++skipped_;
        }
        if (index_ == kIdentityKits.size()) {
            stage_ = "checking-final-coexistence";
            final_deadline_ = now + 2000;
            final_stable_passes_ = 0;
            message_ = progress() + "; matching leaves skipped; checking coexistence";
            return;
        }
        child_ = {};
        const ScriptWrapper wrapper{kAppearanceBuild, kAppearanceProgram, 0x13ac0, 5, true, true};
        const std::array<std::uint64_t, 5> args{0, kIdentityKits[index_], kState, 0, 0};
        if (!child_task_.begin(wrapper, args, observer(child_), now, 30000, 120000)) {
            request_stop("Identity leaf wrapper refused: " + child_task_.message());
            drain(now);
            return;
        }
        stage_ = "preparing-leaf";
        message_ = progress() + "; preparing the next fixed identity leaf";
    }
    // Retrying an unpin does not retry the resource release. If the transport
    // throws during a void release, retain ownership as unconfirmed and do not
    // repeat that call: it might already have reached the engine.
    bool release_task(ScriptTask& task, Lease& lease) {
        if (api_->is_blocked()) return false;
        if (lease.release_uncertain) return false;
        if (lease.held) {
            try { outfit_release(port_, lease.value); }
            catch (...) { lease.release_uncertain = true; return false; }
            lease.held = false;
        }
        task.shutdown();
        return task.object() == 0;
    }
    bool drain_task(ScriptTask& task, Lease& lease, std::uint64_t now) {
        if (task.active() && !task.ready()) task.poll(now, true);
        if (task.active() && !task.ready()) return false;
        return release_task(task, lease);
    }
    void request_stop(std::string reason) {
        if (!stopping_) stop_reason_ = std::move(reason);
        stopping_ = true;
    }
    void verify_coexistence(std::uint64_t now, bool after_provider_release) {
        std::size_t selected_together{};
        // Re-read every fixed kit. The last kit matching says nothing about
        // earlier ones: a replacement API can pass every historical step.
        for (const auto kit : kIdentityKits) {
            const std::array<std::uint64_t, 3> args{target_.lo, target_.hi, kit};
            if (static_cast<std::uint32_t>(port_.call_hash(kReadbackNative, args)[0]) == kState)
                ++selected_together;
        }
        final_scan_started_ = true;
        confirmed_ = selected_together;
        if (confirmed_ != kIdentityKits.size()) {
            final_stable_passes_ = 0;
            if (now >= final_deadline_) {
                request_stop(std::string(after_provider_release ? "Final coexistence failed after provider release: " :
                    "Final coexistence failed; replacement semantics or lost selections: ") +
                    std::to_string(confirmed_) + "/" + std::to_string(kIdentityKits.size()) + " kits currently selected; historical step checks do not prove merging");
                drain(now);
            } else message_ = progress() + "; waiting for all selections to coexist";
            return;
        }
        if (++final_stable_passes_ < 2) {
            message_ = progress() + "; awaiting a second fresh full sweep";
            return;
        }
        if (!after_provider_release) {
            // Child Tasks were already disposed/unpinned. Release the provider
            // last, then check again so a catalogue lease cannot hide lost
            // consumer ownership in the claimed final state.
            if (!release_task(provider_task_, provider_)) {
                request_stop("Final state matched, but provider cleanup remains unconfirmed");
                drain(now);
                return;
            }
            stage_ = "checking-released-coexistence";
            final_stable_passes_ = 0;
            final_deadline_ = now + 2000;
            message_ = progress() + "; provider released; checking retained selections";
            return;
        }
        finished_sequence_ = true;
        request_stop("All " + std::to_string(kIdentityKits.size()) + " identity states coexist across fresh sweeps after resource cleanup; visual clothing inspection remains required");
        drain(now);
    }
    void drain(std::uint64_t now) {
        stage_ = "draining-leaf";
        if (!drain_task(child_task_, child_, now)) {
            message_ = stop_reason_ + (child_.release_uncertain ?
                "; child release transport uncertain; pin retained without another release attempt" :
                "; child Task retained until measured terminal cleanup");
            return;
        }
        // The catalogue provider remains held while any child can still need it.
        stage_ = "draining-provider";
        if (!drain_task(provider_task_, provider_, now)) {
            message_ = stop_reason_ + (provider_.release_uncertain ?
                "; provider release transport uncertain; pin retained without another release attempt" :
                "; provider Task retained until measured terminal cleanup");
            return;
        }
        active_ = false;
        stage_ = finished_sequence_ ? "states-confirmed" : (completed_steps_ ? "partial" : "stopped");
        message_ = stop_reason_ + "; " + progress() + "; child resources drained before provider";
    }
    std::string progress() const {
        return std::to_string(completed_steps_) + "/" + std::to_string(kIdentityKits.size()) + " leaf steps individually matched; " +
            std::to_string(skipped_) + " already matching leaves skipped; " +
            (final_scan_started_ ? std::to_string(confirmed_) + "/" + std::to_string(kIdentityKits.size()) + " selected in the latest full sweep" :
                                  "final coexistence not checked");
    }
};
}
