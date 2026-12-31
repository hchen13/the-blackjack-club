#include "rules.h"

#include <algorithm>
#include <cmath>

namespace bj {

// Resolve the shift once at entry. A session holds its own copy until teardown.
Terms Config::At(Town town, int hour) const {
    if (town < Town::VanHorn || town > Town::Blackwater || hour < 0 || hour > 23) return {};
    const bool late = hour >= 21 || hour < 9;
    return {town, (late ? night : day)[static_cast<int>(town)], late};
}

// Only Story Mode saloons have an active record inside these circles.
Town Locate(float x, float y) {
    struct Site { float x, y; Town town; };
    constexpr Site sites[]{{2938.5818f, 520.6577f, Town::VanHorn}, {1339.5615f, -1372.1733f, Town::Rhodes},
                           {-813.2971f, -1324.2848f, Town::Blackwater}};
    for (const auto& site : sites) {
        const float dx = site.x - x, dy = site.y - y;
        if (dx * dx + dy * dy < 12.f * 12.f) return site.town;
    }
    return Town::Unknown;
}

// Match the stock denomination chosen before the original payment is issued.
int NativeUnit(int price) {
    for (int coin : {500, 100, 50, 10, 5, 1})
        if (price / coin >= 100 && price % coin == 0) return coin;
    return 1;
}

// Preserve the game's existing random draw. A fresh replacement carries exactly one buy-in.
int OpeningUnits(int original, int standard) {
    if (standard < 100 || standard > 500000 ||
        original < standard - standard / 3 || original > standard + standard / 3) return 0;
    return (original * kStack + standard / 2) / standard;
}

// Weight modest bettors more heavily so high wagers keep their significance.
Style PickStyle(std::mt19937& random) {
    const int roll = std::uniform_int_distribution<int>(1, 100)(random);
    if (roll <= 28) return Style::Cautious;
    if (roll <= 60) return Style::Regular;
    if (roll <= 76) return Style::Bold;
    if (roll <= 86) return Style::Press;
    if (roll <= 96) return Style::Chase;
    return Style::HighRoller;
}

// Ties leave a streak intact. Only settled rounds can change it.
void Gambler::Result(int net) {
    if (net > 0) streak = std::min(8, std::max(0, streak) + 1);
    if (net < 0) streak = std::max(-8, std::min(0, streak) - 1);
}

// Alter only the first wager. Native AI still handles every subsequent decision.
int Gambler::Wager(std::mt19937& random, int available, int original) const {
    const auto draw = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(random); };
    int count{};
    switch (type) {
    case Style::Cautious: count = original / kMin; break;
    case Style::Regular: count = draw(1, 10); break;
    case Style::Bold: count = draw(1, 100) <= 45 ? draw(13, 30) : draw(5, 12); break;
    case Style::Press: count = draw(2, 4 + 9 * std::clamp(streak, 0, 4)); break;
    case Style::Chase: count = draw(2, 4 + 14 * std::clamp(-streak, 0, 4)); break;
    case Style::HighRoller: count = draw(10, 50); break;
    }
    return kMin * std::clamp(count, 0, std::clamp(available, 0, kStack) / kMin);
}

} // namespace bj
