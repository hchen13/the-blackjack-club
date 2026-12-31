#pragma once
#include "layout.h"

#include <string>

namespace bj {

struct Cards {
    std::array<int, 11> ranks{};
    int count{}, value{};
    void Read(layout::Cells hand);
};

struct SeatRecord {
    std::array<Cards, 2> cards{};
    std::array<int, 2> bets{};
    int before{}, after{}, opening{}, insurance{}, count{};
    Style type{};
};

struct Round {
    Terms terms{};
    int player{-1}, number{};
    Cards dealer{};
    std::array<SeatRecord, kSeats> seats{};
    void Observe(layout::Cells published, int i, Style type);
    std::string Line() const;
};

} // namespace bj
