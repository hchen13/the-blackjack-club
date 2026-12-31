#include "bindings.h"
#include "pattern_scan.h"

#include <windows.h>
#include <algorithm>

namespace bj {
using namespace vm;
namespace {
constexpr auto kLoot = Joaat("short_update");

struct Threads {
    std::uintptr_t* data;
    std::uint16_t size, capacity;
};

// Copy only the live registry bytes. VirtualQuery on the head of the thread
// list can walk an entire 159 MiB arena on every frame. Keep no page or
// pointer cache and reject partial reads, including during script reloads.
bool Snapshot(const void* source, void* destination, std::size_t size) {
    SIZE_T copied{};
    return source && ReadProcessMemory(GetCurrentProcess(), source, destination, size, &copied) &&
        copied == size;
}

// Resolve a unique RIP-relative instruction in the supported game executable.
std::uintptr_t Rip(std::string_view pattern) {
    const auto found = FindPatternInMainModule(ParsePattern(pattern), 2);
    if (found.size() != 1) return 0;
    return found[0] + 7 + Read<std::int32_t>(found[0] + 3);
}

// Guard every native table, including short_update after a script reload.
bool Usable(const ScriptProgram* p) {
    return p && p->native_count && p->native_count <= 2048 && p->code_size >= 8192 &&
           p->code_size <= 0x400000 && RegionHasAccess(p->natives, p->native_count * 8ull, true);
}

// A handler must have a single original entry in this program.
Handler* FindCell(const ScriptProgram* p, Handler handler) {
    if (!handler) return nullptr;
    Handler* result{};
    for (unsigned i = 0; i < p->native_count; ++i) {
        auto* cell = reinterpret_cast<Handler*>(p->natives + i);
        if (*cell != handler) continue;
        if (result) return nullptr;
        result = cell;
    }
    return result;
}

// The Poker Club can already own GET_EVENT_DATA. Recognize only its verified native call
// in short_update's 36-cell loot function. No game code or Poker module data is rewritten.
Handler* ClubReader(const ScriptProgram& p) {
    const auto poker = GetModuleHandleW(L"ThePokerClub.asi");
    if (!poker) return nullptr;
    constexpr unsigned begin = 0x241CD, page = begin / 0x4000, length = 0x2428E - begin;
    if (p.code_size < begin + length || !RegionHasAccess(p.code_pages, (page + 1) * 8)) return nullptr;
    const auto address = reinterpret_cast<std::uintptr_t>(p.code_pages[page]);
    const auto* code = reinterpret_cast<const std::uint8_t*>(address + begin % 0x4000);
    if (!address || !RegionHasAccess(code, length)) return nullptr;
    Handler* match{};
    for (unsigned i = 0; i + 6 <= length; ++i) {
        if (code[i] != 109 || code[i+1] != 36 || code[i+2] != 3 || code[i+3] != 17) continue;
        const unsigned n = (code[i+4] << 8) | code[i+5];
        if (n >= p.native_count || match) return nullptr;
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(p.natives[n], &region, sizeof(region)) || region.AllocationBase != poker ||
            !(region.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) return nullptr;
        match = reinterpret_cast<Handler*>(p.natives + n);
    }
    return match;
}
} // namespace

// Restore only a slot that is still ours.
bool Slot::Active() const {
    return cell && RegionHasAccess(cell, sizeof(*cell), true) && *cell == callback;
}

void Slot::Restore() {
    if (Active()) *cell = original;
    *this = {};
}

// Use the same game build signatures and native registry as The Poker Club.
bool Bindings::Install() {
    scripts_ = Rip("48 8B 05 ? ? ? ? FF C2");
    programs_ = Rip("48 8D 0D ? ? ? ? E8 ? ? ? ? 8B 48 ? 89 8B");
    current_ = Rip("48 8B 35 ? ? ? ? 48 8D 15");
    const auto list = FindPatternInMainModule(ParsePattern("4C 8B 05 ? ? ? ? 4C 8B C9 49 F7 D1"), 2);
    if (!scripts_ || !programs_ || !current_ || list.size() != 1) return false;
    const auto ptr = list.front();
    if (Read<std::array<std::uint8_t, 3>>(ptr + 0x24) !=
        std::array<std::uint8_t, 3>{0x48, 0x8d, 0x0d}) return false;
    const auto seed = ptr + 7 + Read<std::int32_t>(ptr + 3);
    const auto buckets = ptr + 0x2b + Read<std::int32_t>(ptr + 0x27);
    const std::array requests{
        NativeBinding{0x4EDE34FBADD967A6ULL, natives.wait},
        NativeBinding{0x2804658EB7D8A50BULL, natives.control},
        NativeBinding{0xE1F365C4C8F259D8ULL, natives.message},
        NativeBinding{0x466BC8769CF26A7AULL, natives.debit},
        NativeBinding{0x0C02DABFA3B98176ULL, natives.balance},
        NativeBinding{0xA88E215CEB0435C0ULL, natives.write},
        NativeBinding{0xBA2A089E60ED1163ULL, natives.read},
        NativeBinding{0x6D9F5FAA7488BA46ULL, natives.male},
        NativeBinding{0x6569F31A01B4C097ULL, natives.flags},
        NativeBinding{0x8DE41E9902E85756ULL, natives.looted},
        NativeBinding{0xA85E614430EFF816ULL, natives.eventType},
        NativeBinding{0x57EC5FA4D4D6AFCAULL, natives.eventData},
        NativeBinding{0x096275889B8E0EE0ULL, natives.playerPed},
        NativeBinding{0xD9C24F53631F2372ULL, natives.photoRender},
        NativeBinding{0x2A48D9567940598FULL, natives.photoSave},
        NativeBinding{0x356F9FB0698C1FEBULL, natives.photoRead},
        NativeBinding{0xEF29A16337FACADBULL, natives.photoClone},
        NativeBinding{0xCC0EF140F99365C5ULL, natives.removeClone},
        NativeBinding{0x622B1980CBE13332ULL, natives.ownsClone}};
    (void)ResolveNativeBatch(seed, buckets, requests);
    owner_ = GetCurrentThreadId();
    return natives.wait && natives.message && natives.debit;
}

// Traverse the registry by hash. An unloaded program owns its own old table.
const ScriptProgram* Bindings::Program(std::uint32_t hash) const {
    constexpr int capacity = 160, offset = 200;
    std::array<std::uint8_t, offset + capacity * 8> registry;
    if (!Snapshot(reinterpret_cast<void*>(programs_), registry.data(), registry.size())) return nullptr;
    auto index = registry[1 + (hash & 31)];
    for (int link = 0; index && index < capacity && link < capacity; ++link) {
        const ScriptProgram* p{};
        std::memcpy(&p, registry.data() + offset + index * 8ull, sizeof(p));
        if (!RegionHasAccess(p, sizeof(*p))) return nullptr;
        if (p->hash == hash) return p;
        index = registry[33 + index];
    }
    return nullptr;
}

bool Bindings::OnOwner() const { return GetCurrentThreadId() == owner_; }

// Verify a live Story Mode table and its full local array on the owning game thread.
Thread Bindings::Inspect(std::uintptr_t address) {
    if (!address || !RegionHasAccess(reinterpret_cast<void*>(address), kThreadStack + 8) ||
        Read<unsigned>(address + kThreadHash) != kBlackjack || Read<int>(address + kThreadState) == 2) return {};
    const auto id = Read<int>(address + kThreadId);
    const auto stack = Read<std::uintptr_t>(address + kThreadStack);
    if (id <= 0 || !stack || !RegionHasAccess(reinterpret_cast<void*>(stack),
        8ull * layout::requiredCells, true)) return {};
    return {address, id, {stack}};
}

// Callback access must never borrow another fiber's locals.
Thread Bindings::Current() const {
    return OnOwner() ? Inspect(Read<std::uintptr_t>(current_)) : Thread{};
}

bool Bindings::AtLoot() const {
    if (!OnOwner()) return false;
    const auto thread = Read<std::uintptr_t>(current_);
    return thread && Read<std::uint32_t>(thread + kThreadHash) == kLoot;
}

// A monitor poll revalidates the thread even when a stack address was recycled.
Thread Bindings::Running() const {
    Threads all{};
    std::array<std::uintptr_t, 1024> entries;
    if (!OnOwner() || !Snapshot(reinterpret_cast<void*>(scripts_), &all, sizeof(all)) ||
        !all.size || all.size > all.capacity || all.capacity > entries.size() ||
        !Snapshot(all.data, entries.data(), all.size * sizeof(entries[0]))) return {};
    // Cache only the index. Inspect the current entry and its stack at every
    // use, including after a recycled handle or a move within the list.
    if (tableIndex_ < all.size) {
        if (const Thread match = Inspect(entries[tableIndex_]); match.id) return match;
    }
    for (int i = 0; i < all.size; ++i) {
        const auto t = entries[i];
        unsigned hash{};
        if (t && Snapshot(reinterpret_cast<void*>(t + kThreadHash), &hash, sizeof(hash)) && hash == kBlackjack) {
            if (const Thread match = Inspect(t); match.id) {
                tableIndex_ = static_cast<std::uint16_t>(i);
                return match;
            }
        }
    }
    return {};
}

// Pre-bind all mandatory entries together. Ignore optional cash support if its native is occupied.
bool Bindings::BindTable(const Handlers& callbacks) {
    auto* p = Program(kBlackjack);
    if (p != table_) { table_ = nullptr; slots_ = {}; }
    if (!Usable(p) || p->static_count < layout::requiredCells || p->static_count > 6400 ||
        p->argument_count > 64) return false;
    if (table_) return slots_[0].Active() && slots_[1].Active() && slots_[2].Active();
    std::array<Slot, 5> next{{
        {FindCell(p, natives.wait), natives.wait, callbacks.wait},
        {FindCell(p, natives.message), natives.message, callbacks.message},
        {FindCell(p, natives.debit), natives.debit, callbacks.debit},
        {nullptr, natives.write, callbacks.write},
        {nullptr, natives.control, callbacks.control}}};
    if (callbacks.write && natives.CashReady()) next[3].cell = FindCell(p, natives.write);
    // The context instruction in 1491.50 func_10 names this exact private
    // native. A foreign owner disables Skip alone, even if an alias remains.
    constexpr unsigned controlIndex = 0x185;
    if (callbacks.control && natives.control && p->native_count > controlIndex) {
        auto* cell = reinterpret_cast<Handler*>(p->natives + controlIndex);
        if (*cell == natives.control) next[4].cell = cell;
    }
    for (int i = 0; i < 3; ++i) if (!next[i].cell || !next[i].callback) return false;
    slots_ = next;
    table_ = p;
    for (const auto& s : slots_) if (s.cell) *s.cell = s.callback;
    return true;
}

// Acquire one complete set of private script entries. Never mix two camera owners.
bool Bindings::BindPortraits(const Handlers& callbacks) {
    if (PortraitsActive()) return true;
    if (camera_ || hud_) ReleasePortraits();
    const auto* camera = Program(kLoot);
    const auto* hud = Program(kBlackjack);
    if (!Usable(camera) || hud != table_ || !Usable(hud) || !natives.removeClone || !natives.ownsClone)
        return false;
    std::array<Slot, 5> next{{
        PhotoSlot(*camera, PhotoRoute::Clone, natives.photoClone, callbacks.photoClone),
        PhotoSlot(*camera, PhotoRoute::Render, natives.photoRender, callbacks.photoRender),
        PhotoSlot(*camera, PhotoRoute::Save, natives.photoSave, callbacks.photoSave),
        PhotoSlot(*camera, PhotoRoute::CameraRead, natives.photoRead, callbacks.photoRead),
        PhotoSlot(*hud, PhotoRoute::TableRead, natives.photoRead, callbacks.photoRead)}};
    for (const auto& s : next) if (!s.cell || !s.callback) return false;
    camera_ = camera;
    hud_ = hud;
    photos_ = next;
    for (const auto& s : photos_) *s.cell = s.callback;
    return true;
}

bool Bindings::PortraitsActive() const {
    return camera_ && hud_ && Program(kLoot) == camera_ && Program(kBlackjack) == hud_ &&
        std::all_of(photos_.begin(), photos_.end(), [](const Slot& slot) { return slot.Active(); });
}

void Bindings::ReleasePortraits() {
    if (camera_ && Program(kLoot) == camera_)
        for (std::size_t i = 0; i < 4; ++i) photos_[i].Restore();
    if (hud_ && Program(kBlackjack) == hud_) photos_.back().Restore();
    photos_ = {};
    camera_ = hud_ = nullptr;
}

// Observe the event type only while we have live claimants. Leave the normal data reader alone.
bool Bindings::BindEvents(Handler callback) {
    const auto* p = Program(kLoot);
    if (events_ != p) { events_ = nullptr; eventCell_ = nullptr; eventIndex_ = reader_ = {}; }
    if (!Usable(p) || !natives.eventType || !natives.eventData) return false;
    if (eventIndex_.Active()) return eventCell_ != nullptr;
    auto* index = FindCell(p, natives.eventType);
    if (!index) return false;
    eventCell_ = FindCell(p, natives.eventData);
    if (!eventCell_) eventCell_ = ClubReader(*p);
    if (!eventCell_) return false;
    events_ = p;
    eventIndex_ = {index, natives.eventType, callback};
    *index = callback;
    return true;
}

// Chain for the current event only. Poker continues to see its own original slot between frames.
bool Bindings::ArmReader(Handler callback) {
    if (reader_.cell) return reader_.Active();
    if (!eventCell_ || !RegionHasAccess(eventCell_, sizeof(Handler), true) || !*eventCell_) return false;
    if (*eventCell_ != natives.eventData && (!events_ || ClubReader(*events_) != eventCell_)) return false;
    reader_ = {eventCell_, *eventCell_, callback};
    *eventCell_ = callback;
    return true;
}

Handler Bindings::ReleaseReader() {
    auto next = reader_.original;
    reader_.Restore();
    return next ? next : natives.eventData;
}

void Bindings::ReleaseEvents() {
    if (events_ && Program(kLoot) == events_) {
        reader_.Restore();
        eventIndex_.Restore();
    }
    reader_ = eventIndex_ = {};
    events_ = nullptr;
    eventCell_ = nullptr;
}

void Bindings::Release() {
    ReleasePortraits();
    ReleaseEvents();
    if (table_ && Program(kBlackjack) == table_) for (auto& slot : slots_) slot.Restore();
    slots_ = {};
    table_ = nullptr;
}

} // namespace bj
