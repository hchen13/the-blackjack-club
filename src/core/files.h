#pragma once
#include "rules.h"
#include <deque>
#include <filesystem>
#include <string>

namespace bj {

class Files {
public:
    void Open(const std::filesystem::path& home);
    Config Load();
    void Log(std::string_view message) const;
    void Batch(bool enabled);
    void Flush() const;
    bool Pending() const { return !pending_.empty(); }
    bool Record(const std::string& result);
private:
    void ReadHistory(int limit);
    bool ReplaceHistory() const;
    std::filesystem::path root_, log_, history_;
    int limit_{};
    std::deque<std::string> records_;
    mutable std::string pending_;
    bool batch_{};
};

} // namespace bj
