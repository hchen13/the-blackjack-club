#pragma once
#include "skip_replay.h"
#include <filesystem>
#include <fstream>

namespace bj::tests {

// Timed observations from 0.1.4. The host emulates stock events, including
// func_434's timer read. The loaded ASI owns the input, timer edit, camera
// calls, one-shot scene dispatch and cleanup. Each frame is 25 ms.
struct Boundary {
    enum class Case { None, Arrival, Retry, Double, Bust25, Bust29, BustGap };
    Case which{Case::None};
    bool Active() const { return which != Case::None; }
    bool Bust() const { return which == Case::Bust25 || which == Case::Bust29 || which == Case::BustGap; }
    int Hero() const { return Bust() ? 1 : 2; }
    static constexpr int guest = PedSlot(3), stakeTimer = timers + 1 + 3*3;
    static constexpr int entryTimer = guest + 11;
    static constexpr float stakeStart = 6.f;
    static float Now(int n) { return 1.f + n * .025f; }

    static void StartBet(Replay& r, int n, int fades, bool armed) {
        const auto g = r.g;
        if (n == 1) {
            r.Step(2, 5, -1, 3, 5);
            g.Set(accepted, 1);
            g.Set(shown+Seat(1), 1); g.Set(PedSlot(1), 444);
            g.Set(shown+Seat(3), 3); g.Set(guest, 335); g.Set(guest+1, 1);
            g.Set(SeatTransition(3), 1); g.Set(SeatTransition(3)+1, 4);
            g.Set(guest+6, 3); g.Set(guest+7, 3); g.Set(guest+38, 1);
            g.Set(entryTimer, 1); g.Set(entryTimer+1, std::bit_cast<int>(1.f));
            g.Set(stakeTimer, 1); g.Set(stakeTimer+1, std::bit_cast<int>(stakeStart));
        }
        if (n == 2) { CHECK(!fades && r.prompt && !r.screen); r.press = true; }
        if (n >= 3) CHECK(fades == 1 && r.screen && !r.prompt);
        CHECK(g.Real(entryTimer+1) == 1.f && g.Real(stakeTimer+1) == stakeStart);
        if (n == 43) {
            CHECK(armed);
            const auto cut = r.Dispatch();
            CHECK(cut.updated && !(cut.resets & 8));
            r.Step(2, 5, -1, 3);
        } else CHECK(!armed);
    }

    // Hand 6 in Rhodes. Seat 4 is registered between two hands. Its seat
    // record clears before motion 3.4 ends. It must still post its own bet.
    static bool Arrival(Replay& r, int n, int fades, bool armed) {
        const auto g = r.g;
        if (n <= 54) StartBet(r, n, fades, armed);
        if (n == 54) {
            g.Set(SeatTransition(3), 0); g.Set(SeatTransition(3)+1, 0);
            g.Set(guest+7, 4); g.Set(guest+36, 1);
            g.Set(entryTimer+1, std::bit_cast<int>(Now(n)));
        }
        if (n >= 55 && n <= 85) CHECK(fades == 1 && r.screen && !r.prompt);
        if (n == 55) {
            CHECK(!armed && g[guest+6] == 3 && g[guest+7] == 4);
            CHECK(Now(n) - g.Real(entryTimer+1) > 20.f);
            // Native immediate scenario exit resets the entry timer.
            g.Set(guest+7, 1); g.Set(entryTimer+1, std::bit_cast<int>(Now(n)));
        }
        if (n >= 55 && n <= 75) {
            CHECK(!armed && g[guest+6] == 3 && g[guest+7] == 1);
            CHECK(g.Real(entryTimer+1) == Now(55) && g.Real(stakeTimer+1) == stakeStart);
        }
        if (n == 75) { g.Set(guest+6, 1); g.Set(guest+7, 0); g.Set(guest+38, 0); }
        if (n == 76) {
            CHECK(!armed && g.Real(stakeTimer+1) < Now(n));
            g.Set(stakeTimer, 0); g.Set(guest+6, 8);
            g.Set(shown+Seat(3)+betCount, 1); g.Set(shown+Seat(3)+wager, 20);
        }
        if (n == 77) {
            CHECK(r.Dispatch().resets == 8);
            g.Set(guest+6, 1); g.Set(accepted, 0); r.Step(3, 6, -1, 0);
        }
        if (n == 78) r.Step(3, 8, -1, 0, 6, 7);
        if (n == 79) { CHECK(r.Dispatch().rebuilt); r.Step(7, 36, 0, 0); }
        if (n == 80) r.Step(7, 29, 1, 0, 8, 7);
        if (n == 81) { CHECK(r.Dispatch().rebuilt); r.Step(7, 17, 2, 0, 3, 2); }
        if (n == 82) { CHECK(r.Dispatch().updated); r.Step(7, 19, 2, 0); }
        if (n == 83) { CHECK(!armed); g.Set(hud+269, 1); }
        if (n >= 83) CHECK(g[shown+Seat(3)+wager] == 20 && g[guest] == 335);
        if (n >= 89) CHECK(!r.screen && !r.prompt && g[hud+269] && !armed);
        return n == 130;
    }

