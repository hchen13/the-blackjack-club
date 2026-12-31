#pragma once
#include "skip_vm.h"

namespace bj::tests {

// Compressed order of the Rhodes log at 20:05:37, 20:14:54 and 20:12:53.
// Only the stock gameplay events are simulated. Input, timing and the
// one-shot dispatch buffers all come from the actual loaded ASI.
struct Replay {
    Cells g;
    const SkipImage& image;
    bool& press;
    bool& hold;
    bool& pad;
    bool& pause;
    bool& screen;
    bool& prompt;
    bool& cancel;

    void Step(int p, int s, int actor, int toast, int action = 1, int motion = 0) {
        g.Set(stage, p); g.Set(step, s); g.Set(shown, actor); g.Set(hud + 201, toast);
        g.Set(command, action); g.Set(subcommand, motion);
        g.Set(watched, action); g.Set(signals, 0); g.Set(consumed, 0);
        g.Set(dealerPed + 26, 1); g.Set(dealerPed + 29, action == 1 ? -1 : 123);
    }

    SkipVM Dispatch(bool ready = true) {
        CHECK(screen && !prompt);
        SkipVM vm{g, ready};
        CHECK(vm.Run(image) == (ready ? 3 : 2));
        CHECK(g[DispatchSlot()] == image.phases[g[stage]] && g[omit] == 0);
        return vm;
    }

    int DispatchSlot() const { return layout::Dispatch(g[stage]); }

