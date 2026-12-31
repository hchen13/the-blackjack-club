#pragma once
#include "skip_replay.h"
#include <filesystem>
#include <fstream>

namespace bj::tests {

// Field order from requests 47/48 and 76. Advance at 25 ms/frame. Camera
// status is simulated in the host, the input, routing and edits run in the ASI.
struct Handover {
    static bool Stand(Replay& r, int n, int fades, bool armed) {
        const auto g = r.g;
        const int actor = PedSlot(0), guest = PedSlot(3);
        r.press = false;
        r.pad = true;
        if (n == 1) {
            r.Step(7, 19, 0, 20);
            g.Set(hud+269, 1);
            g.Set(shown+Seat(0)+handCount, 1); g.Set(shown+Seat(0)+handIndex, 0);
            g.Set(shown+Seat(0)+hands+cardCount, 2); g.Set(shown+Seat(0)+hands+total, 12);
            g.Set(PedSlot(2), 444); g.Set(shown+Seat(2), 2);
            for (int i : {1, 2}) g.Set(shown+Seat(i)+handCount, 1);
            g.Set(shown+Seat(3), 3); g.Set(guest, 333); g.Set(guest+6, 3);
            g.Set(SeatTransition(3), 1); g.Set(SeatTransition(3)+1, 4);
        }
        CHECK(g[guest+6] == 3 && g[SeatTransition(3)] == 1 && g[SeatTransition(3)+1] == 4);
        if (n <= 21) CHECK(!fades && !r.screen && !r.prompt && !armed);
        if (n == 2) { g.Set(hud+269, 0); r.Step(7, 35, 0, 20); }
        if (n == 3) { r.Step(7, 36, 0, 20); g.Set(actor+6, 13); }
        if (n == 21) g.Set(step, 3); // 450 ms after the gesture began
        if (n == 23) r.Step(7, 17, 1, 0, 3, 2);
        if (n == 24) g.Set(actor+7, 1);
        if (n == 30) { g.Set(actor+6, 1); g.Set(actor+7, 0); }
        if (n == 22) { CHECK(r.prompt && !r.screen && g[shown] == 0 && g[actor+6] == 13); r.press = r.hold = true; }
        if (n >= 23 && n <= 66) CHECK(fades == 1 && r.screen && !r.prompt);
        if (n == 23) r.hold = false;
        if (n == 63) {
            CHECK(armed && r.Dispatch().updated);
            r.Step(7, 22, 2, 0, 7, 7);
        }
        if (n == 64) {
            CHECK(armed && r.Dispatch().rebuilt);
            r.Step(8, 11, 2, 0, 3, 2);
        }
        if (n == 65) {
            CHECK(armed && r.Dispatch().updated);
            r.Step(8, 13, 2, 0, 12, 13);
            g.Set(shown+dealer+cardCount, 3); g.Set(dealerPed+33, 3);
        }
        if (n == 66) {
            const auto vm = r.Dispatch();
            CHECK(vm.ended && vm.cards == 3 && vm.posted == 4097 && !vm.rebuilt);
            g.Set(step, 14); g.Set(hud+201, 27);
        }
        if (n >= 67 && n <= 71) CHECK(r.screen && !r.prompt && !armed && g[hud+201] == 27);
        if (n >= 72 && n < 126) CHECK(!r.screen && !r.prompt && !armed && g[hud+201] == 27);
        if (n == 99) g.Set(subcommand, 18); // payout starts during the fade-in
        if (n == 126) { CHECK(r.prompt && !r.screen && fades == 1); r.press = true; }
        if (n >= 127 && n <= 174) CHECK(fades == 2 && r.screen && !r.prompt);
        if (n == 167) {
            CHECK(armed && r.Dispatch().rebuilt);
            r.Step(10, 4, 2, 27);
        }
        if (n == 168) r.Step(2, 5, -1, 3);
        if (n == 169) g.Set(hud+253, 1);
        if (n >= 170 && n <= 174) CHECK(!armed && g[hud+253]);
        if (n > 174) CHECK(!r.screen && !r.prompt && !armed && g[hud+253]);
        return n == 216;
    }