    // A delayed actor still walking cannot be retired. The screen must
    // recover quickly, and one new press is possible once the deal starts.
    static bool Retry(Replay& r, int n, int fades, bool armed) {
        const auto g = r.g;
        if (n <= 114) StartBet(r, n, fades, armed);
        if (n >= 115 && n <= 165) {
            CHECK(!r.screen && !r.prompt && !armed && fades == 1);
            CHECK(g.Real(entryTimer+1) == 1.f && g.Real(stakeTimer+1) == stakeStart);
            r.press = (n % 2 == 0);
        }
        if (n == 165) {
            g.Set(SeatTransition(3), 0); g.Set(guest+6, 1); g.Set(guest+7, 0);
            g.Set(accepted, 0); r.Step(3, 8, -1, 0, 6, 7);
        }
        if (n == 166) { CHECK(!r.screen && r.prompt); r.press = true; }
        if (n >= 167 && n <= 213) CHECK(fades == 2 && r.screen && !r.prompt);
        if (n == 207) { CHECK(r.Dispatch().rebuilt); r.Step(7, 17, 2, 0, 3, 2); }
        if (n == 208) { CHECK(r.Dispatch().updated); r.Step(7, 19, 2, 0); g.Set(hud+269, 1); }
        if (n >= 214) CHECK(!r.screen && !r.prompt && g[hud+269]);
        return n == 255;
    }

    static bool Double(Replay& r, int n, int fades, bool armed) {
        const auto g = r.g;
        const int hero = shown + Seat(2);
        if (n == 1) {
            r.Step(7, 25, 2, 0);
            g.Set(doubled, 1); g.Set(hero+handCount, 1); g.Set(hero+handIndex, 0);
            g.Set(hero+hands+cardCount, 3); g.Set(hero+hands+total, 12);
        }
        if (n == 10) r.Step(7, 26, 2, 0, 7, 7);
        if (n <= 60) CHECK(!r.prompt && !fades && !armed);
        if (n == 60) g.Set(dealerPed+17, 1);
        if (n == 61) { CHECK(r.prompt && !r.screen && g[shown] == 2); r.press = true; }
        if (n == 62) g.Set(step, 3);
        if (n == 63) r.Step(8, 10, 2, 23, 7, 7);
        if (n == 90) r.Step(8, 11, 2, 23, 3, 2);
        if (n >= 62 && n <= 108) CHECK(r.screen && !r.prompt && fades == 1);
        if (n == 102) {
            CHECK(r.Dispatch().updated); r.Step(8, 13, 2, 0, 12, 13);
            g.Set(shown+dealer+cardCount, 3); g.Set(dealerPed+33, 3);
        }
        if (n == 103) {
            CHECK(r.Dispatch().posted == 4097);
            g.Set(step, 14); g.Set(hud+201, 27);
        }
        if (n >= 109) CHECK(!r.screen && !r.prompt && g[hud+201] == 27);
        return n == 150;
    }