    // Return true when complete. The mock clock advances 50 ms per frame.
    bool Advance(int n) {
        press = false;
        switch (n) {
        case 1:
            Step(2, 5, -1, 3, 5);
            g.Set(accepted, 1);
            g.Set(PedSlot(0)+6, 8);
            g.Set(timers+1, 1); g.Set(timers+2, std::bit_cast<int>(5.f));
            break;
        case 2: CHECK(prompt && !screen); press = true; break;
        case 3:
            CHECK(screen && !prompt && g[DispatchSlot()] == image.phases[2]);
            CHECK(g.Real(timers+2) == 5.f); // no changes while fading out
            break;
        case 4: {
            CHECK(g.Real(timers+2) < 1.3f);
            auto vm = Dispatch();
            CHECK(vm.updated && vm.resets == 1);
            g.Set(PedSlot(0)+6, 1);
            g.Set(timers+1, 0); g.Set(accepted, 0);
            Step(3, 6, -1, 0);
            g.Set(stage+2, 1); g.Set(stage+3, std::bit_cast<int>(1.2f));
            break;
        }
        case 5:
            CHECK(screen && g.Real(stage+3) < 1.f);
            g.Set(stage+2, 0);
            Step(3, 8, -1, 0, 6, 7);
            g.Set(shown + dealer + cardCount, 1);
            break;
        case 6: CHECK(!Dispatch(false).rebuilt); break;
        case 7:
            CHECK(Dispatch().rebuilt);
            Step(6, 12, -1, 9, 11, 22);
            break;
        case 8:
            CHECK(Dispatch().posted == 1);
            Step(7, 17, 0, 15, 3, 2);
            break;
        case 9: CHECK(Dispatch().updated); Step(7, 19, 0, 15); break;
        case 10: CHECK(screen && !prompt); Step(7, 21, 0, 15); break;
        case 11: CHECK(screen); Step(7, 22, 0, 15, 7, 7); break;
        case 12: CHECK(Dispatch().rebuilt); Step(7, 19, 0, 15); break;
        case 13: CHECK(screen); Step(7, 22, 0, 15, 7, 7); break;
        case 14: CHECK(Dispatch().rebuilt); Step(7, 37, 0, 15); break;
        case 15: CHECK(screen); Step(7, 16, 1, 15); break;
        case 16: CHECK(screen); Step(7, 17, 1, 15, 3, 2); break;
        case 17: CHECK(Dispatch().updated); Step(7, 18, 1, 15); break;
        case 18:
            CHECK(screen && !prompt);
            Step(7, 19, 1, 0); g.Set(hud+269, 1); g.Set(hud+274, 13);
            break;
        case 19:
            CHECK(!screen && !prompt && g[DispatchSlot()] == image.phases[7]);
            press = hold = true; pad = true; break;
        case 20:
            CHECK(!screen && !prompt);
            g.Set(hud+269, 0); g.Set(hud+274, 0);
            g.Set(shown + Seat(1) + handCount, 2); g.Set(shown + Seat(1) + handIndex, 0);
            Step(7, 36, 1, 0); break;
        case 21:
            CHECK(!screen && !prompt);
            g.Set(shown + Seat(1) + handIndex, 1);
            Step(7, 17, 2, 0, 3, 2); break;
        case 22: CHECK(!screen && !prompt); hold = false; break;
        case 23: CHECK(!screen && prompt); press = true; break;
        case 24:
            CHECK(screen && !prompt);
            Step(7, 17, 2, 0, 3, 2); break;
        case 25: CHECK(Dispatch().updated); Step(7, 21, 2, 0); break;
        case 26: CHECK(screen); Step(7, 22, 2, 0, 7, 7); break;
        case 27: CHECK(Dispatch().rebuilt); Step(7, 36, 2, 0); break;
        case 28: CHECK(screen); Step(8, 11, 1, 0); break;
        case 29:
            CHECK(screen); Step(8, 22, 1, 24, 12, 14);
            g.Set(shown+dealer+cardCount, 4); g.Set(dealerPed+33, 4);
            break;
        case 30: {
            const auto vm = Dispatch();
            CHECK(vm.posted == 4097 && vm.cards == 4 && !vm.updated);
            Step(8, 14, 1, 25, 12, 18);
            hold = true;
            break;
        }
        case 31: CHECK(!screen && !prompt); break;
        case 32: case 33: case 34: case 35: case 36: case 37: case 38:
            CHECK(!screen && !prompt); break;
        case 39: CHECK(!screen && !prompt); press = true; break;
        case 40: CHECK(!screen && !prompt); hold = false; break;
        case 41: CHECK(!screen && prompt); press = true; break;
        case 42: CHECK(screen && !prompt); break;
        case 43: CHECK(Dispatch().rebuilt); Step(10, 4, -1, 25); break;
        case 44: CHECK(screen); Step(2, 5, -1, 3); g.Set(hud+253, 1); break;
        case 45: CHECK(!screen && g[DispatchSlot()] == image.phases[2]); break;
        case 46:
            CHECK(!screen && !prompt);
            Step(4, 19, -1, 8); break;
        case 47:
            CHECK(!screen && !prompt);
            g.Set(hud+253, 0); g.Set(accepted, 1); break;
        case 48: CHECK(prompt); press = true; break;
        case 49: CHECK(screen); g.Set(accepted, 0); Step(5, 11, -1, 9); break;
        case 50:
            CHECK(screen); Step(5, 12, -1, 9, 10, 10);
            g.Set(shown+dealer+cardCount, 2); break;
        case 51:
            CHECK(Dispatch().posted == 1);
            g.Set(hud+201, 10); g.Set(consumed, 1);
            break;
        case 52: CHECK(!screen && !prompt); g.Set(subcommand, 32); break;
        case 60: CHECK(!screen && prompt); press = true; break;
        case 61: CHECK(screen); break;
        case 62:
            CHECK(Dispatch().rebuilt); Step(2, 5, -1, 3);
            g.Set(hud+253, 1); break;
        case 63: CHECK(!screen && g[DispatchSlot()] == image.phases[2]); break;
        case 64:
            CHECK(!screen && !prompt);
            Step(7, 21, 0, 15); g.Set(hud+253, 0); break;
        case 65: CHECK(prompt && !screen); press = true; break;
        case 66: CHECK(screen); break;
        case 81: case 84: case 89:
            CHECK(!screen && !prompt); press = true; break;
        case 95: CHECK(!screen && !prompt); Step(7,19,1,0); g.Set(hud+269,1); break;
        case 96: CHECK(!screen && !prompt); Step(7,21,0,15); g.Set(hud+269,0); break;
        case 97: CHECK(!screen && prompt); press = true; break;
        case 98: CHECK(screen); Step(7, 22, 0, 15, 7, 7); break;
        case 99:
            CHECK(screen && g[DispatchSlot()] == image.phases[7]);
            CHECK(Dispatch().updated); pause = true;
            break;
        case 100:
            CHECK(!screen && !prompt && g[DispatchSlot()] == image.phases[7] && !g[omit]);
            pause = false;
            // Leave collection untouched. Even with the prompt visible, the
            // real game owns every frame of the original payout.
            Step(8, 14, 1, 26, 12, 19);
            break;
        case 110:
            CHECK(!screen && prompt && g[DispatchSlot()] == image.phases[8]);
            CHECK(g[command] == 12 && g[subcommand] == 19 && g[dealerPed+29] == 123);
            press = true;
            break;
        case 111: CHECK(screen); cancel = true; break;
        case 112:
            CHECK(!screen && !prompt && g[command] == 12);
            cancel = false;
            Step(3, 8, -1, 5, 6, 7);
            break;
        case 113: CHECK(prompt); press = true; break;
        case 114:
            // Insurance becomes actionable while the fade is still in flight.
            CHECK(screen); Step(4,19,-1,8); g.Set(hud+253, 1); break;
        case 115:
            CHECK(!screen && !prompt && g[DispatchSlot()] == image.phases[4]);
            // A conflicting callback blocks the prompt and all changes.
            g.Set(hud+253, 0); Step(3, 8, -1, 5, 6, 7);
            g.Set(DispatchSlot(), 7777); press = true; break;
        case 117:
            CHECK(!screen && !prompt && g[DispatchSlot()] == 7777);
            g.Set(DispatchSlot(), image.phases[3]); break;
        case 118: CHECK(!screen && prompt); break;
        case 121: CHECK(!screen && prompt && g[command] == 6); return true;
        default: break;
        }
        return false;
    }
};

} // namespace bj::tests
