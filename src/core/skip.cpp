#include "skip.h"

#include <cmath>

namespace bj {
using namespace layout;
namespace {

// func_230 closes a hand at 4 -> 3 before selecting the next actor. The
// Stand motion (13) may still be returning to idle several seconds later.
// The double card must have met the same landing cue as case 26.
bool LastActionFinished(Cells game, const Frame& f, Cells row) {
    if (f.phase != 7 || f.actor != f.player || f.choice || row[0] != f.player) return false;
    const int n = row[handCount], index = row[handIndex];
    if (n != 1 && n != 2) return false;
    // The engine increments the cursor after a bust. At 7.3 the displayed
    // actor can still be the player with the cursor one past the last hand.
    if (f.ClosingPlayerHand()) return index == n - 1 || index == n;
    if (index != n - 1) return false;
    const auto cards = row.At(Hand(n - 1));
    if (f.step >= 32 && f.step <= 34) return cards[total] > 21; // visible bust
    if (game[doubled] != 1 || cards[cardCount] != 3) return false;
    if (f.step == 26)
        return game[command] == 7 && ((game[dealerPed + 17] & 1) || game[dealerPed + 18]);
    return f.step == 18 || f.step == 19;
}

// A seated newcomer can still be waiting for the move network. Only the
// native scenario handoff in func_434 case 4 has an interruptible timer.
// The script must already have committed that actor (913, 234) and asked
// to move on (480, 739). Never retire a walk, an exit or another hand.
bool SettlingAtBet(Cells game, const Frame& f, int i) {
    if (!f.AwaitingBets() || i == f.player || game[SeatTransition(i)] != 0) return false;
    const auto row = game.At(shown + Seat(i));
    const auto ped = game.At(PedSlot(i));
    return row[0] == i && !row[handCount] && !row[betCount] &&
        ped[0] > 0 && ped[1] == 1 && ped[6] == 3 && ped[7] == 4 &&
        (ped[36] & 1) && !ped[37] && ped[38] == 1;
}
} // namespace

// Observe the displayed board. The internal engine can already be several actions ahead.
Frame Frame::Read(Cells game) {
    Frame f;
    f.player = game[layout::player];
    if (!ValidSeat(f.player) || f.player != game[human]) return f;
    f.phase = game[stage];
    f.step = game[layout::step];
    f.actor = game[shown];
    f.toast = game[hud + 201];
    f.confirmed = game[accepted] == 1;
    // f_269.f_5 is the game's actual split prompt slot. Even a transition with
    // a lingering split prompt belongs to the game, never to our Skip action.
    f.rebuyPrompt = game[hud + 239] != 0;
    f.betPrompt = game[hud + 253] != 0;
    f.playPrompt = game[hud + 269] || game[hud + 274] > 0;
    f.choice = f.rebuyPrompt || f.betPrompt || f.playPrompt;
    const auto row = game.At(shown + Seat(f.player));
    f.handoff = LastActionFinished(game, f, row);
    f.natural = row[handCount] == 1 && row[hands + cardCount] == 2 && row[hands + total] == 21;
    // func_106 advances seat maintenance separately from the hand. A new guest
    // can already have a portrait and a stack while waiting for the next bet.
    for (int i = 0; i < kSeats; ++i) {
        const auto seat = game.At(shown + Seat(i));
        const auto ped = game.At(PedSlot(i));
        const int kind = game[SeatTransition(i)];
        const int motion = ped[0] ? ped[6] : 0;
        const bool occupied = seat[0] == i;
        const bool playing = occupied && (seat[handCount] > 0 || seat[betCount] > 0);
        const bool invalid = kind < 0 || kind > 2 || (ped[0] && (motion < 1 || motion > 18));
        if (invalid || kind || motion == 3 || motion >= 17) {
            f.protectedSeats |= 1u << i;
            if (invalid || playing || i == f.player || (f.phase == 7 && f.actor == i))
                f.blockingSeats |= 1u << i;
        }
        if (f.natural && f.phase == 6 && i != f.player && occupied && seat[handCount] > 0 &&
            !(seat[handCount] == 1 && seat[hands + cardCount] == 2 && seat[hands + total] == 21))
            f.comparisonPending = true;
    }
    // Dealer blackjack announces the result and pays out inside the SAME switch case.
    f.paid = f.phase == 5 && f.step == 12 && game[watched] == 10 && (game[consumed] & 1);
    return f;
}

const char* Label(Node node) {
    switch (node) {
    case Node::Bet: return "place_bet";
    case Node::Insurance: return "insurance";
    case Node::Play: return "play";
    case Node::Rebuy: return "rebuy";
    case Node::Result: return "result";
    case Node::OtherInput: return "input";
    default: return "waiting";
    }
}

// A step number can predate its controls. Only the visible HUD owns an input.
Node Frame::Destination(Leg leg) const {
    if (rebuyPrompt) return Node::Rebuy;
    if (betPrompt && phase == 2) return Node::Bet;
    if (betPrompt && phase == 4) return Node::Insurance;
    if (playPrompt && phase == 7 && actor == player) return Node::Play;
    if (choice) return Node::OtherInput;
    if (leg == Leg::ToDecision && Result()) return Node::Result;
    return Node::Waiting;
}

bool Frame::PayoutStarted(Cells g) const {
    if (phase == 8 && g[command] == 12 && (step == 9 || step == 14))
        return step == 14 && (g[subcommand] == 1 || g[subcommand] >= 15);
    if (phase == 5 && g[command] == 10 && step == 12)
        return g[subcommand] == 1 || g[subcommand] >= 32;
    return true;
}

bool Frame::Result() const {
    switch (phase) {
    case 5: return paid || (toast >= 10 && toast <= 13) || step == 4;
    case 6: return natural && !comparisonPending && toast == 16;
    case 8: return step == 9 || step == 14 || step == 4 || (toast >= 25 && toast <= 27);
    case 9: case 10: return true;
    default: return false;
    }
}

// The same route drives prompt ownership, the monitor and the scene hook.
// Only confirmed wagers open a deal. Use the native last-hand boundary
// rather than waiting for the next actor to begin a new action.
Route Frame::Path() const {
    constexpr Route opening{Leg::ToDecision, Window::Opening};
    constexpr Route approach{Leg::ToDecision};
    constexpr Route other{Leg::ToDecision, Window::OtherSeats};
    constexpr Route done{Leg::ToDecision, Window::Handoff};
    constexpr Route dealerTurn{Leg::ToDecision, Window::Dealer};
    constexpr Route collect{Leg::ToBet, Window::Collection};
    constexpr Route between{Leg::ToBet};
    if (!ValidSeat(player) || choice) return {};
    switch (phase) {
    case 2:
        if (step == 0) return between;
        if (step != 5) return {};
        return confirmed ? opening : between;
    case 3: return opening;
    case 4:
        if (step == 19) return confirmed ? opening : approach;
        return step == 0 || step == 18 ? approach : Route{};
    case 5:
        if (Result()) return step == 12 || step == 4 ? collect : Route{};
        return step == 0 || step == 10 || step == 11 || step == 12 ? dealerTurn : Route{};
    case 6: return Result() ? collect : opening;
    case 7:
        if (!ValidSeat(actor)) return {};
        if (actor != player) return other;
        if (handoff) return done;
        // A closing hand or a HUD being built is transit for an existing
        // request. Uncertain rows and earlier split hands never offer a tap.
        if (ClosingPlayerHand() || (step >= 15 && step <= 19)) return approach;
        return {};
    case 8:
        if (step == 9 || step == 14 || step == 4) return collect;
        if (Result()) return {};
        return step == 0 || step == 10 || step == 11 || step == 13 || step == 22 ? dealerTurn : Route{};
    case 9: return collect;
    case 10: return between;
    default: return {};
    }
}

bool Delays::Shorten(Cells game, int timer, int seat, float now, float elapsed) {
    if (game[timer] != 1 || count_ >= static_cast<int>(edits_.size())) return false;
    const float start = game.Real(timer + 1);
    if (!std::isfinite(start) || start <= now - elapsed || start > now + 6.2f) return false;
    auto& edit = edits_[count_++];
    edit = {timer, seat, seat >= 0 ? game[PedSlot(seat)] : 0, game[timer + 1],
        std::bit_cast<int>(now - elapsed)};
    game.Set(timer + 1, edit.applied);
    return true;
}

void Delays::Apply(Cells game, const Frame& f, float now) {
    if (game.address != stack_ || phase_ != f.phase || step_ != f.step) Clear();
    if (!std::isfinite(now) || now < 0 || f.choice || count_) return;
    stack_ = game.address;
    phase_ = f.phase;
    step_ = f.step;
    // f_1460 only gates the half-second deal pause and the stock gesture lead-ins.
    if ((f.phase == 3 && f.step == 6) || (f.phase == 7 && f.actor != f.player &&
        (f.step == 21 || f.step == 25 || f.step == 28 || f.step == 36)))
        Shorten(game, stage + 2, -1, now, 0.55f);
    for (int i = 0; i < kSeats; ++i) {
        const int npc = PedSlot(i);
        if (game[npc] <= 0 || game[shown + Seat(i)] != i) continue;
        if (f.Protected(i)) {
            // Let case 4 perform its own immediate scenario exit and
            // IdleRequest. The wager timer stays untouched until seated.
            if (SettlingAtBet(game, f, i) && Shorten(game, npc + 11, i, now, 20.1f))
                entries_ |= 1u << i;
            continue;
        }
        if (f.confirmed && i != f.player && ((f.phase == 2 && f.step == 5) ||
            (f.phase == 4 && f.step == 19)))
            Shorten(game, timers + 1 + 3 * i, i, now, 0.04f);
        if (((f.phase == 5 || f.phase == 6 || f.phase == 8) &&
             game[reactions + 1 + i] >= 1 && game[reactions + 1 + i] <= 3) ||
            (f.phase == 10 && game[reactions + 1 + i] == 4))
            Shorten(game, reactionTimers + 1 + 3 * i, i, now, 0.04f);
    }
}

void Delays::Restore(Cells game) {
    if (game.address && stack_ == game.address) {
        const bool sameStep = game[stage] == phase_ && game[step] == step_;
        for (int i = 0; i < count_; ++i) {
            const auto& e = edits_[i];
            if (e.seat >= 0 && game[PedSlot(e.seat)] != e.ped) continue;
            // Entry progresses independently of the hand. Undo a pending
            // edit even if betting advanced, but never overwrite a new timer.
            if (e.seat >= 0 && (entries_ & (1u << e.seat))) {
                const auto ped = game.At(PedSlot(e.seat));
                if (ped[6] != 3 || ped[7] != 4) continue;
            } else if (!sameStep) continue;
            if (game[e.timer] == 1 && game[e.timer + 1] == e.applied)
                game.Set(e.timer + 1, e.previous);
        }
    }
    Clear();
}

} // namespace bj
