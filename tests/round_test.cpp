#include "check.h"

namespace bj::tests {

// Recreate revealed board messages, including clearing wagers at payout.
static void CardsAt(Cells hand, std::initializer_list<int> cards, int score) {
    hand.Set(23, static_cast<int>(cards.size()));
    hand.Set(24, score);
    int n = 0;
    for (int c : cards) { hand.Set(1 + 2 * n, c); ++n; }
}

void TestRound() {
    Fixture s;
    s.Open();
    s.Guest(1, s.norm);
    auto hero = s.state.At(Seat(0)), npc = s.state.At(Seat(1));
    s.Bet(1, 2, false);
    s.Bet(0, 2);
    CHECK(npc[wager] == 2 && npc[balance] == 398 && s.table.At(1).settled == 400);
    hero.Set(59, 1); npc.Set(59, 1);
    CardsAt(hero.At(9), {14, 13}, 21);
    CardsAt(npc.At(9), {9, 10}, 19);
    CardsAt(s.state.At(2), {14}, 11);
    s.game.Set(engineStep, 2);
    CHECK(s.Send() == Change::Updated);
    npc.Set(2, 1); npc.Set(1, 397);
    CHECK(s.Send() == Change::Updated);
    hero.Set(5, 0); hero.Set(1, 403);
    npc.Set(2, 0); npc.Set(5, 0);
    CardsAt(s.state.At(2), {9, 14}, 20);
    s.Finish();
    const auto natural = s.table.TakeResult();
    CHECK(natural && natural->seats[0].after == 403 && natural->seats[0].opening == 2);
    CHECK(natural->seats[1].insurance == 1 && natural->seats[1].after == 397);
    CHECK(natural->Line().find("dealer=[9,A]=20") != std::string::npos);
    CHECK(natural->Line().find("net=15") != std::string::npos);
    CHECK(s.table.At(1).gambler.streak == -1 && s.table.At(1).settled == 397);
    CHECK(s.Send() == Change::Updated && !s.table.TakeResult());
    for (auto row : {hero, npc}) { row.Set(59, 0); row.Set(7, 0); row.Set(2, -1); }
    CHECK(s.Send() == Change::Updated);
    s.Bet(0, 10);
    hero.Set(59, 1);
    CardsAt(hero.At(9), {8, 8}, 16);
    CHECK(s.Send() == Change::Updated);
    hero.Set(1, 383); hero.Set(7, 2); hero.Set(59, 2); hero.Set(6, 10);
    CardsAt(hero.At(9), {8, 3}, 11);
    CardsAt(hero.At(34), {8, 12}, 18);
    CHECK(s.Send() == Change::Updated);
    hero.Set(1, 373); hero.Set(5, 20);
    CardsAt(hero.At(9), {8, 3, 10}, 21);
    CHECK(s.Send() == Change::Updated);
    hero.Set(1, 413); hero.Set(5, 0); hero.Set(6, 0);
    CardsAt(s.state.At(2), {10, 9}, 19);
    s.Finish();
    const auto split = s.table.TakeResult();
    CHECK(split && split->number == 2 && split->seats[0].bets[0] == 20 && split->seats[0].bets[1] == 10);
    CHECK(split->seats[0].before == 403 && split->seats[0].after == 413);
    CHECK(split->Line().find("(double)") != std::string::npos && split->Line().find("hand2=") != std::string::npos);
    CHECK(!s.table.TakeResult());
    s.table.Reset();
    CHECK(!s.table.Armed() && !s.table.Active() && s.table.At(1).generation == 0);
}
} // namespace bj::tests
