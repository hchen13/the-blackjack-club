#include "files.h"
#include <windows.h>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace bj {
namespace fs = std::filesystem;

// Local time is useful for matching the player's observations to a session.
static std::string Stamp(bool milliseconds = false) {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::ostringstream out;
    out << std::setfill('0') << now.wYear << '-' << std::setw(2) << now.wMonth
        << '-' << std::setw(2) << now.wDay << ' ' << std::setw(2) << now.wHour
        << ':' << std::setw(2) << now.wMinute << ':' << std::setw(2) << now.wSecond;
    if (milliseconds) out << '.' << std::setw(3) << now.wMilliseconds;
    return out.str();
}

// Keep player files beside the ASI even when the working directory is different.
void Files::Open(const fs::path& home) {
    root_ = home;
    log_ = root_ / "logs" / "TheBlackjackClub.log";
    history_ = root_ / "logs" / "TheBlackjackClub.hands.log";
    std::error_code ec;
    fs::create_directories(log_.parent_path(), ec);
    Log("The Blackjack Club " BJ_VERSION " starting");
}

// Stamp at the event, then group adjacent messages into one disk write.
void Files::Batch(bool enabled) {
    batch_ = enabled;
    if (!enabled) Flush();
}

void Files::Log(std::string_view message) const {
    pending_ += Stamp(true);
    pending_ += ' ';
    pending_ += message;
    pending_ += '\n';
    if (!batch_ || pending_.size() >= 32768) Flush();
}

// Rotate diagnostics independently from the per-hand history.
void Files::Flush() const {
    if (pending_.empty()) return;
    std::error_code ec;
    if (fs::file_size(log_, ec) > 2 * 1024 * 1024 && !ec) {
        auto previous = log_;
        previous.replace_extension(".previous.log");
        MoveFileExW(log_.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    std::ofstream out(log_, std::ios::app);
    if (out) out << pending_;
    pending_.clear();
}

// Respect a changed limit and retain prior sessions. Zero disables writes without deleting history.
void Files::ReadHistory(int limit) {
    limit_ = limit;
    records_.clear();
    if (!limit_) return;
    std::ifstream in(history_);
    std::string line;
    bool trimmed{};
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (records_.size() >= static_cast<std::size_t>(limit_)) {
            records_.pop_front();
            trimmed = true;
        }
        records_.push_back(std::move(line));
    }
    if (trimmed && in.eof()) {
        in.close();
        if (!ReplaceHistory()) Log("history trim failed");
    }
}

// Replace the log only after the entire new tail was successfully written.
bool Files::ReplaceHistory() const {
    auto staged = history_;
    staged += L".tmp";
    std::ofstream out(staged, std::ios::trunc);
    if (!out) return false;
    for (const auto& line : records_) out << line << '\n';
    out.close();
    return out.good() && MoveFileExW(staged.c_str(), history_.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// The normal path appends a single line without touching the prior file.
bool Files::Record(const std::string& result) {
    if (!limit_ || result.empty()) return true;
    records_.push_back(Stamp() + " " + result);
    if (records_.size() > static_cast<std::size_t>(limit_)) {
        records_.pop_front();
        return ReplaceHistory();
    }
    std::ofstream out(history_, std::ios::app);
    out << records_.back() << '\n';
    out.close();
    return out.good();
}

} // namespace bj
