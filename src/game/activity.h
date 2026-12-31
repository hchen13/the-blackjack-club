#pragma once
#include "core/files.h"
#include "core/layout.h"

namespace bj {

class Activities {
public:
    void Refresh(const Config& config, const Files& files);
    void Restore();
    Terms Locked(layout::Cells game) const;
    static bool Handoff();
private:
    struct Entry { Terms terms{}; int stock{}, prompt{}; };
    std::array<Entry, 10> records_{};
};

} // namespace bj
