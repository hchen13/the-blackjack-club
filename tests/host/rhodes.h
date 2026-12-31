#pragma once
#include "skip_replay.h"
#include <filesystem>
#include <fstream>

namespace bj::tests {

// Match the observed hand in seat 2, with one later NPC in seat 4.
// Unlike a fixed timeline, each wait below needs the actual ASI scene
// receipt to advance. Missing entry and missing receipt are separate faults.
struct Rhodes {
    int leg{1}, holdFrames{}, cursor{}, failureFrames{};
    unsigned timeReads{}, scans{};
    static constexpr int warmup = 4096;

    bool Tick(Replay& r, int n, int fades, int fadeTick, unsigned timerReads, unsigned threadReads,
              void (*control)(bool), void (*wait)()) {
        CHECK(n < warmup + 450);
        auto g = r.g;
        const auto& code = r.image.memory;
        CHECK(code[0x2108] == 0xf5 && code[0x2109] == 0xaf && g[1478] == 0 && !g[omit]);
        r.press = false;
        if (n == 1) {
            r.Step(2, 5, -1, 3);
            g.Set(hud+253,1);
        }
        if (n == 2) { timeReads = timerReads; scans = threadReads; }
        if (n <= warmup) {
            CHECK(!r.prompt && !r.screen && fades == 0);
            if (n == warmup) {
                CHECK(timerReads == timeReads && threadReads == scans);
                g.Set(hud+253,0); g.Set(accepted,1);
                r.Step(3,6,-1,5,15,0);
                g.Set(stage+2,1);
                g.Set(stage+3,std::bit_cast<int>(1.f + n * 0.025f));
            }
            control(true);
            wait();
            return false;
        }
        // An extra script yield or unrelated context before control setup
        // cannot erase a pending tap, nor may it invoke a scene by itself.
        wait();
        control(false);
        CHECK(code[0x2108] == 0xf5);
        if (leg != 4) control(true);
        if (!r.screen) {
            CHECK(code[0x2108] == 0xf5);
            if (fades < leg) {
                if (leg == 3 && ++holdFrames <= 20) {
                    // A visible result is not sufficient until collection begins.
                    CHECK(!r.prompt);
                    if (holdFrames == 20) g.Set(subcommand,15);
                } else if (r.prompt) {
                    r.press = true;
                    if (leg == 3) g.Set(subcommand,18);
                }
            } else {
                CHECK(!r.prompt && fades == leg);
                cursor = 0;
                switch (leg) {
                case 1:
                    CHECK(g[stage] == 7 && g[step] == 19 && g[hud+269]);
                    g.Set(hud+269,0);
                    r.Step(7,34,3,0,9,18); ++leg;
                    break;
                case 2:
                    CHECK(g[stage] == 8 && g[step] == 14 && g[hud+201] == 25);
                    CHECK(g[signals] == 4097 && g[command] == 12 && g[subcommand] == 13);
                    ++leg;
                    break;
                case 3:
                    CHECK(g[stage] == 2 && g[step] == 5 && g[hud+253]);
                    g.Set(hud+253,0); g.Set(accepted,1);
                    r.Step(3,8,-1,5,6,7); ++leg;
                    break;
                case 4: case 5:
                    // Keep mashing Skip through a stalled deal. Only a real
                    // player input can re-enable an offer for a new leg.
                    if (++failureFrames <= 24) r.press = (failureFrames % 2 == 0);
                    else if (failureFrames == 25) {
                        r.Step(7,19,1,0);
                        g.Set(hud+269,1);
                    } else {
                        failureFrames = 0;
                        g.Set(hud+269,0);
                        r.Step(3,8,-1,5,6,7); ++leg;
                    }
                    break;
                case 6:
                    CHECK(g[stage] == 4 && g[hud+253]);
                    wait();
                    return true;
                default: CHECK(false);
                }
            }
        } else {
            CHECK(fades == leg && !r.prompt);
            r.press = true;
            if (n - fadeTick <= 40) CHECK(code[0x2108] == 0xf5);
            else if (leg == 4) CHECK(code[0x2108] == 0xf5);
            else if (leg == 5) CHECK(code[0x2108] == 0xbb); // no execution before WAIT
            else if (leg == 1) {
                switch (++cursor) {
                case 1:
                    CHECK(g.Real(stage+3) < 1.f + n * 0.025f - 0.5f);
                    CHECK(r.Dispatch().updated);
                    g.Set(stage+2,0); g.Set(accepted,0);
                    r.Step(3,8,-1,5,6,7); break;
                case 2: CHECK(r.Dispatch().rebuilt); r.Step(6,12,-1,9,11,22); break;
                case 3: CHECK(r.Dispatch().posted == 1); r.Step(7,17,1,15,3,2); break;
                case 4: CHECK(r.Dispatch().updated); r.Step(7,18,1,15); break;
                case 5: r.Step(7,19,1,0); break;
                case 6: CHECK(!g[hud+269]); g.Set(hud+269,1); break;
                default: CHECK(false);
                }
            } else if (leg == 2) {
                switch (++cursor) {
                case 1: CHECK(r.Dispatch().rebuilt); r.Step(8,11,3,0,3,2); break;
                case 2:
                    CHECK(r.Dispatch().updated); r.Step(8,13,3,0,12,13);
                    g.Set(shown+dealer+cardCount,3); g.Set(dealerPed+33,3);
                    break;
                case 3: {
                    const auto vm = r.Dispatch();
                    CHECK(vm.ended && vm.posted == 4097 && vm.cards == 3 && !vm.rebuilt);
                    g.Set(step,14); g.Set(hud+201,25);
                    break;
                }
                default: CHECK(false);
                }
            } else if (leg == 3) {
                switch (++cursor) {
                case 1: CHECK(r.Dispatch().rebuilt); r.Step(10,4,3,25); break;
                case 2: r.Step(2,5,-1,3); break;
                case 3: CHECK(!g[hud+253]); g.Set(hud+253,1); break;
                default: CHECK(false);
                }
            } else if (leg == 6) {
                if (++cursor == 1) {
                    CHECK(r.Dispatch().rebuilt); r.Step(4,19,-1,8);
                    g.Set(accepted,0);
                } else { CHECK(cursor == 2); g.Set(hud+253,1); }
            }
        }
        wait();
        return false;
    }

    static void Verify(const std::filesystem::path& dir) {
        std::ifstream input(dir / "TheBlackjackClub/logs/TheBlackjackClub.log");
        const std::string log(std::istreambuf_iterator<char>{input}, {});
        auto times = [&](std::string_view part) {
            unsigned count{};
            for (auto pos = log.find(part); pos != std::string::npos; pos = log.find(part, pos + 1)) ++count;
            return count;
        };
        CHECK(times("skip start id=") == 6 && times("skip stop id=") == 6);
        CHECK(times("reason=play node=play reached=1") == 1);
        CHECK(times("reason=result node=result reached=1") == 1);
        CHECK(times("reason=place_bet node=place_bet reached=1") == 1);
        CHECK(times("reason=insurance node=insurance reached=1") == 1);
        CHECK(times("reason=no_control node=waiting reached=0") == 1);
        CHECK(times("reason=no_receipt node=waiting reached=0") == 1);
        CHECK(times("eventual=play") == 2 && times("reason=timeout") == 0);
        CHECK(times("vm=applied") == 9 && times("vm=no_receipt") == 1);
        CHECK(times("arms=2 cuts=0 models=0 changed=0 missing=2") == 1);
        CHECK(times("phase=2 step=5 hand=1 request=0 node=place_bet") == 1);
    }
};
} // namespace bj::tests
