// Project Mandy - per-lead body-control sliders. Original code.
// Method: Modmee Character Editor (GPL-3.0-or-later, used with its author's
// permission), built on the research and data of KLVS and Z-ROX
// (GPL-3.0-or-later). Credit: "KLVS and Z-ROX". Control labels: SixNG by
// holdmysocks (GPL-3.0). Ported through Kerosene's Body Shape (MIT).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mandy {
enum class BodyGroup { Chest, Belly, Hips, Legs, Arms, Back };
enum class BodyKind { Shape, Fat, Muscle };
// more: the game's control raised above the character's own value; less: its
// paired "less" input (0 when the control has one input only).
struct BodyControl { std::string_view key, label; BodyGroup group; std::uint32_t more, less; BodyKind kind; };
inline constexpr BodyControl kBodyControls[] = {
    {"chest_fat","Chest fat",BodyGroup::Chest,0xFBC18785u,0x47164EB7u,BodyKind::Fat},
    {"chest_muscle","Chest muscle",BodyGroup::Chest,0xF8CA1901u,0,BodyKind::Muscle},
    {"breast_size","Breast size",BodyGroup::Chest,0x377B0101u,0x48F90678u,BodyKind::Shape},
    {"breast_height","Breast height",BodyGroup::Chest,0xF9BC636Eu,0x12B6DD5Fu,BodyKind::Shape},
    {"breast_spacing","Breast spacing",BodyGroup::Chest,0xB3E7142Fu,0x36C800C8u,BodyKind::Shape},
    {"breast_round","Breast roundness",BodyGroup::Chest,0x8A7D0C78u,0xB2EFCB7Fu,BodyKind::Shape},
    {"cleavage","Cleavage",BodyGroup::Chest,0xF9DC7B4Cu,0xC7717EDFu,BodyKind::Shape},
    {"chest_height","Chest height",BodyGroup::Chest,0xA064C82Bu,0x9B89A2B0u,BodyKind::Shape},
    {"belly_fat","Belly fat",BodyGroup::Belly,0xEFC858C0u,0x74A5940Eu,BodyKind::Fat},
    {"belly_muscle","Belly muscle",BodyGroup::Belly,0x860A629Au,0,BodyKind::Muscle},
    {"belly_round","Belly roundness",BodyGroup::Belly,0xA1AEDE2Au,0,BodyKind::Shape},
    {"love_handles","Love handles",BodyGroup::Belly,0xB0C81E7Fu,0x9FFEC641u,BodyKind::Fat},
    {"love_handles_muscle","Love handles muscle",BodyGroup::Belly,0x3F088CD7u,0,BodyKind::Muscle},
    {"hip_fat","Hip fat",BodyGroup::Hips,0x0978BF99u,0x596B89F1u,BodyKind::Fat},
    {"hip_muscle","Hip muscle",BodyGroup::Hips,0xFC1AAED3u,0,BodyKind::Muscle},
    {"hip_width","Hip width",BodyGroup::Hips,0x6C83D62Bu,0,BodyKind::Shape},
    {"hip_height","Hip height",BodyGroup::Hips,0xA64A2B22u,0xEE16A69Cu,BodyKind::Shape},
    {"butt_fat","Butt fat",BodyGroup::Hips,0xB65F7951u,0x1D70BFC2u,BodyKind::Fat},
    {"butt_muscle","Butt muscle",BodyGroup::Hips,0x2267FEEBu,0,BodyKind::Muscle},
    {"butt_size","Butt size",BodyGroup::Hips,0x5A502AE2u,0,BodyKind::Shape},
    {"thigh_fat","Thigh fat",BodyGroup::Legs,0x525A6395u,0x7636CA63u,BodyKind::Fat},
    {"thigh_muscle","Thigh muscle",BodyGroup::Legs,0x9E37DC2Eu,0,BodyKind::Muscle},
    {"calf_fat","Calf fat",BodyGroup::Legs,0x4C92B04Au,0xB3925C52u,BodyKind::Fat},
    {"calf_muscle","Calf muscle",BodyGroup::Legs,0x798AA11Fu,0,BodyKind::Muscle},
    {"shoulder_fat","Shoulder fat",BodyGroup::Arms,0x6D8264CAu,0xFB039566u,BodyKind::Fat},
    {"shoulder_muscle","Shoulder muscle",BodyGroup::Arms,0xAB82DA7Bu,0,BodyKind::Muscle},
    {"upper_arm_fat","Upper arm fat",BodyGroup::Arms,0xC8A41369u,0x5A7029E5u,BodyKind::Fat},
    {"upper_arm_muscle","Upper arm muscle",BodyGroup::Arms,0x37657A6Bu,0,BodyKind::Muscle},
    {"biceps","Biceps",BodyGroup::Arms,0xC0FD5915u,0,BodyKind::Muscle},
    {"triceps","Triceps",BodyGroup::Arms,0xA981E727u,0,BodyKind::Muscle},
    {"forearm_fat","Forearm fat",BodyGroup::Arms,0x7E5F130Bu,0x49C5AC98u,BodyKind::Fat},
    {"forearm_muscle","Forearm muscle",BodyGroup::Arms,0x33C4E1EAu,0,BodyKind::Muscle},
    {"back_fat","Back fat",BodyGroup::Back,0x722B3991u,0xE79422CFu,BodyKind::Fat},
    {"back_muscle","Back muscle",BodyGroup::Back,0x083E8443u,0,BodyKind::Muscle},
    {"neck_fat","Neck fat",BodyGroup::Back,0x334633C1u,0xEFC4DBFFu,BodyKind::Fat},
    {"neck_muscle","Neck muscle",BodyGroup::Back,0x97D111CFu,0,BodyKind::Muscle},
};
inline constexpr std::size_t kBodyControlCount=std::size(kBodyControls);
struct BodyGroupInfo { BodyGroup group; std::string_view key, label; };
inline constexpr BodyGroupInfo kBodyGroups[] = {{BodyGroup::Chest,"chest","Chest"},{BodyGroup::Belly,"belly","Belly & waist"},
    {BodyGroup::Hips,"hips","Hips & butt"},{BodyGroup::Legs,"legs","Legs"},{BodyGroup::Arms,"arms","Arms & shoulders"},{BodyGroup::Back,"back","Back & neck"}};
