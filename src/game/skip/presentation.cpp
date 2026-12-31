#include "presentation.h"

namespace bj::skip {
using namespace layout;
namespace {
// 1491.50 scene update (scene, check injuries). Always return to func_260.
// Use the script's original objects, streaming checks, event publishers and poses.
// No reference to the future engine board is passed to any presentation function.
class Builder {
public:
    void Emit(unsigned byte) {
        if (out.size >= out.bytes.size()) { out.valid = false; return; }
        out.bytes[out.size++] = static_cast<std::uint8_t>(byte);
    }
    void Word(int value) { Emit(value); Emit(value >> 8); }
    void Number(int value) {
        constexpr std::uint8_t small[]{0x2f,0x09,0x11,0x1d,0x42,0x62,0x4d,0x0d};
        if (value >= 0 && value < 8) { Emit(small[value]); return; }
        if (value >= 0 && value <= 255) { Emit(0x6d); Emit(value); return; }
        Emit(0x21); Word(value); Emit(value >> 16);
    }
    void Arg(int index) { Emit(0x66); Emit(index); }
    void Scene() { Arg(0); }
    void Root() { Emit(0x89); Emit(base); }
    void Mark(Receipt r) {
        Number(static_cast<int>(r)); Emit(0x5f); Word(receiptSlot);
    }
    void Call(int fn) { Emit(0x39); Word(fn); Emit(fn >> 16); }
    void Store(int arg, int field, int n) {
        Number(n); Arg(arg);
        if (field < 256) { Emit(0x6c); Emit(field); }
        else { Emit(0x8c); Word(field); }
    }
    void Await() {
        if (waits >= branches.size()) { out.valid = false; return; }
        Emit(0x8b); branches[waits++] = out.size; Word(0);
    }
    void Finish() {
        if (!out.valid) return;
        Mark(Receipt::Applied);
        for (unsigned i = 0; i < waits; ++i) {
            const unsigned displacement = out.size - (branches[i] + 2);
            out.bytes[branches[i]] = static_cast<std::uint8_t>(displacement);
            out.bytes[branches[i] + 1] = static_cast<std::uint8_t>(displacement >> 8);
        }
        // All guard failures and all successes preserve the original two
        // arguments, run the normal scene update once and return no values.
        Scene(); Arg(1); Call(updateScene);
        Emit(0x50); Emit(2); Emit(0);
    }
    void Post(int id) { Scene(); Number(id); Call(signal); }
    void Rebuild() {
        Scene(); Number(1); Call(removeProps);
        Root(); Emit(0x6a); Emit(0x80); Emit(shown - base); Call(placeProps);
    }
    // The dealer already owns the final cards. Draw those models face up, then
    // hand off to exactly the same payout branch as an ordinary completed reveal.
    void Reveal(const Cut& c) {
        Scene(); Call(endScenes);
        // The result snapshot can already have zeroed wagers. Rebuilding from
        // it would erase the seated hands before the player can see the result.
        // Local 4 follows the two parameters and two VM linkage cells.
        Number(0); Emit(0x67); Emit(4);
        const int loop = static_cast<int>(out.size);
        Scene(); Arg(4); Number(0); Number(0); Number(1); Call(dealerCard); Emit(0x41);
        Arg(4); Number(1); Emit(0x43); Emit(0x67); Emit(4);
        Arg(4); Number(c.reveal); Emit(0x0b); Emit(0x8b);
        Word(loop - static_cast<int>(out.size) - 2);
        Scene(); Number(1); Call(cardLayout);
        if (c.dealerAction == 12) Store(0, 1239 + 53, c.reveal);
        Scene(); Number(c.dealerAction == 12 ? 13 : 11); Call(setMotion);
        Post(0);
        if (c.dealerAction == 12) Post(12);
    }
    Code out{};
private:
    std::array<unsigned, 4> branches{};
    unsigned waits{};
};
} // namespace

Code Assemble(Cut cut) {
    if (cut.phase < 2 || cut.phase > 10 || cut.reveal < 0 || cut.reveal > 11 ||
        (cut.reveal && (cut.reveal < 2 ||
            !((cut.phase == 5 && cut.dealerAction == 10 && cut.reveal == 2) ||
              (cut.phase == 8 && cut.dealerAction == 12)))) ||
        cut.direction < -1 || cut.direction > 4 || cut.seatMask < 0 || cut.seatMask > 15 ||
        cut.dealerAction < 0 || cut.dealerAction > 15) return {{}, 0, false};
    Builder b;
    b.Emit(0x22); b.Emit(2); b.Word(cut.reveal ? 5 : 4); b.Emit(0);
    // A receipt comes from the scene code itself, including a deferred model
    // check. Releasing a callback or seeing a new phase never counts as a cut.
    b.Mark(Receipt::Changed);
    if (cut.dealerAction) {
        b.Scene(); b.Number(cut.dealerAction); b.Call(isCommand); b.Await();
    }
    if (cut.reveal) {
        b.Scene(); b.Number(cut.dealerAction == 12 ? 12 : 0); b.Call(hasCue);
        b.Emit(0x05); b.Await();
    }
    if (cut.reveal || cut.rebuild || (cut.dealerAction >= 6 && cut.dealerAction <= 8)) {
        b.Mark(Receipt::Loading);
        b.Root(); b.Scene(); b.Call(allModels); b.Await();
    }
    if (cut.reveal) {
        b.Reveal(cut);
    } else {
        if (cut.dealerAction) {
            for (int i = 0; i < 3; ++i) if (cut.cues & (1 << i)) b.Post(i);
            // Scope the native omit-animation branch to one dealer update.
            // It is already clear when the game dispatches its next action.
            b.Store(0, 39, 1);
            b.Scene(); b.Number(0); b.Call(updateDealer);
            b.Store(0, 39, 0);
            if (cut.direction >= 0) {
                b.Scene(); b.Number(cut.direction); b.Number(0); b.Call(dealerIdle);
            }
        }
        for (int i = 0; i < kSeats; ++i) {
            if (!(cut.seatMask & (1 << i))) continue;
            b.Scene(); b.Number(i); b.Number(0); b.Call(seatIdle);
        }
        if (cut.rebuild) b.Rebuild();
        // On an all-bust hand the dealer still has a single visible upcard
        // in the snapshot. The stock join routine would put it back down.
        if (cut.dealerAction == 13) { b.Scene(); b.Call(clearDealerCards); }
    }
    b.Finish();
    return b.out;
}

bool Stable(Cells g, const Frame& f) {
    return !f.blockingSeats && !g[base + 1475] && !g[base + 1533] && !g[omit] &&
        g[command] >= 1 && g[command] <= 15 && g[dealerPed + 2] >= 0 &&
        g[dealerPed + 2] <= 4 && !g[dealerPed + 1];
}

// Select only motions which cannot consume or manufacture a player decision.
Cut Presentation(Cells g, const Frame& f, Leg leg) {
    Cut cut{};
    if (!f.Continues(leg) || !Stable(g, f)) return cut;
    // Let the script consume its pending hand/actor message itself.
    if (f.ClosingPlayerHand() || (f.phase == 2 && !f.confirmed) || (f.phase == 4 && !f.confirmed) ||
        (f.phase == 7 && f.actor == f.player && f.step == 19)) return cut;
    cut.phase = f.phase;
    const int action = g[command], motion = g[subcommand];
    const bool dealerPlay = f.phase == 8 && (f.step == 13 || f.step == 22) && action == 12;
    const bool blackjack = f.phase == 5 && f.step == 12 && action == 10 && !f.Result();
    if (dealerPlay || blackjack) {
        const int cards = g[shown + dealer + cardCount];
        const int last = dealerPlay ? 12 : 0;
        if (g[watched] != action || !g[dealerPed + 26] || (g[signals] & (1 << last)) ||
            cards < 2 || cards > 11 || (dealerPlay && (cards != g[dealerPed + 33] ||
            motion < 12 || motion > 14)) || (blackjack && (cards != 2 || (motion != 10 && motion != 11))))
            return {};
        cut.dealerAction = action;
        cut.reveal = cards;
        return cut;
    }

    // Keep the native outcome cue ahead of all payout/collection omissions.
    const bool collecting = action == 12 || action == 10 || action == 13;
    if (collecting && leg != Leg::ToBet) {
        // Old cleanup sometimes outlives the next bet prompt. A completed
        // command can be retired only after the new wager was confirmed.
        if (f.phase != 2 || !f.confirmed || !g[dealerPed + 18]) return {};
    }
    if (action >= 2) {
        cut.dealerAction = action;
        const bool props = action >= 6 && action <= 13;
        if (props || action == 3 || action == 5 || action >= 14 || g[dealerPed + 29] > 0)
            cut.direction = g[dealerPed + 2];
        if (action == 11 && f.phase == 6 && f.step == 12 && g[watched] == 11) {
            if (motion >= 20 && motion <= 22) cut.cues |= 1;
            if (g[dealerPed + 31]) cut.cues |= 6;
        }
        // At collection the board already holds settled stacks. Dispose of
        // this hand's physical cards before a rebuy, replacement or next bet.
        cut.rebuild = props;
    }
    for (int i = 0; i < kSeats; ++i) {
        const int p = PedSlot(i);
        if (f.Protected(i) || g[p] <= 0 || g[p + 1] != 1 || g[p + 6] < 4 || g[p + 6] > 15 ||
            g[shown + Seat(i)] != i) continue;
        cut.seatMask |= 1 << i;
        if ((f.phase == 2 && g[p + 6] == 8) || (f.phase == 4 && g[p + 6] == 9))
            cut.rebuild = true;
    }
    if (!cut.dealerAction && !cut.seatMask) return {};
    return cut;
}

} // namespace bj::skip
