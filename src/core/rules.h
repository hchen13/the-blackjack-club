#pragma once
#include <array>
#include <cstdint>
#include <random>
#include <string_view>

namespace bj {

inline constexpr int kSeats = 4, kStack = 400, kMin = 2;
enum class Town { VanHorn, Rhodes, Blackwater, Unknown };
enum class Style { Cautious, Regular, Bold, Press, Chase, HighRoller };
inline constexpr std::array<std::string_view, 3> kTowns{"VanHorn", "Rhodes", "Blackwater"};
inline constexpr std::array<std::string_view, 6> kStyles{
    "cautious", "regular", "bold", "press", "chase", "high-roller"};

struct Terms {
    Town town{Town::Unknown};
    int cents{};
    bool night{};
    int Unit() const { return cents / kStack; }
    int Minimum() const { return kMin * Unit(); }
    bool Valid() const {
        return town >= Town::VanHorn && town <= Town::Blackwater &&
               cents >= kStack && cents <= 500000 && cents % kStack == 0;
    }
};

struct Config {
    std::array<int, 3> day{400, 2000, 10000};
    std::array<int, 3> night{4000, 20000, 100000};
    bool enabled{true}, npcBets{true}, npcCash{true}, skip{true}, trace{};
    bool portraits{true};
    int history{10};
    Terms At(Town town, int hour) const;
};

struct Gambler {
    Style type{Style::Regular};
    int streak{};
    void Result(int net);
    int Wager(std::mt19937& random, int available, int original) const;
};

// Town and money helpers used by the activity launcher and the in-table adapter.
Town Locate(float x, float y);
int NativeUnit(int price);
int OpeningUnits(int original, int standard);
Style PickStyle(std::mt19937& random);
constexpr bool ValidSeat(int id) { return id >= 0 && id < kSeats; }
constexpr bool Plausible(int chips) { return chips >= 0 && chips <= 100000; }

} // namespace bj