    static bool Opening(Replay& r, int n, int fades, bool armed, bool& speaking) {
        const auto g = r.g;
        r.press = false;
        if (n == 1) {
            r.Step(2, 5, -1, 3, 5);
            g.Set(accepted, 1); g.Set(PedSlot(1)+6, 8);
            g.Set(inbox, messageType); g.Set(pending+1, 4);
            speaking = true;
        }
        if (n == 2) { CHECK(r.prompt && !r.screen); r.press = true; }
        if (n >= 3 && n <= 42) CHECK(speaking && !armed);
        if (n >= 3 && n <= 93) CHECK(fades == 1 && r.screen && !r.prompt);
        if (n == 43) {
            CHECK(!speaking && armed && r.Dispatch().updated);
            g.Set(PedSlot(1)+6, 1);
            r.Step(2, 5, -1, 3);
        }
        // Leave the native message pending beyond both observed delays and
        // the former 550 ms guard, including 925 ms fully dark with no change.
        if (n >= 44 && n <= 80) CHECK(!armed && g[pending+1] == 4 && g[accepted] == 1);
        if (n == 80) {
            g.Set(pending+1, 0); g.Set(pending+12, 1); g.Set(accepted, 0);
            r.Step(3, 6, -1, 0, 15);
        }
        if (n == 81) { CHECK(r.Dispatch().updated); r.Step(3, 8, -1, 0, 6, 7); }
        if (n == 82) {
            CHECK(r.Dispatch().rebuilt);
            g.Set(PedSlot(0), 444); g.Set(shown+Seat(0), 0); g.Set(shown+Seat(0)+handCount, 1);
            r.Step(7, 17, 0, 15, 3, 2);
        }
        if (n == 83) {
            // Request 97 stopped when seat 3 appeared while seat 1 acted.
            CHECK(r.Dispatch().updated); r.Step(7, 18, 0, 15);
            g.Set(SeatTransition(2), 1); g.Set(SeatTransition(2)+1, 4);
            g.Set(shown+Seat(2), 2); g.Set(PedSlot(2), 333); g.Set(PedSlot(2)+6, 3);
        }
        if (n == 84) r.Step(7, 22, 0, 15, 7, 7);
        if (n == 85) { CHECK(r.Dispatch().rebuilt); r.Step(7, 17, 1, 0, 3, 2); }
        if (n == 86) { CHECK(r.Dispatch().updated); r.Step(7, 18, 1, 0); }
        if (n == 87) r.Step(7, 19, 1, 0);
        if (n == 88) { CHECK(!armed); g.Set(hud+269, 1); }
        if (n >= 89 && n <= 93) CHECK(!armed && g[hud+269]);
        if (n > 93 && n < 136) CHECK(!r.screen && !r.prompt && !armed && g[hud+269]);
        if (n >= 83) CHECK(g[PedSlot(2)+6] == 3 && g[SeatTransition(2)] == 1);
        // An insurance decision arrives naturally before full black. The
        // camera must return without issuing even one scene operation.
        if (n == 136) { g.Set(hud+269, 0); r.Step(3, 8, -1, 0, 6, 7); }
        if (n == 137) { CHECK(r.prompt); r.press = true; }
        if (n >= 138 && n <= 149) CHECK(fades == 2 && r.screen && !r.prompt && !armed);
        if (n == 149) { r.Step(4, 19, -1, 8); g.Set(hud+253, 1); }
        if (n > 149) CHECK(!r.screen && !r.prompt && !armed && g[hud+253]);
        return n == 191;
    }