// Slider percent; a control value is kept inside the game's own bounds.
inline constexpr double kBodySliderMin=-100,kBodySliderMax=400,kBodySizeMin=100,kBodySizeMax=125;
inline constexpr float kBodyControlMin=-0.5f,kBodyControlMax=4.0f,kBodyMaxSize=1.25f,kBodyOwnSizeMin=0.8f;
inline constexpr std::uint32_t kBodyJasonPersona=0x072B3FF4u,kBodyLuciaPersona=0xD058819Fu;

enum class BodyLead { Jason, Lucia };
struct BodySubject {
    std::uint64_t ped{}, model{}; BodyLead lead{BodyLead::Lucia};
    bool operator==(const BodySubject&) const = default;
};
// Applied: the readback equals the request. Stale: the current value was not
// the expected one, nothing was written. NotApplied: written, readback differs.
enum class BodyWrite { Applied, Stale, NotApplied, Refused, Fault };
struct BodyShapeBackend {
    // Empty when every qualification/capability gate passes, else why not.
    std::function<std::string()> unavailable;
    // The played lead, or nullopt with a reason (another model, no ped).
    std::function<std::optional<BodySubject>(std::string&)> subject;
    std::function<bool(std::uint64_t ped, std::span<const std::uint32_t> ids, std::span<float> values, std::span<std::uint8_t> present)> read;
    std::function<BodyWrite(std::uint64_t ped, std::uint32_t id, float expected, float value, float& readback)> write;
    std::function<std::optional<float>(std::uint64_t ped)> read_size;
    std::function<BodyWrite(std::uint64_t ped, float expected, float value, float& readback)> write_size;
};
struct BodyShapeResult { bool ok{}; std::string message; };

