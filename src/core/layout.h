#pragma once
#include "rules.h"

#include <bit>
#include <cstdint>
#include <cstring>

namespace bj::layout {

// RDR2 1491.50 bjack_sp. A VM slot has 8 bytes, integers and floats occupy its low half.
struct Cells {
    std::uintptr_t address{};
    int operator[](int n) const {
        int value;
        std::memcpy(&value, reinterpret_cast<const void*>(address + 8ull * n), sizeof(value));
        return value;
    }
    float Real(int n) const { return std::bit_cast<float>((*this)[n]); }
    Cells At(int n) const { return {address + 8ull * n}; }
    void Set(int n, int value) const {
        std::memcpy(reinterpret_cast<void*>(address + 8ull * n), &value, sizeof(value));
    }
};

inline constexpr int base = 14, player = base + 9, limits = base + 10;
inline constexpr int minimum = limits + 4, maximum = limits + 5, rebuy = limits + 6;
inline constexpr int shown = base + 17, engine = base + 756, engineStep = engine + 580;
inline constexpr int human = engine + 582, serial = engine + 701, stage = base + 1458;
inline constexpr int step = stage + 1, accepted = base + 1553, unit = base + 1564;
inline constexpr int doubled = base + 1565;
inline constexpr int callbacks = base + 1463, reactions = base + 1514, reactionTimers = base + 1519;
inline constexpr int transitions = base + 1485, inbox = base + 285, pending = base + 554;
inline constexpr int timers = base + 1711, scene = base + 1724, peds = scene + 946;
inline constexpr int dealerPed = scene + 1239, hud = base + 3218, displayUnit = hud + 199;
inline constexpr int command = dealerPed + 6, subcommand = dealerPed + 7, watched = dealerPed + 23;
inline constexpr int signals = dealerPed + 24, consumed = dealerPed + 25, omit = scene + 39;
inline constexpr int launcher = base + 3497, activity = launcher + 3, price = activity + 10;
inline constexpr int requiredCells = launcher + 113;
inline constexpr int messageType = 74303845, messageSize = 269;
inline constexpr int dealer = 2, roster = 27, balance = 1, insurance = 2, handIndex = 3;
inline constexpr int wager = 5, betCount = 7, hands = 9, handCount = 59, cardCount = 23, total = 24;

constexpr int Seat(int seat) { return roster + 1 + 60 * seat; }
constexpr int PedSlot(int seat) { return peds + 1 + 46 * seat; }
constexpr int SeatTransition(int seat) { return transitions + 1 + 6 * seat; }
constexpr int Dispatch(int phase) { return callbacks + 1 + phase; }
constexpr int Hand(int hand) { return hands + 25 * hand; }
constexpr Town ActivityTown(int id) {
    return id >= 0 && id <= 2 ? static_cast<Town>(2 - id) : Town::Unknown;
}

// Check an independent identifier, minigame type and physical position before any writes.
inline Town Saloons(Cells game) {
    const Town town = ActivityTown(game[activity]);
    if (town == Town::Unknown || game[activity + 1] != 0 || game[activity + 13] == 4) return Town::Unknown;
    return Locate(game.Real(activity + 6), game.Real(activity + 7)) == town ? town : Town::Unknown;
}

// Independently verify each nested native array and its stride.
inline bool BoardValid(Cells board) {
    if (board[dealer] != 11 || board[roster] != kSeats) return false;
    for (int i = 0; i < kSeats; ++i) {
        const Cells row = board.At(Seat(i));
        if (row[4] != 2 || row[8] != 2 || row[Hand(0)] != 11 || row[Hand(1)] != 11 ||
            (row[0] != i && row[0] != -1)) return false;
    }
    return true;
}

// Match markers in the UI, engine, seat animations, launcher and deck before entry.
inline bool LayoutValid(Cells game) {
    return game[peds] == kSeats && game[timers] == kSeats && game[engine + 592] == 52 &&
           game[engine + 561] == kSeats && game[engine + 548] == kSeats &&
           BoardValid(game.At(engine)) && BoardValid(game.At(shown));
}

} // namespace bj::layout
