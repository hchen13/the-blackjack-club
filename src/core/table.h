#pragma once
#include "round.h"

#include <optional>

namespace bj {

struct Occupant {
    int settled{-1};
    unsigned generation{};
    Gambler gambler{};
    bool wagered{};
};

enum class Change { Ignored, Rejected, Opened, Updated, Settled };

// A single lifetime of bjack_sp. Contains no pointers into game memory.
class Table {
public:
    explicit Table(unsigned seed = 1) : random_(seed) {}
    bool Begin(layout::Cells game, Terms terms, int debit);
    Change Publish(layout::Cells game, layout::Cells packet, bool changeWagers);
    bool Matches(layout::Cells game) const;
    void Reset();
    const Occupant& At(int i) const { return seats_[i]; }
    const Terms& Rules() const { return terms_; }
    int Player() const { return player_; }
    bool Active() const { return ValidSeat(player_); }
    bool Armed() const { return terms_.Valid(); }
    int Count() const { return finished_; }
    const Round& Current() const { return round_; }
    std::optional<Round> TakeResult();
private:
    bool ValidUpdate(layout::Cells game, layout::Cells board) const;
    bool AcceptPlayer(layout::Cells game, layout::Cells board);
    void AcceptSeat(layout::Cells state, layout::Cells board, int i);
    void FirstBet(layout::Cells state, layout::Cells board, int i, bool changeWagers);
    void Settle(layout::Cells board, int sequence);
    Terms terms_{};
    int player_{-1}, originalUnits_{}, finished_{};
    unsigned generation_{};
    std::array<Occupant, kSeats> seats_{};
    Round round_{};
    std::optional<Round> result_{};
    std::mt19937 random_;
};

} // namespace bj
