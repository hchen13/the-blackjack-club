#include "activity.h"
#include "vm_layout.h"

#include <windows.h>
#include <main.h>
#include <natives.h>

namespace bj {
namespace {
constexpr int kActivities = 1392915, kPrompts = 1945188, kHandoff = 1899528 + 61;
constexpr auto kJoin = vm::Joaat("input_context_y");

struct Location {
    Town town{Town::Unknown};
    UINT64* cash{};
};

// Check activity ID, type, position and record index, including at save-game transitions.
Location Find(int index) {
    const auto* count = getGlobalPtr(kActivities);
    if (!count || static_cast<int>(*count) != 10 || index < 0 || index >= 10) return {};
    const int base = kActivities + 1 + index * 12;
    const auto* record = getGlobalPtr(base);
    if (!record || getGlobalPtr(base + 11) != record + 11 || static_cast<int>(record[11]) != index ||
        static_cast<int>(record[1]) != 0) return {};
    const auto town = layout::ActivityTown(static_cast<int>(record[0]));
    const layout::Cells cells{reinterpret_cast<std::uintptr_t>(record)};
    if (town == Town::Unknown || Locate(cells.Real(6), cells.Real(7)) != town ||
        cells[10] < 1 || cells[10] > 500000) return {};
    return {town, getGlobalPtr(base + 10)};
}

// Update the game's own localized prompt for this saloon only.
int PromptAt(int index) {
    const auto* slot = getGlobalPtr(kActivities + 121 + 1 + index * 20 + 3);
    if (!slot || *slot == 0 || *slot >= 48) return 0;
    const int n = kPrompts + 1 + static_cast<int>(*slot) * 18;
    const auto* flags = getGlobalPtr(n + 1);
    const auto* handle = getGlobalPtr(n + 3);
    const auto* control = getGlobalPtr(n + 4);
    if (!flags || !(*flags & 2) || !handle || !control || static_cast<unsigned>(*control) != kJoin) return 0;
    return static_cast<int>(*handle);
}

bool Label(int prompt, int cents) {
    if (!prompt || !HUD::_UI_PROMPT_IS_VALID(prompt)) return false;
    const auto* text = MISC::VAR_STRING(10, "MG_START", "MG_BJACK", cents);
    if (!text) return false;
    HUD::_UI_PROMPT_SET_TEXT(prompt, text);
    return true;
}
} // namespace

// An in-progress handoff already owns its price even if the clock passes 09:00 or 21:00.
bool Activities::Handoff() {
    auto* phase = getGlobalPtr(kHandoff);
    auto* type = getGlobalPtr(kHandoff + 1);
    return phase && type && static_cast<int>(*type) == 0 &&
           static_cast<int>(*phase) >= 1 && static_cast<int>(*phase) <= 5;
}

// Never rewrite a third party's non-stock price or any running table.
void Activities::Refresh(const Config& config, const Files& files) {
    const int hour = CLOCK::GET_CLOCK_HOURS();
    for (int i = 0; i < static_cast<int>(records_.size()); ++i) {
        auto& entry = records_[i];
        const auto loc = Find(i);
        if (!loc.cash || entry.terms.town != loc.town) entry = {};
        if (!loc.cash) continue;
        const auto terms = config.At(loc.town, hour);
        if (!terms.Valid()) continue;
        const int current = static_cast<int>(*loc.cash);
        const bool owned = entry.terms.Valid() && entry.terms.cents == current;
        const int stockPrice = 300 + static_cast<int>(loc.town) * 100;
        if (!owned && current != stockPrice) continue;
        if (!owned) entry.stock = current;
        const bool changed = !owned || current != terms.cents || entry.terms.night != terms.night;
        if (current != terms.cents) *loc.cash = static_cast<UINT64>(terms.cents);
        entry.terms = terms;
        if (changed && config.trace) files.Log("activity town=" + std::string(kTowns[static_cast<int>(loc.town)]) +
            " slot=" + std::to_string(i) + " hour=" + std::to_string(hour) + " buyin=" +
            std::to_string(terms.cents) + " minimum=" + std::to_string(terms.Minimum()));
        const int prompt = PromptAt(i);
        if (changed || prompt != entry.prompt)
            entry.prompt = Label(prompt, terms.cents) ? prompt : 0;
    }
}

// The game passes a copy of the selected activity to bjack_sp.
Terms Activities::Locked(layout::Cells game) const {
    const auto town = layout::Saloons(game);
    const int index = game[layout::activity + 11];
    if (town == Town::Unknown || index < 0 || index >= static_cast<int>(records_.size())) return {};
    const auto& entry = records_[index];
    if (entry.terms.town != town || entry.terms.cents != game[layout::price]) return {};
    return entry.terms;
}

// Undo only prices this instance still owns when bindings are lost.
void Activities::Restore() {
    for (int i = 0; i < static_cast<int>(records_.size()); ++i) {
        auto& entry = records_[i];
        if (!entry.terms.Valid() || !entry.stock) continue;
        const auto loc = Find(i);
        if (loc.cash && loc.town == entry.terms.town && static_cast<int>(*loc.cash) == entry.terms.cents) {
            *loc.cash = static_cast<UINT64>(entry.stock);
            Label(PromptAt(i), entry.stock);
        }
        entry = {};
    }
}

} // namespace bj
