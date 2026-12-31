#include "round.h"

#include <algorithm>
#include <sstream>

namespace bj {
using namespace layout;

// Read only the hand made visible to the native client. Never inspect the shoe.
void Cards::Read(Cells hand) {
    const int size = hand[cardCount];
    if (size < 1 || size > 11 || size < count) return;
    for (int j = 0; j < size; ++j) ranks[j] = hand[1 + 2 * j];
    count = size;
    value = hand[total];
}

// Preserve peak commitments. The game zeroes paid and lost wagers during settlement.
void Round::Observe(Cells published, int i, Style type) {
    const auto row = published.At(Seat(i));
    auto& s = seats[i];
    if (row[0] != i) return;
    if (!s.opening && row[betCount] == 1 && row[wager] > 0 && row[wager] <= kStack) {
        s.type = type;
        s.opening = row[wager];
        s.before = row[balance] + s.opening;
        s.bets[0] = s.opening;
    }
    if (!s.opening) return;
    s.after = row[balance];
    s.count = std::max(s.count, std::clamp(row[handCount], 0, 2));
    s.insurance = std::max(s.insurance, row[layout::insurance]);
    for (int j = 0; j < s.count; ++j) {
        s.bets[j] = std::max(s.bets[j], row[layout::wager + j]);
        s.cards[j].Read(row.At(Hand(j)));
    }
}

// Render compact rank lists that remain legible in a one-line-per-round log.
static std::string CardText(const Cards& cards) {
    static constexpr const char* names[]{"?", "A", "2", "3", "4", "5", "6", "7", "8",
                                         "9", "10", "J", "Q", "K", "A"};
    std::ostringstream out;
    out << '[';
    for (int j = 0; j < cards.count; ++j) {
        const int rank = cards.ranks[j];
        if (j) out << ',';
        out << names[(rank >= 0 && rank <= 14) ? rank : 0];
    }
    out << "]=" << cards.value;
    return out.str();
}

// Use actual settled balances, including native insurance and all split hands.
std::string Round::Line() const {
    std::ostringstream out;
    if (!terms.Valid()) return {};
    const int coin = terms.Unit();
    out << kTowns[static_cast<int>(terms.town)] << (terms.night ? " night" : " day")
        << " buyin_cents=" << terms.cents << " hand=" << number << " dealer=" << CardText(dealer);
    for (int i = 0; i < kSeats; ++i) {
        const auto& s = seats[i];
        if (!s.opening) continue;
        out << " | " << (i == player ? "player" : "npc") << i;
        if (i != player) out << ' ' << kStyles[static_cast<int>(s.type)];
        out << " opening=" << s.opening * coin << " insurance=" << s.insurance * coin;
        for (int j = 0; j < s.count; ++j) {
            out << " hand" << (j + 1) << '=' << CardText(s.cards[j]) << '@' << s.bets[j] * coin;
            if (s.bets[j] == s.opening * 2) out << "(double)";
        }
        out << " start=" << s.before * coin << " end=" << s.after * coin
            << " net=" << (s.after - s.before) * coin;
    }
    return out.str();
}

} // namespace bj