class BodyShape {
public:
    explicit BodyShape(BodyShapeBackend backend) : backend_(std::move(backend)) {}
    static std::string lead_name(BodyLead lead) { return lead == BodyLead::Jason ? "Jason" : "Lucia"; }
    static const BodyControl* control(std::string_view key) {
        for (const auto& c : kBodyControls) if (c.key == key) return &c;
        return nullptr;
    }
    bool faulted() const { return faulted_; }
    const std::string& message() const { return message_; }
    std::optional<BodyLead> lead() const { return present_ && bound_ ? std::optional(bound_->lead) : std::nullopt; }
    // Values of ours on the body being played.
    // Diagnostic readback of the largest held control, excluding size.
    double peak_control() const {
        double peak = 0;
        if (const auto* state = body()) for (const auto& item : state->written)
            peak = std::max(peak, static_cast<double>(item.second));
        return peak;
    }
    bool holding() const { const auto* b = body(); return b && (!b->written.empty() || b->size_written); }
    // Why the sliders can't be changed now ("" when they can). Uses the lead
    // observed by the last advance; never calls the game.
    std::string blocked() const {
        if (faulted_) return "A game call faulted; body shape is off until the game restarts";
        if (!configured()) return "Body shape is not configured for this session";
        if (auto why = backend_.unavailable(); !why.empty()) return why;
        if (!present_) return subject_reason_;
        return {};
    }
    // Sliders belong to the lead being played; both leads keep their own.
    double slider(std::string_view key) const {
        const auto& c = choices(current_lead());
        if (key == "size") return c.size;
        if (key == "all_fat" || key == "all_muscle") return average(c, key == "all_fat" ? BodyKind::Fat : BodyKind::Muscle);
        for (std::size_t i = 0; i < kBodyControlCount; ++i) if (kBodyControls[i].key == key) return c.body[i];
        return 0;
    }
    bool set_slider(std::string_view key, double value) {
        if (!std::isfinite(value)) return false;
        auto& c = choices(current_lead());
        if (key == "size") { if (value < kBodySizeMin || value > kBodySizeMax) return false; c.size = value; return true; }
        if (value < kBodySliderMin || value > kBodySliderMax) return false;
        if (key == "all_fat" || key == "all_muscle") {
            const auto kind = key == "all_fat" ? BodyKind::Fat : BodyKind::Muscle;
            for (std::size_t i = 0; i < kBodyControlCount; ++i) if (kBodyControls[i].kind == kind) c.body[i] = value;
            return true;
        }
        for (std::size_t i = 0; i < kBodyControlCount; ++i) if (kBodyControls[i].key == key) { c.body[i] = value; return true; }
        return false;
    }
    // A composition swap can replace the store without changing the ped or
    // model. Release only our own confirmed writes before the engine rebuilds
    // it. Keep each lead's choices and probe again on the first idle tick.
    BodyShapeResult prepare_swap() {
        next_probe_ = 0;
        swapping_ = true;
        if (!bound_ || faulted_) return {true, {}};
        auto& state = bodies_.at(bound_->ped);
        if (holding() || !state.retry.empty()) {
            if (const auto why = backend_.unavailable(); !why.empty()) return {false, why};
            std::string why;
            const auto current = backend_.subject(why);
            if (!current || *current != *bound_) {
                // The old body is no longer ours to edit. Retain its receipts
                // in case it returns with the old values still in place.
                present_ = false;
                return {true, {}};
            }
            if (!state.written.empty() || !state.retry.empty()) apply_controls(*current, state, Choices{});
            if (!faulted_ && state.size_written) apply_size(*current, state, Choices{});
            if (faulted_ || holding() || !state.retry.empty()) return {false, "Body shape could not be released: " + message_};
        }
        state = {};
        present_ = false;
        subject_reason_ = "Waiting for the played character";
        message_.clear();
        return {true, {}};
    }
    // Sliders back to the start for the current lead, then the character's
    // own values go back at once (read first, read back after).
    BodyShapeResult reset(bool paused) {
        choices(current_lead()) = {};
        message_.clear();
        if (bound_) if (auto found = bodies_.find(bound_->ped); found != bodies_.end()) { found->second.let_go.clear(); found->second.fights.clear(); }
        if (paused) return {true, "Original body will be restored after the current appearance operation"};
        advance(false, clock_);
        if (faulted_) return {false, message_};
        if (holding()) return {false, "Some body values could not be restored yet: " + message_};
        return {true, "Original body values restored"};
    }
    // Called every script frame (seconds: a monotonic clock). Nothing is
    // written while paused, while nothing is set, or after a fault. With
    // nothing set, the played lead is only looked up twice a second.
    void advance(bool paused, double seconds) {
        clock_ = seconds;
        if (faulted_ || paused || !configured()) return;
        if (const auto why = backend_.unavailable(); !why.empty()) { present_ = false; subject_reason_ = why; return; }
        if (!any_active() && !holding() && (!body() || body()->retry.empty()) && seconds < next_probe_) return;
        next_probe_ = seconds + 0.5;
        std::string why;
        const auto subject = backend_.subject(why);
        // A body we lose sight of keeps its state: values of ours may still
        // be on it, and must never be mistaken for its own later.
        if (!subject) { present_ = false; subject_reason_ = why.empty() ? std::string(kNotLead) : why; return; }
        auto& state = bodies_[subject->ped];
        if (!present_ || bound_ != subject) {
            state.retry.clear();
            state.retry_until = 0;
            state.fights.clear();
            state.let_go.clear();
            message_.clear();
        }
        if (swapping_) {
            swapping_ = false;
            state.retry.clear();
            state.retry_until = seconds + 1.0;
        }
        present_ = true;
        bound_ = *subject;
        state.seen = ++seen_;
        evict();
        const auto& c = choices(subject->lead);
        const bool body_active = std::any_of(c.body.begin(), c.body.end(), [](double v) { return v != 0; });
        if (body_active || !state.written.empty() || !state.retry.empty()) apply_controls(*subject, state, c);
        if (!faulted_ && (c.size > kBodySizeMin || state.size_written)) apply_size(*subject, state, c);
    }
    std::string status() const {
        if (faulted_) return message_;
        if (const auto why = blocked(); !why.empty()) return why;
        const auto* b = body();
        const auto held = b ? b->written.size() : 0, left = b ? b->let_go.size() : 0;
        return lead_name(current_lead()) + ": " + std::to_string(held) + " body values held" + (b && b->size_written ? ", size held" : "") +
            (left ? ", " + std::to_string(left) + " left to the game" : "") + (message_.empty() ? "" : "; " + message_);
    }

private:
    struct Choices { std::array<double, kBodyControlCount> body{}; double size{kBodySizeMin}; };
    // What we know of one body: its own values and ours on it. Keyed by ped;
    // a model swap that rebuilds the store shows up as values we did not write.
    struct Retry { float requested{}; double after{}; unsigned count{}; };
    struct BodyState {
        std::map<std::uint32_t, Retry> retry;
        double retry_until{};
        std::map<std::uint32_t, float> base, written;
        std::map<std::uint32_t, std::pair<unsigned, double>> fights;
        std::set<std::uint32_t> let_go;
        std::optional<float> own_size, size_written;
        std::uint64_t seen{};
    };
    BodyShapeBackend backend_;
    std::array<Choices, 2> choices_{};
    std::optional<BodySubject> bound_;
    std::map<std::uint64_t, BodyState> bodies_;
    std::uint64_t seen_{};
    bool faulted_{}, present_{}, swapping_{};
    double clock_{}, next_probe_{};
    static constexpr std::string_view kNotLead = "Body shape works on Jason and Lucia (including Lucia as Mandy or Vicki)";
    std::string message_, subject_reason_{"Waiting for the played character"};
    static constexpr float kEps = 1e-4f;
    static constexpr unsigned kFightLimit = 45;
    static constexpr std::size_t kBodyMemory = 8;

