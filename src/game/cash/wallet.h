#pragma once
#include "loot_claims.h"
#include "../bindings.h"
#include "core/table.h"

namespace bj::cash {

class Wallets {
public:
    void Configure(const Handlers* handlers, ActorLookup lookup);
    void Refresh(const Table& table, layout::Cells game);
    bool Departure(const Table& table, layout::Cells game, vm::NativeContext& call);
    void ReceiptEvent(std::uint64_t index, std::uint64_t* data);
    void End() { seats_ = {}; }
    void Prune() { if (lookup_) claims_.Prune(lookup_); }
    bool Empty() const { return claims_.Empty(); }
    void Clear() { End(); claims_.Clear(); last = {}; }
    unsigned posts{}, failures{}, receipts{};
    Receipt last{};
private:
    struct Wallet {
        int ped{}, posted{-1}, pending{-1}, target{-1};
        unsigned generation{}, attempts{};
        std::uintptr_t actor{};
        bool spent{};
    };
    bool Sync(const Table& table, layout::Cells game, int i, bool leaving);
    std::array<Wallet, kSeats> seats_{};
    LootClaims claims_;
    const Handlers* natives_{};
    ActorLookup lookup_{};
};

} // namespace bj::cash