    // Rhodes 0.1.5, requests 18, 20 and 34. The game advanced from a bust
    // collection to 7.3 with the old actor, then the next actor at 7.19.
    // Model the exhausted hand cursor produced by the native phase loop.
    bool AfterBust(Replay& r, int n, int fades, bool armed) const {
        const auto g = r.g;
        const int hero = shown + Seat(1), count = which == Case::Bust25 ? 3 : 2;
        const int next = which == Case::BustGap ? 3 : 2;
        r.pad = which != Case::BustGap;
        if (n == 1) {
            r.Step(7, 22, 1, 0, 7, 7);
            g.Set(hero+handCount, 1); g.Set(hero+handIndex, 0);
            g.Set(hero+hands+cardCount, 3);
            g.Set(hero+hands+total, which == Case::Bust29 ? 29 : 25);
            g.Set(PedSlot(next), 444); g.Set(shown+Seat(next), next);
            g.Set(shown+Seat(next)+handCount, 1);
        }
        if (n <= 4) CHECK(!r.screen && !r.prompt && !armed);
        if (n == 4) g.Set(step, 32);
        if (n == 5) g.Set(step, 33);
        if (n == 7) r.Step(7, 34, 1, 0, 9, 18);
        if (n >= 5 && n <= 8) CHECK(!r.screen && r.prompt && !armed);
        if (n == 8) r.press = true;
        if (n >= 9 && n <= 62) CHECK(fades == 1 && r.screen && !r.prompt);
        if (n == 49) {
            CHECK(armed && r.Dispatch().rebuilt);
            g.Set(hero+handIndex, 1);
            r.Step(7, 3, 1, 0, 2, 0);
        }
        if (n == 50) {
            CHECK(!armed && g[step] == 3 && g[command] == 2);
            r.Step(7, 19, next, 0);
        }
        if (which != Case::BustGap) {
            if (n == 51) r.Step(7, 21, next, 0);
            if (n == 52) r.Step(7, 22, next, 0, 7, 7);
            if (n == 53) { CHECK(armed && r.Dispatch().rebuilt); r.Step(7, 19, next, 0); }
        }
        if (n == 54) r.Step(7, 36, next, 0);
        if (n == 55) r.Step(8, 11, next, 0, 3, 2);
        if (n == 56) {
            CHECK(armed && r.Dispatch().updated);
            r.Step(8, 13, next, 0, 12, 13);
            g.Set(shown+dealer+cardCount, count); g.Set(dealerPed+33, count);
        }
        if (n == 57) {
            const auto vm = r.Dispatch();
            CHECK(vm.ended && vm.posted == 4097 && vm.cards == count);
            g.Set(step, 14); g.Set(hud+201, 25);
        }
        if (n >= 58) CHECK(!armed && g[hud+201] == 25 && g[hero+handIndex] == 1);
        if (n >= 63) CHECK(!r.screen && !r.prompt && fades == 1);
        return n == 105;
    }

    bool Tick(Replay& r, int n, int fades, bool armed) const {
        r.press = false; r.pad = true;
        if (Bust()) return AfterBust(r, n, fades, armed);
        if (which == Case::Arrival) return Arrival(r, n, fades, armed);
        if (which == Case::Retry) return Retry(r, n, fades, armed);
        return Double(r, n, fades, armed);
    }

    int ExpectedFades() const { return which == Case::Retry ? 2 : 1; }

    void VerifyTrace(const std::filesystem::path& dir) const {
        std::ifstream file(dir / "TheBlackjackClub/logs/TheBlackjackClub.log");
        const std::string log(std::istreambuf_iterator<char>{file}, {});
        const auto saw = [&](std::string_view s) { return log.find(s) != std::string::npos; };
        CHECK(saw("fade_ms=1000") && saw("fade_in_ms=1000 complete=1"));
        if (Bust()) {
            CHECK(saw("skip start id=1 hand=0 phase=7 step=34 actor=1"));
            CHECK(saw("from=7.34 actor=1") && saw("to=7.3 "));
            CHECK(saw(which == Case::BustGap ? "from=7.36 actor=3" : "from=7.22 actor=2"));
            CHECK(saw(which == Case::BustGap ? "keyboard=1" : "keyboard=0"));
            CHECK(saw("cursor=1 hands=1 handoff=1") && saw("from=7.3 actor=1 dealer=2.0 vm=native"));
            CHECK(saw("reason=result node=result reached=1 phase=8 step=14"));
            CHECK(!saw("skip stalled") && !saw("skip followup") && !saw("skip start id=2"));
        } else if (which == Case::Arrival) {
            CHECK(saw("entry_mask=8") && saw("node=play reached=1") && !saw("skip stalled"));
        } else if (which == Case::Retry) {
            CHECK(saw("reason=wager_timeout") && saw("black_ms=1800") && saw("eventual=retry_available"));
            CHECK(saw("skip start id=2 hand=1 phase=3 step=8") && saw("node=play reached=1"));
        } else {
            CHECK(saw("skip offer phase=7 step=26 ") && saw("node=result reached=1"));
        }
    }
};
} // namespace bj::tests
