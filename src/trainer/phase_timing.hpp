// Original cumulative diagnostics. Timing never suppresses or adds a guarded call.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace mandy {
struct PhaseTiming {
    std::uint64_t count{},last_us{},total_us{},max_us{};
};
class ScopedPhaseTiming {
public:
    explicit ScopedPhaseTiming(PhaseTiming& output):output_(output),started_(std::chrono::steady_clock::now()){}
    ~ScopedPhaseTiming() noexcept {
        const auto elapsed=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started_).count());
        ++output_.count;output_.last_us=elapsed;output_.total_us+=elapsed;output_.max_us=std::max(output_.max_us,elapsed);
    }
    ScopedPhaseTiming(const ScopedPhaseTiming&)=delete;
    ScopedPhaseTiming& operator=(const ScopedPhaseTiming&)=delete;
private:
    PhaseTiming& output_;
    std::chrono::steady_clock::time_point started_;
};
}
