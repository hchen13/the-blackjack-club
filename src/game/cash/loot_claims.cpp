#include "loot_claims.h"

#include "../vm_layout.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bj::cash {
namespace {
constexpr auto kCash = vm::Joaat("currency_cash");
constexpr int kCapacity = 10;
constexpr int kItems = 2, kAmounts = 13;
}

// Handles are reusable; the same hash or the same seat is not enough to identify a player.
Claim* LootClaims::Find(int ped, std::uintptr_t actor) {
    if (!actor) return nullptr;
    for (auto& entry : entries_) {
        if (entry.ped == ped && entry.actor == actor) return &entry;
    }
    return nullptr;
}

// Keep a single replacement value, not a running sum of successive pots.
void LootClaims::Store(Claim next) {
    if (!next.actor) return;
    if (auto* entry = Find(next.ped, next.actor)) {
        if (!entry->taken) *entry = next;
        return;
    }
    entries_.push_back(next);
}

// Entity pool lifetime, not the lifetime of bjack_sp, determines when to drop the record.
void LootClaims::Prune(ActorLookup lookup) {
    std::erase_if(entries_, [lookup](const Claim& entry) { return lookup(entry.ped) != entry.actor; });
}

// Reconcile only the final event's currency total, never a preview or the player's wallet.
Receipt Restore(Claim& claim, std::span<std::uint64_t, 36> data) {
    const int count = static_cast<int>(data[0]);
    Receipt result{claim.ped, claim.seat, claim.total, -1, -1};
    if (claim.taken || count < 0 || count > kCapacity ||
        static_cast<int>(data[1]) != kCapacity || static_cast<int>(data[12]) != kCapacity) return result;
    int first = -1;
    std::int64_t observed{};
    for (int i = 0; i < count; ++i) {
        if (static_cast<std::uint32_t>(data[kItems + i]) != kCash) continue;
        const int cents = static_cast<int>(data[kAmounts + i]);
        if (cents < 0) return result;
        observed += cents;
        if (first == -1) first = i;
    }
    if (observed > std::numeric_limits<int>::max()) return result;
    result.observed = static_cast<int>(observed);
    // Missing or depleted cash can mean a previous robbery. Never manufacture a new item.
    // Increase a payout only when it contains the exact stored amount or a native bonus.
    auto target = observed;
    if (observed > 0 && observed == claim.stored) target = std::max<std::int64_t>(claim.total, observed);
    if (claim.stored < claim.total && observed > claim.stored) {
        for (const float multiplier : {1.1f, 1.1f + 0.1f}) {
            if (observed == static_cast<int>(std::ceil(claim.stored * multiplier))) {
                target = static_cast<std::int64_t>(std::ceil(claim.total * multiplier));
                break;
            }
        }
    }
    if (target > std::numeric_limits<int>::max()) return result;
    result.forwarded = static_cast<int>(target);
    if (target > observed && first != -1) {
        data[kAmounts + first] = static_cast<std::uint32_t>(data[kAmounts + first]) + target - observed;
    }
    claim.taken = true;
    return result;
}

} // namespace bj::cash