    bool configured() const { return backend_.unavailable && backend_.subject && backend_.read && backend_.write && backend_.read_size && backend_.write_size; }
    bool any_active() const {
        for (const auto& c : choices_) if (c.size > kBodySizeMin || std::any_of(c.body.begin(), c.body.end(), [](double v) { return v != 0; })) return true;
        return false;
    }
    BodyLead current_lead() const { return bound_ ? bound_->lead : BodyLead::Lucia; }
    Choices& choices(BodyLead lead) { return choices_[lead == BodyLead::Jason ? 0 : 1]; }
    const Choices& choices(BodyLead lead) const { return choices_[lead == BodyLead::Jason ? 0 : 1]; }
    const BodyState* body() const {
        if (!bound_) return nullptr;
        const auto found = bodies_.find(bound_->ped);
        return found == bodies_.end() ? nullptr : &found->second;
    }
    static double average(const Choices& c, BodyKind kind) {
        double sum = 0; unsigned n = 0;
        for (std::size_t i = 0; i < kBodyControlCount; ++i) if (kBodyControls[i].kind == kind) { sum += c.body[i]; ++n; }
        return n ? std::round(sum / n) : 0;
    }
    void evict() {
        while (bodies_.size() > kBodyMemory) {
            auto oldest = bodies_.begin();
            for (auto i = bodies_.begin(); i != bodies_.end(); ++i) if (i->second.seen < oldest->second.seen) oldest = i;
            bodies_.erase(oldest);
        }
    }
    void fault(std::string why) { faulted_ = true; message_ = std::move(why); }
    void apply_controls(const BodySubject& subject, BodyState& state, const Choices& c) {
        std::vector<std::uint32_t> ids;
        for (const auto& control : kBodyControls) { ids.push_back(control.more); if (control.less) ids.push_back(control.less); }
        std::vector<float> values(ids.size());
        std::vector<std::uint8_t> present(ids.size());
        if (!backend_.read(subject.ped, ids, values, present)) { message_ = "Body controls are not readable on this body yet"; return; }
        auto at = [&](std::uint32_t id) -> std::optional<float> {
            for (std::size_t i = 0; i < ids.size(); ++i) if (ids[i] == id) return present[i] && std::isfinite(values[i]) ? std::optional(values[i]) : std::nullopt;
            return std::nullopt;
        };
        for (std::size_t i = 0; i < kBodyControlCount && !faulted_; ++i) {
            const auto& control = kBodyControls[i];
            const float s = static_cast<float>(c.body[i] / 100.0);
            const bool pair = control.less && at(control.less).has_value();
            hold(subject, state, control.more, at(control.more), pair ? std::max(s, 0.f) : s);
            if (control.less) hold(subject, state, control.less, at(control.less), std::max(-s, 0.f));
        }
    }
    // One control: the body's own value is the base until we write; after
    // that, a value the game puts back becomes the new base.
    void hold(const BodySubject& subject, BodyState& state, std::uint32_t id, std::optional<float> current, float delta) {
        if (faulted_) return;
        if (!current) { state.written.erase(id); state.retry.erase(id); return; }
        const float now = *current;
        // A rebuilt store can acknowledge a setter one frame late. Read the
        // slot before retrying so a late write never becomes the new base.
        if (auto pending = state.retry.find(id); pending != state.retry.end()) {
            if (std::fabs(now - pending->second.requested) <= kEps) {
                state.written[id] = now;
                state.retry.erase(pending);
            } else if (delta == 0) state.retry.erase(pending);
            else if (clock_ < pending->second.after) return;
            else if (clock_ > state.retry_until) {
                state.retry.erase(pending);
                state.let_go.insert(id);
                message_ = "Body value did not settle after the character change";
                return;
            }
        }
        if (const auto w = state.written.find(id); w == state.written.end()) state.base[id] = now;
        else if (std::fabs(now - w->second) > kEps) {
            state.base[id] = now; state.written.erase(id);
            auto& f = state.fights[id];
            if (clock_ - f.second > 3.0) f = {0, clock_};
            if (++f.first > kFightLimit) { state.let_go.insert(id); message_ = "The game keeps setting one body value back; it is left to the game"; }
        }
        const float base = state.base[id];
        if (delta == 0) {
            if (state.written.contains(id)) {
                float readback{};
                const auto result = backend_.write(subject.ped, id, now, base, readback);
                if (result == BodyWrite::Fault) { fault("A game call faulted while restoring; body shape is off until the game restarts"); return; }
                if (result != BodyWrite::Applied) { message_ = "An original body value did not read back after restoring"; return; }
                state.written.erase(id);
            }
            return;
        }
        if (state.let_go.contains(id)) return;
        const float wanted = std::clamp(base + delta, kBodyControlMin, kBodyControlMax);
        if (std::fabs(now - wanted) <= kEps) { state.retry.erase(id); state.written[id] = now; return; }
        float readback = now;
        switch (backend_.write(subject.ped, id, now, wanted, readback)) {
            case BodyWrite::Applied: state.retry.erase(id); state.written[id] = readback; break;
            case BodyWrite::Stale: break;
            case BodyWrite::NotApplied:
                // A setter can report an intermediate clamped value. Keep
                // the exact receipt for Reset, without driving it higher.
                if (readback > now + kEps && readback < wanted - kEps) {
                    state.retry.erase(id);
                    state.written[id] = readback;
                    state.let_go.insert(id);
                    message_ = "The game limited this control. Reset restores the original value";
                    return;
                }
                [[fallthrough]];
            case BodyWrite::Refused:
                if (clock_ < state.retry_until) {
                    auto& pending = state.retry[id];
                    if (pending.count < 3) {
                        pending = {wanted, clock_ + 0.12, pending.count + 1};
                        break;
                    }
                }
                state.retry.erase(id);
                state.let_go.insert(id); message_ = "A body value did not read back after writing; it is left to the game"; break;
            case BodyWrite::Fault: fault("A game call faulted; body shape is off until the game restarts"); break;
        }
    }
    void apply_size(const BodySubject& subject, BodyState& state, const Choices& c) {
        const auto now = backend_.read_size(subject.ped);
        if (!now || !std::isfinite(*now)) { message_ = "Body size is not readable on this body yet"; return; }
        if (!state.size_written || std::fabs(*now - *state.size_written) > kEps) {
            state.size_written.reset();
            if (*now < kBodyOwnSizeMin || *now > kBodyMaxSize) { message_ = "This body's own size is outside the supported range"; return; }
            state.own_size = *now;
        }
        const float own = *state.own_size;
        const float wanted = std::clamp(static_cast<float>(own * c.size / 100.0), own, std::max(own, kBodyMaxSize));
        if (wanted <= own + kEps) {
            if (!state.size_written) return;
            float readback{};
            const auto result = backend_.write_size(subject.ped, *now, own, readback);
            if (result == BodyWrite::Fault) { fault("A game call faulted while restoring size; body shape is off until the game restarts"); return; }
            if (result != BodyWrite::Applied) { message_ = "The original body size did not read back after restoring"; return; }
            state.size_written.reset();
            return;
        }
        if (std::fabs(*now - wanted) <= kEps) { state.size_written = *now; return; }
        float readback{};
        switch (backend_.write_size(subject.ped, *now, wanted, readback)) {
            case BodyWrite::Applied: state.size_written = readback; break;
            case BodyWrite::Stale: break;
            case BodyWrite::NotApplied: case BodyWrite::Refused: message_ = "Body size did not read back after writing"; break;
            case BodyWrite::Fault: fault("A game call faulted; body shape is off until the game restarts"); break;
        }
    }
};
}
