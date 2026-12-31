#pragma once
#include "core/files.h"

#include <chrono>
#include <cstdint>

namespace bj {

// Wall time on the game thread. No per-frame strings, frame-time natives or disk I/O.
struct Timing {
    using Clock = std::chrono::steady_clock;
    using Point = Clock::time_point;
    unsigned count{};
    std::uint64_t total{}, peak{};
    void Add(Point start, Point finish = Clock::now()) {
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count();
        if (ns < 0) return;
        ++count;
        total += ns;
        if (static_cast<std::uint64_t>(ns) > peak) peak = ns;
    }
    std::uint64_t MeanUs() const { return count ? total / count / 1000 : 0; }
    std::uint64_t PeakUs() const { return peak / 1000; }
};

class Performance {
public:
    bool Due(std::uint64_t now, bool seated) const {
        return !started_ || seated != seated_ || now - at_ >= 4000;
    }
    void Sample(const Files& files, std::uint64_t now, unsigned frame, bool seated);
    void BeginTableTick() { tick_ = Timing::Clock::now(); }
    void FinishTableTick(Timing::Point now) {
        if (tick_ == Timing::Point{}) return;
        table.Add(tick_, now);
        tick_ = {};
    }
    Timing monitor, input, scene, wait, portraits, table, disk;
    unsigned dark{};
private:
    bool started_{}, seated_{}, after_{};
    unsigned frame_{};
    std::uint64_t at_{};
    Timing::Point tick_{};
    std::string baseline_;
};

} // namespace bj
