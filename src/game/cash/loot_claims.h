#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace bj::cash {

using ActorLookup = std::uintptr_t (*)(int);

// Leave room for the game's two 10% loot bonuses before the 16-bit item is unpacked.
constexpr int StoredCents(int total) { return total > 54000 ? 54000 : total; }

struct Claim {
    int ped{}, seat{}, total{}, stored{}, pocket{};
    std::uintptr_t actor{};
    bool taken{};
};

struct Receipt {
    int ped{}, seat{}, total{}, observed{}, forwarded{};
};

// Only live NPCs retain claims; a new dealer, a new occupant or a table reset cannot inherit one.
class LootClaims {
public:
    // Return a matching entity, never a seat or another NPC of the same model.
    [[nodiscard]] Claim* Find(int ped, std::uintptr_t actor);
    // Replace one unfinished payout with the most recent settlement.
    void Store(Claim next);
    // Forget unloaded actors without keeping them in the world.
    void Prune(ActorLookup lookup);
    // Clear all old identities at the start of a new game session.
    void Clear() { entries_.clear(); }
    // Avoid running extra native calls when there are no table actors.
    [[nodiscard]] bool Empty() const { return entries_.empty(); }
private:
    std::vector<Claim> entries_;
};

// Update the cash item in the event consumed by short_update, leaving all other loot intact.
[[nodiscard]] Receipt Restore(Claim& claim, std::span<std::uint64_t, 36> data);

} // namespace bj::cash
