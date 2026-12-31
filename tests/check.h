#pragma once
#include "core/table.h"
#include "core/skip.h"
#include <stdexcept>
#include <iostream>

inline int checks;
#define CHECK(x) do { ++checks; if (!(x)) throw std::runtime_error(std::string(__FILE__) + " " + std::to_string(__LINE__) + " failed " #x); } while(false)

namespace bj::tests {
using namespace layout;
using Buffer = std::array<std::uint64_t, 4200>;

// Synthetic native stack. Match the game-side constants independently of the core formulas.
struct Fixture {
    Buffer memory{};
    Cells game{reinterpret_cast<std::uintptr_t>(memory.data())};
    Cells state{game.At(770)}, visible{game.At(31)}, packet{game.At(3700)};
    Table table{1234};
    Terms terms{};
    int norm{};
    explicit Fixture(Terms rules = {Town::Rhodes, 2000, false}) : terms(rules) {
        const int id = static_cast<int>(terms.town);
        game.Set(3514, 2 - id);
        game.Set(3515, 0);
        const float x[]{2940, 1340, -815}, y[]{521, -1373, -1320};
        game.Set(3520, std::bit_cast<int>(x[id]));
        game.Set(3521, std::bit_cast<int>(y[id]));
        game.Set(3524, terms.cents);
        game.Set(3525, id);
        for (int n : {2684, 1725, 1318, 1331}) game.Set(n, 4);
        game.Set(1362, 52);
        game.Set(1352, -1);
        for (const auto board : {state, visible}) {
            board.Set(0, -1);
            board.Set(2, 11);
            board.Set(27, 4);
            for (int j = 0; j < 4; ++j) {
                auto row = board.At(28 + 60 * j);
                row.Set(0, -1); row.Set(2, -1); row.Set(3, -1);
                row.Set(4, 2); row.Set(8, 2); row.Set(9, 11); row.Set(34, 11);
            }
        }
        const int cost = NativeUnit(terms.cents);
        norm = terms.cents / cost;
        game.Set(1578, cost);
        game.Set(3431, cost);
    }
    Fixture(const Fixture&) = delete;
    Change Send(bool wagers = true) {
        packet.Set(0, 74303845);
        for (int i = 0; i < 268; ++i) packet.Set(i + 1, state[i]);
        const auto change = table.Publish(game, packet, wagers);
        for (int i = 0; i < 268; ++i) visible.Set(i, packet[i + 1]);
        return change;
    }
    void Open(int id = 0) {
        CHECK(table.Begin(game, terms, terms.cents));
        game.Set(28, 2);
        game.Set(29, 500 / game[1578]);
        game.Set(30, norm);
        game.Set(1352, id);
        auto row = state.At(Seat(id));
        row.Set(0, id);
        row.Set(1, norm);
        CHECK(Send() == Change::Opened);
        game.Set(23, id);
        game.Set(PedSlot(id), 100);
        CHECK(table.Matches(game));
    }
    void Guest(int i, int units, int ped = 222) {
        auto row = state.At(Seat(i));
        row.Set(0, i);
        row.Set(balance, units);
        row.Set(betCount, 0);
        row.Set(handCount, 0);
        game.Set(PedSlot(i), ped);
        CHECK(Send() == Change::Updated);
    }
    void Bet(int i, int chips, bool wagers = true) {
        auto row = state.At(Seat(i));
        row.Set(balance, row[balance] - chips);
        row.Set(wager, chips);
        row.Set(betCount, 1);
        game.Set(engineStep, 1);
        CHECK(Send(wagers) == Change::Updated);
    }
    void Finish() {
        game.Set(engineStep, 0);
        game.Set(serial, game[serial] + 1);
        CHECK(Send() == Change::Settled);
    }
};

void TestTable();
void TestRound();
void TestSkip();
void TestCash();
} // namespace bj::tests