    // Request 135: Q,5 in seat 2. The bet gate opened 1,929 ms after the
    // press. Use 77 x 25 ms and a stationary board without a speech gate.
    // Also exercise a later wager while a guest finishes a native exit.
    static bool FullTable(Replay& r, int n, int fades, bool armed) {
        const auto g = r.g;
        r.press = false;
        r.pad = true;
        if (n == 1) {
            for (int i : {0, 2}) {
                g.Set(PedSlot(i), 440+i); g.Set(shown+Seat(i), i);
            }
            r.Step(2, 5, -1, 3, 5);
            g.Set(accepted, 1); g.Set(inbox, messageType);
            for (int i = 0; i < 4; ++i) {
                CHECK(g[shown+Seat(i)] == i && g[PedSlot(i)] && !g[SeatTransition(i)]);
                g.Set(PedSlot(i)+6, 8);
            }
        }
        if (n == 2) { CHECK(r.prompt && !r.screen); r.press = true; }
        if (n >= 3 && n <= 99) CHECK(fades == 1 && r.screen && !r.prompt);
        if (n == 43) {
            CHECK(armed && r.Dispatch().resets == 15);
            for (int i = 0; i < 4; ++i) g.Set(PedSlot(i)+6, 1);
            r.Step(2, 5, -1, 3);
        }
        if (n >= 44 && n <= 79) CHECK(!armed && g[accepted] && g[stage] == 2);
        if (n == 79) {
            g.Set(pending+12, 1); g.Set(accepted, 0);
            r.Step(3, 6, -1, 0, 15);
        }
        if (n == 80) { CHECK(r.Dispatch().updated); r.Step(3, 8, -1, 0, 6, 7); }
        if (n == 81) { CHECK(r.Dispatch().rebuilt); r.Step(7, 19, 0, 0); }
        if (n == 82 || n == 86) g.Set(step, 20);
        if (n == 83 || n == 87) g.Set(step, 21);
        if (n == 84 || n == 88) r.Step(7, 22, 0, 0, 7, 7);
        if (n == 85 || n == 89) { CHECK(r.Dispatch().rebuilt); r.Step(7, 19, 0, 0); }
        if (n == 90) g.Set(step, 36);
        if (n == 91) r.Step(7, 17, 1, 0, 3, 2);
        if (n == 92) { CHECK(r.Dispatch().updated); r.Step(7, 18, 1, 0); }
        if (n == 93) g.Set(step, 19);
        if (n == 94) { CHECK(!armed); g.Set(hud+269, 1); }
        if (n >= 100 && n <= 140) CHECK(!r.screen && !armed && !r.prompt && g[hud+269]);
        if (n == 140) {
            g.Set(hud+269, 0); g.Set(accepted, 1);
            r.Step(2, 5, -1, 3, 5);
            g.Set(SeatTransition(3), 2); g.Set(SeatTransition(3)+1, 9);
            g.Set(shown+Seat(3), -1); g.Set(PedSlot(3), 333); g.Set(PedSlot(3)+6, 17);
        }
        if (n == 141) { CHECK(r.prompt && !r.screen); r.press = true; }
        if (n >= 142 && n <= 189) CHECK(fades == 2 && r.screen && !r.prompt);
        if (n == 182) {
            const auto cut = r.Dispatch();
            CHECK(cut.updated && !(cut.resets & 8));
            r.Step(3, 8, -1, 0, 6, 7); g.Set(accepted, 0);
            g.Set(SeatTransition(3), 0); // actor 17 can outlive the seat record
        }
        if (n == 183) { CHECK(r.Dispatch().rebuilt); r.Step(5, 12, -1, 9, 10, 10); g.Set(shown+dealer+cardCount, 2); }
        if (n == 184) { CHECK(r.Dispatch().posted == 1); g.Set(hud+201, 12); g.Set(consumed, 1); }
        if (n >= 185) CHECK(!armed && g[PedSlot(3)+6] == 17 && !r.prompt);
        if (n > 189) CHECK(!r.screen && g[hud+201] == 12);
        return n == 230;
    }

    static void Verify(const std::filesystem::path& dir, bool stand, bool full) {
        std::ifstream input(dir / "TheBlackjackClub/logs/TheBlackjackClub.log");
        const std::string log(std::istreambuf_iterator<char>{input}, {});
        const auto times = [&](std::string_view s) {
            unsigned count{};
            for (auto pos = log.find(s); pos != std::string::npos; pos = log.find(s, pos + 1)) ++count;
            return count;
        };
        CHECK(times("skip start id=") == 2 && times("skip stop id=") == 2);
        CHECK(times("reached=1") == 2 && times("skip blocked") == 0 && times("skip stalled") == 0);
        CHECK(times("fade_ms=1000") == (stand || full ? 2u : 1u));
        CHECK(times("fade_in_ms=1000 complete=1") == 2);
        CHECK(times("settle_ticks=5 settle_ms=125") == (stand || full ? 2u : 1u));
        if (full) {
            CHECK(times("reason=play node=play") == 1 && times("reason=result node=result") == 1);
            CHECK(times("pending_mask=0 flags=0 speech_mask=0") == 1);
            CHECK(times("protected=8 blocking=0 change3=2.9/17") >= 2);
        } else if (stand) {
            CHECK(times("skip offer phase=7 step=3 ") >= 1);
            CHECK(times("skip start id=1 hand=0 phase=7 step=3 ") == 1);
            CHECK(times("skip defer reason=stand") == 1 && times("protected=8 blocking=0") >= 3);
            CHECK(times("reason=result node=result") == 1 && times("reason=place_bet node=place_bet") == 1);
        } else {
            CHECK(times("reason=play node=play") == 1 && times("reason=insurance node=insurance") == 1);
            CHECK(times("pending_mask=1 flags=0 speech_mask=2") == 1);
            CHECK(times("black_ms=0 controls=0") == 1);
        }
    }
};

} // namespace bj::tests
