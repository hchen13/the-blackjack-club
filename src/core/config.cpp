#include "files.h"

#include <windows.h>
#include <charconv>

namespace bj {

// Parse settings as exact integers. An invalid town entry falls back independently.
Config Files::Load() {
    Config cfg;
    const auto path = (root_ / "config" / "TheBlackjackClub.ini").string();
    const auto read = [&](const char* section, const char* key, int fallback, int lo, int hi, int step) {
        char value[48]{};
        const DWORD len = GetPrivateProfileStringA(section, key, "", value, sizeof(value), path.c_str());
        if (len == 0) return fallback;
        int number{};
        const auto parsed = std::from_chars(value, value + len, number);
        if (parsed.ec == std::errc{} && parsed.ptr == value + len && number >= lo &&
            number <= hi && number % step == 0) return number;
        Log(std::string("ignored invalid setting ") + section + "." + key);
        return fallback;
    };
    cfg.enabled = read("General", "Enabled", 1, 0, 1, 1) != 0;
    cfg.npcBets = read("General", "NPCWagers", 1, 0, 1, 1) != 0;
    cfg.npcCash = read("General", "NPCCash", 1, 0, 1, 1) != 0;
    cfg.skip = read("General", "Skip", 1, 0, 1, 1) != 0;
    cfg.portraits = read("General", "RepairCardPortraits", 1, 0, 1, 1) != 0;
    cfg.trace = read("General", "Diagnostics", cfg.trace, 0, 1, 1) != 0;
    cfg.history = read("General", "HandHistoryHands", cfg.history, 0, 10000, 1);
    for (int i = 0; i < 3; ++i) {
        cfg.day[i] = 100 * read(kTowns[i].data(), "DayBuyIn", cfg.day[i] / 100, 4, 5000, 4);
        cfg.night[i] = 100 * read(kTowns[i].data(), "NightBuyIn", cfg.night[i] / 100, 4, 5000, 4);
    }
    if (cfg.enabled) ReadHistory(cfg.history);
    return cfg;
}

} // namespace bj
