#include "check.h"

namespace bj::tests {

// Exercise six shifts, all seats, market transitions, repeat packets and fresh occupants.
void TestTable() {
    const Config defaults;
    const int buy[] = {400, 2000, 10000, 4000, 20000, 100000};
    const int native[] = {1, 10, 100, 10, 100, 500};
    for (int n = 0; n < 6; ++n) {
        const auto town = static_cast<Town>(n % 3);
        const auto terms = defaults.At(town, n < 3 ? 9 : 21);
        CHECK(terms.Valid() && terms.cents == buy[n] && terms.Minimum() * 200 == terms.cents);
        CHECK(terms.night == (n >= 3) && NativeUnit(buy[n]) == native[n]);
        CHECK(defaults.At(town, 8).night && !defaults.At(town, 20).night);
        for (int i = 0; i < 4; ++i) {
            Fixture s(terms);
            s.Open(i);
            CHECK(s.game[28] == 2 && s.game[29] == 400 && s.game[30] == 400);
            CHECK(s.game[3524] == buy[n] && s.game[1578] == buy[n] / 400 && s.game[3431] == s.game[1578]);
            CHECK(s.state[Seat(i) + 1] == 400 && s.visible[Seat(i) + 1] == 400);
            const int guest = (i + 1) % 4;
            s.Guest(guest, s.norm - s.norm / 3);
            const auto entry = s.table.At(guest);
            CHECK(entry.settled >= 267 && entry.settled <= 268);
            CHECK(s.Send() == Change::Updated && s.table.At(guest).generation == entry.generation);
            CHECK(s.visible[Seat(guest) + 1] == entry.settled);
            s.state.Set(Seat(guest), -1);
            CHECK(s.Send() == Change::Updated && s.table.At(guest).settled == -1);
            s.Guest(guest, s.norm, 333);
            CHECK(s.table.At(guest).generation != entry.generation && s.table.At(guest).settled == 400);
            s.Bet(guest, 6);
            const Cells row = s.state.At(Seat(guest));
            const int actual = row[wager];
            CHECK(actual >= 2 && actual <= 120 && actual % 2 == 0);
            CHECK(row[balance] + actual == 400 && s.visible[Seat(guest) + wager] == actual);
            CHECK(s.Send() == Change::Updated && row[wager] == actual);
            CHECK(s.table.At(guest).settled == 400);
            s.Bet(i, 400);
            CHECK(s.state[Seat(i) + balance] == 0 && s.visible[Seat(i) + wager] == 400);
            CHECK(s.table.Rules().cents == terms.cents && !s.table.Begin(s.game, terms, terms.cents));
        }
    }
    Fixture bad;
    CHECK(!bad.table.Begin(bad.game, bad.terms, bad.terms.cents - 1));
    bad.game.Set(3515, 2);
    CHECK(!bad.table.Begin(bad.game, bad.terms, bad.terms.cents));
    bad.game.Set(3515, 0);
    bad.game.Set(3520, 0);
    CHECK(!bad.table.Begin(bad.game, bad.terms, bad.terms.cents));
    Fixture mismatch;
    mismatch.Open();
    mismatch.game.Set(1362, 42);
    const auto pre = mismatch.state[Seat(0) + balance];
    CHECK(mismatch.Send() == Change::Rejected && mismatch.state[Seat(0) + balance] == pre);
    CHECK(OpeningUnits(1, 100) == 0 && OpeningUnits(133, 100) == 532);
    CHECK(!defaults.At(Town::Unknown, 12).Valid() && !defaults.At(Town::VanHorn, 24).Valid());

    std::mt19937 random{42};
    const int caps[]{4, 10, 30, 40, 60, 50};
    for (int i = 0; i < 6; ++i) {
        Gambler g{static_cast<Style>(i)};
        for (int j = 0; j < 5; ++j) g.Result(i == 4 ? -1 : 1);
        for (int stack = 0; stack < 650; ++stack) {
            const int w = g.Wager(random, stack, 8);
            CHECK(w >= 0 && w <= stack && w <= caps[i] * 2 && w % 2 == 0);
        }
        g.Result(-1); g.Result(0); g.Result(1);
        CHECK(g.streak == 1);
    }
}
} // namespace bj::tests
