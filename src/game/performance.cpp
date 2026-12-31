#include "performance.h"

namespace bj {

// The game frame counter also works with the 85 ms off-table monitor.
// Report an adjacent baseline only on entry and once after returning to the world.
void Performance::Sample(const Files& files, std::uint64_t now, unsigned frame, bool seated) {
    const auto ms = now - at_;
    const unsigned frames = frame - frame_;
    if (started_ && ms >= 100 && frames < 100000) {
        const auto fps10 = (10000ull * frames + ms / 2) / ms;
        const auto line = " ms=" + std::to_string(ms) + " frames=" + std::to_string(frames) +
            " fps=" + std::to_string(fps10 / 10) + "." + std::to_string(fps10 % 10) +
            " ticks=" + std::to_string(monitor.count) + " dark=" + std::to_string(dark) +
            " monitor_us=" + std::to_string(monitor.MeanUs()) +
            " monitor_peak_us=" + std::to_string(monitor.PeakUs()) +
            " skip_us=" + std::to_string(input.MeanUs()) +
            " scene_hook_us=" + std::to_string(scene.MeanUs()) +
            " wait_hook_us=" + std::to_string(wait.MeanUs()) +
            " table_ticks=" + std::to_string(table.count) +
            " table_us=" + std::to_string(table.MeanUs()) +
            " table_peak_us=" + std::to_string(table.PeakUs()) +
            " portraits_us=" + std::to_string(portraits.MeanUs()) +
            " flushes=" + std::to_string(disk.count) + " flush_peak_us=" + std::to_string(disk.PeakUs());
        if (seated_) files.Log("perf state=seated" + line);
        else {
            if (after_) files.Log("perf state=after" + line);
            if (ms >= 1000 || baseline_.empty()) baseline_ = line;
        }
        after_ = false;
    }
    if (seated && !seated_ && !baseline_.empty()) files.Log("perf state=before" + baseline_);
    if (!seated && seated_) { after_ = true; baseline_.clear(); }
    started_ = true;
    seated_ = seated;
    at_ = now;
    frame_ = frame;
    dark = 0;
    monitor = input = scene = wait = portraits = table = disk = {};
    tick_ = {};
}

} // namespace bj
