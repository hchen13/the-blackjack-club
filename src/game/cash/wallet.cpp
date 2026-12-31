#include "wallet.h"
#include "native_call.h"

#include <limits>

namespace bj::cash {
using namespace layout;
namespace {
constexpr auto kCash = vm::Joaat("currency_cash");
constexpr unsigned kMale = 536905469, kFemale = 3942446130U;
constexpr int kFinalLoot = -1511724297;

// Read the currency entry used for the actor's stock robbery and loot interactions.
int Cash(const Handlers& h, unsigned ped) {
    std::uint64_t cents = std::numeric_limits<std::uint64_t>::max();
    Invoke(h.read, {reinterpret_cast<std::uintptr_t>(&cents), ped, kCash, 0, 0});
    return static_cast<int>(cents);
}

// Replace exactly one native currency item. No direct player-wallet credits.
bool Write(const Handlers& h, unsigned ped, int cents) {
    std::array<std::uint64_t, 23> request{};
    request[0] = 1;
    request[1] = request[12] = 10;
    request[2] = kCash;
    request[13] = static_cast<unsigned>(cents);
    const unsigned category = Invoke(h.male, {ped}) ? kMale : kFemale;
    return Invoke(h.write, {ped, reinterpret_cast<std::uintptr_t>(request.data()), category, 13, 2, 0}) != 0;
}
} // namespace

void Wallets::Configure(const Handlers* handlers, ActorLookup lookup) {
    natives_ = handlers;
    lookup_ = lookup;
    Clear();
}

// A financial identity is the occupant generation plus a live handle and matching entity address.
bool Wallets::Sync(const Table& table, Cells game, int i, bool leaving) {
    const auto& seat = table.At(i);
    const int ped = game[PedSlot(i)];
    if (!seat.generation || !Plausible(seat.settled) || ped <= 0 || ped == game[dealerPed] ||
        ped == game[PedSlot(table.Player())] || i == table.Player()) return false;
    const auto handle = static_cast<unsigned>(ped);
    auto& w = seats_[i];
    if (w.generation != seat.generation) w = {};
    const int amount = table.Rules().Unit() * seat.settled;
    if (w.ped && w.ped != ped) return false;
    if (!leaving && amount == w.target && (w.posted == StoredCents(amount) ||
        w.pending >= 0 || w.attempts >= 2 || w.spent)) return true;
    const auto actor = lookup_(ped);
    if (!actor || (w.actor && w.actor != actor) || ped == static_cast<int>(Invoke(natives_->playerPed, {})))
        return false;
    w.ped = ped;
    w.actor = actor;
    w.generation = seat.generation;
    if (w.target != amount) w.attempts = 0;
    w.target = amount;
    auto* claim = claims_.Find(ped, actor);
    if (w.spent || (claim && claim->taken)) return true;
    const int current = Cash(*natives_, handle);
    if (w.posted < 0 && w.pending < 0 && claim) w.posted = claim->stored;
    if (w.pending >= 0 && current == w.pending) {
        w.posted = current;
        w.pending = -1;
    }
    if (Invoke(natives_->looted, {handle}) || (w.posted >= 0 && current >= 0 && current < w.posted)) {
        if (claim) claim->taken = true;
        w.spent = true;
        return true;
    }
    if (w.posted >= 0 && current < 0) return true;
    const int stored = StoredCents(amount);
    if (stored == current && stored == w.posted) {
        claims_.Store({ped, i, amount, stored, 0, actor});
        return true;
    }
    ++w.attempts;
    if (!Write(*natives_, handle, stored)) {
        ++failures;
        return false;
    }
    ++posts;
    w.pending = stored;
    if (Cash(*natives_, handle) == stored) {
        w.posted = stored;
        w.pending = -1;
    }
    claims_.Store({ped, i, amount, stored, 0, actor});
    Invoke(natives_->flags, {handle, 0, 1});
    Invoke(natives_->flags, {handle, 1, 1});
    return true;
}

// A bet in progress never reduces the last settled wallet. Process only changed occupants and amounts.
void Wallets::Refresh(const Table& table, Cells game) {
    if (!natives_ || !lookup_ || !table.Matches(game) || game[player] != table.Player() ||
        game[PedSlot(table.Player())] <= 0) return;
    for (int i = 0; i < kSeats; ++i) {
        if (i == table.Player()) continue;
        if (game[engine + Seat(i)] != i) { seats_[i] = {}; continue; }
        if (game[shown + Seat(i)] == i) Sync(table, game, i, false);
    }
}

// Consume only a verified bjack_sp cash-out for a known actor. Pass every other request through.
bool Wallets::Departure(const Table& table, Cells game, vm::NativeContext& call) {
    if (!natives_ || !lookup_ || !call.result || !call.arguments || call.argument_count != 6 ||
        !table.Matches(game)) return false;
    const auto* args = call.arguments;
    const auto category = static_cast<unsigned>(args[2]);
    if ((category != kMale && category != kFemale) || static_cast<int>(args[3]) != 13 ||
        static_cast<int>(args[4]) != 2 || static_cast<int>(args[5]) != 0) return false;
    const auto request = static_cast<std::uintptr_t>(args[1]);
    if (request < game.address + requiredCells * 8 || request > game.address + 0x40000 ||
        request % 8 || !vm::RegionHasAccess(reinterpret_cast<void*>(request), 23 * 8)) return false;
    const Cells item{request};
    if (item[0] != 1 || item[1] != 10 || item[12] != 10 || static_cast<unsigned>(item[2]) != kCash) return false;
    for (int i = 0; i < kSeats; ++i) {
        if (i == table.Player() || game[PedSlot(i)] != static_cast<int>(args[0])) continue;
        if (!Sync(table, game, i, true)) return false;
        *call.result = 1;
        return true;
    }
    return false;
}

// Reconcile large amounts exactly once in the final AI event for a matching player and NPC.
void Wallets::ReceiptEvent(std::uint64_t index, std::uint64_t* data) {
    if (!data || !natives_ || !lookup_ || !vm::RegionHasAccess(data, 36 * sizeof(*data), true) ||
        static_cast<int>(Invoke(natives_->eventType, {0, index})) != kFinalLoot) return;
    const int actor = static_cast<int>(data[26]), ped = static_cast<int>(data[27]);
    if (actor <= 0 || ped <= 0 || actor == ped ||
        actor != static_cast<int>(Invoke(natives_->playerPed, {}))) return;
    auto* claim = claims_.Find(ped, lookup_(ped));
    if (!claim || claim->taken) return;
    last = Restore(*claim, std::span<std::uint64_t, 36>(data, 36));
    if (claim->taken) ++receipts;
}

} // namespace bj::cash
