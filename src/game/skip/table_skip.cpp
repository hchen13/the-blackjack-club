#include "table_skip.h"
#include "game/vm_layout.h"

#include <windows.h>
#include <main.h>
#include <natives.h>

namespace bj {
using namespace layout;
namespace {
constexpr Hash kCancel = 0x156F7119;
// poker_sp 1491.50, functions 1471, 645, 646 and 649. The rebuild finishes
// when the post-layout counter, tested before incrementing, exceeds three.
constexpr unsigned kFadeMs = 1000, kFadeWatchdogMs = 2000;
constexpr unsigned kSettleTicks = 5;
constexpr unsigned kBlackWatchdogMs = 4500, kMissingControlMs = 400;
constexpr unsigned kWagerWatchdogMs = 1800;
const char* Label(Leg leg) { return leg == Leg::ToBet ? "collection" : "decision"; }

const char* Blocked(Cells game, const Frame& f, int expected) {
    if (!ValidSeat(expected) || f.player != expected ||
        game[PedSlot(expected)] != PLAYER::PLAYER_PED_ID()) return "player";
    const int host = game[dealerPed];
    if (host <= 0 || host == game[PedSlot(expected)] || !ENTITY::DOES_ENTITY_EXIST(host) ||
        PED::IS_PED_INJURED(host)) return "dealer";
    if (HUD::IS_PAUSE_MENU_ACTIVE()) return "pause";
    return skip::Stable(game, f) ? nullptr : "transition";
}

} // namespace

std::string TableSkip::SeatInfo(Cells game, const Frame& f) {
    std::string info = " protected=" + std::to_string(f.protectedSeats) +
        " blocking=" + std::to_string(f.blockingSeats);
    for (int i = 0; i < kSeats; ++i) {
        if (!f.Protected(i)) continue;
        const auto row = game.At(shown + Seat(i));
        info += " change" + std::to_string(i) + "=" + std::to_string(game[SeatTransition(i)]) +
            "." + std::to_string(game[SeatTransition(i)+1]) + "/" + std::to_string(game[PedSlot(i)+6]) +
            "/" + std::to_string(row[handCount]) + "/" + std::to_string(row[betCount]) +
            " entry" + std::to_string(i) + "=" + std::to_string(game[PedSlot(i)+7]) +
            "/" + std::to_string(game[PedSlot(i)+36]) + "/" + std::to_string(game[PedSlot(i)+38]) +
            "/" + std::to_string(game[PedSlot(i)+11]);
    }
    return info;
}

void TableSkip::Reveal() {
    if (Active() && !CAM::IS_SCREEN_FADING_IN()) CAM::DO_SCREEN_FADE_IN(kFadeMs);
    state_ = State::Idle;
}

void TableSkip::ObserveReveal(const Files& files) {
    if (!measuring_ || CAM::IS_SCREEN_FADING_IN()) return;
    measuring_ = false;
    files.Log("skip visible id=" + std::to_string(id_) + " fade_in_ms=" +
        std::to_string(static_cast<unsigned>(MISC::GET_GAME_TIMER()) - revealAt_) +
        " complete=" + std::to_string(CAM::IS_SCREEN_FADED_IN() != 0));
}

void TableSkip::Reset(Cells game) {
    Detach(game);
    Hide();
    Reveal();
    notice_ = Notice::Off;
    preparingResult_ = false;
    failure_ = nullptr;
    stack_ = 0;
    count_ = 0;
}

// Handle a lost session without reading its old locals or reporting success.
void TableSkip::Abort(Cells game, const Files& files, const char* reason) {
    if (Active() && trace_) {
        const auto now = static_cast<unsigned>(MISC::GET_GAME_TIMER());
        FinishScene(game, false);
        Trace(files, now);
        files.Log("skip stop id=" + std::to_string(id_) + " hand=" + std::to_string(hand_) +
            " leg=" + Label(leg_) + " reason=" + reason + " node=unavailable reached=0" +
            " elapsed_ms=" + std::to_string(now - started_) +
            " black_ms=" + std::to_string(Dark() ? now - blackAt_ : 0) +
            " cuts=" + std::to_string(counters_.applied));
    }
    Reset(game);
    measuring_ = false;
}

void TableSkip::Stop(const Tick& tick, const char* reason, bool failed) {
    const auto& [game, f, files, now, trace] = tick;
    const unsigned black = Dark() ? now - blackAt_ : 0;
    const auto destination = arrived_ == Node::Waiting ? f.Destination(leg_) : arrived_;
    Reset(game);
    if (failed) state_ = State::Followup;
    if (!trace) return;
    revealAt_ = now;
    measuring_ = true;
    const auto& c = counters_;
    files.Log("skip stop id=" + std::to_string(id_) + " hand=" + std::to_string(hand_) +
        " leg=" + Label(leg_) + " reason=" + reason + " node=" + Label(destination) +
        " reached=" + std::to_string(destination != Node::Waiting) +
        " phase=" + std::to_string(f.phase) + " step=" + std::to_string(f.step) +
        " actor=" + std::to_string(f.actor) + " choice=" + std::to_string(f.choice) +
        " toast=" + std::to_string(f.toast) + " elapsed_ms=" + std::to_string(now - started_) +
        " black_ms=" + std::to_string(black) + " controls=" + std::to_string(c.controls) +
        " waits=" + std::to_string(c.waits) + " fallback=" + std::to_string(c.fallback) +
        " arms=" + std::to_string(c.arms) + " cuts=" + std::to_string(c.applied) +
        " models=" + std::to_string(c.loading) + " changed=" + std::to_string(c.changed) +
        " missing=" + std::to_string(c.missing) + " native=" + std::to_string(c.native) +
        " timers=" + std::to_string(c.timers) + " speech=" + std::to_string(c.speeches) +
        " speech_mask=" + std::to_string(speechMask_) +
        " entry_mask=" + std::to_string(c.entryMask) +
        " settle_ticks=" + std::to_string(settleTicks_) +
        " settle_ms=" + std::to_string(arrived_ == Node::Waiting ? 0 : now - arrivedAt_) +
        " dealer=" + std::to_string(game[command]) + "." + std::to_string(game[subcommand]));
    if (failed) {
        std::string detail = "skip stalled id=" + std::to_string(id_) +
            " watched=" + std::to_string(game[watched]) +
            " cues=" + std::to_string(game[signals]) + "/" + std::to_string(game[consumed]) +
            " live=" + std::to_string(game[dealerPed + 26]) +
            " hud_busy=" + std::to_string(game[hud + 207]) +
            " confirmed=" + std::to_string(f.confirmed) +
            " scene=" + std::to_string(game[dealerPed+28]) + "/" + std::to_string(game[dealerPed+29]);
        for (int i = 0; i < kSeats; ++i) {
            const int p = PedSlot(i);
            if (game[p] <= 0) continue;
            detail += " seat" + std::to_string(i) + "=" + std::to_string(game[p + 1]) +
                "/" + std::to_string(game[p + 6]) + "." + std::to_string(game[p + 7]) +
                "/" + std::to_string(game[reactions + 1 + i]);
        }
        files.Log(detail + SeatInfo(game, f));
    }
}

void TableSkip::Start(const Tick& tick, Leg leg, unsigned hand) {
    const auto& [game, f, files, now, trace] = tick;
    Hide();
    leg_ = leg;
    state_ = State::Closing;
    started_ = now;
    wallStart_ = GetTickCount64();
    stack_ = game.address;
    hand_ = hand;
    trace_ = trace;
    ++id_;
    counters_ = {};
    previous_ = {};
    speechMask_ = 0;
    arrived_ = Node::Waiting;
    settleTicks_ = 0;
    waitLogged_ = false;
    CAM::DO_SCREEN_FADE_OUT(kFadeMs);
    if (trace) files.Log("skip start id=" + std::to_string(id_) + " hand=" + std::to_string(hand_) +
        " phase=" + std::to_string(f.phase) + " step=" + std::to_string(f.step) +
        " actor=" + std::to_string(f.actor) + " leg=" + Label(leg_) +
        " target=" + (leg == Leg::ToBet ? "place_bet" : "input_or_result") +
        " dealer=" + std::to_string(game[command]) + "." + std::to_string(game[subcommand]) +
        " keyboard=" + std::to_string(PAD::IS_USING_KEYBOARD_AND_MOUSE(0) != 0) +
        " fade_target_ms=" + std::to_string(kFadeMs) + SeatInfo(game, f));
}

// func_225 waits for all betting seats' speech, including the protagonist.
// Touch only a confirmed bet under black, never an unrelated guest arriving
// or leaving, and leave the player's later decisions and gestures alone.
void TableSkip::Quiet(const Tick& tick) {
    const auto& game = tick.game;
    const auto& f = tick.frame;
    const auto quiet = [&](int ped, int slot) {
        if (ped > 0 && ENTITY::DOES_ENTITY_EXIST(ped) && AUDIO::IS_ANY_SPEECH_PLAYING(ped)) {
            AUDIO::STOP_CURRENT_PLAYING_SPEECH(ped, 0);
            speechMask_ |= 1u << slot;
            ++counters_.speeches;
        }
    };
    quiet(game[dealerPed], kSeats);
    const bool wagers = f.AwaitingBets();
    for (int i = 0; i < kSeats; ++i) {
        if (f.Protected(i) || game[shown + Seat(i)] != i) continue;
        if (wagers || (f.actor == i && i != f.player)) quiet(game[PedSlot(i)], i);
    }
}

// Lack of movement is diagnostic only. Native speech, messages and the
// animation graph can all keep the same phase and step for many frames.
void TableSkip::TraceWait(const Tick& tick) {
    const auto& [game, f, files, now, trace] = tick;
    if (!trace || waitLogged_ || now - lastAdvance_ < 350) return;
    waitLogged_ = true;
    unsigned pendingMask{};
    const bool board = game[inbox] == messageType;
    if (board) for (int i = 0; i < 11; ++i) {
        if (game[pending + 1 + i]) pendingMask |= 1u << i;
    }
    unsigned bettingMotions{};
    for (int i = 0; i < kSeats; ++i) {
        const auto ped = game.At(PedSlot(i));
        if (ped[0] && !ped[37] && (ped[6] == 8 || ped[6] == 13)) bettingMotions |= 1u << i;
    }
    files.Log("skip wait id=" + std::to_string(id_) + " phase=" + std::to_string(f.phase) +
        " step=" + std::to_string(f.step) + " black_ms=" + std::to_string(now - blackAt_) +
        " confirmed=" + std::to_string(f.confirmed) + " inbox=" + std::to_string(game[inbox]) +
        " pending_mask=" + std::to_string(pendingMask) +
        " flags=" + std::to_string(board ? game[pending + 12] : 0) +
        " speech_mask=" + std::to_string(speechMask_) +
        " wager_motions=" + std::to_string(bettingMotions) +
        " dealer_betting=" + std::to_string(game[command] == 5 && !game[dealerPed+18]) +
        " hud_busy=" + std::to_string(game[hud + 207]) + SeatInfo(game, f));
}

// The UI now owns play. Do not issue another command, trim any more speech
// or move another timer while the rebuilt scene settles. An early natural
// arrival reverses the fade immediately, as in poker_sp func_649.
void TableSkip::Arrive(const Tick& tick, Node destination) {
    if (!Dark()) return Stop(tick, Label(destination));
    if (Applying()) {
        state_ = State::Settling;
        arrived_ = destination;
        arrivedAt_ = tick.now;
        return;
    }
    if (++settleTicks_ >= kSettleTicks || destination != arrived_ || HUD::IS_PAUSE_MENU_ACTIVE() ||
        !CAM::IS_SCREEN_FADED_OUT() || Pressed(kCancel))
        Stop(tick, Label(arrived_));
}

void TableSkip::Advance(const Tick& tick, int playerSeat) {
    const auto& [game, f, files, now, trace] = tick;
    FinishScene(game, false);
    Trace(files, now);
    // The actual HUD or the comparison can arrive naturally during fade-out.
    // In that case return the picture immediately and run no scene omission.
    const Node destination = f.Destination(leg_);
    if (state_ == State::Settling || destination != Node::Waiting) return Arrive(tick, destination);
    if (failure_) return Stop(tick, failure_, true);
    if (!f.Continues(leg_)) return Stop(tick, "boundary", true);
    if (const auto* blocked = Blocked(game, f, playerSeat)) return Stop(tick, blocked);
    if (Pressed(kCancel)) return Stop(tick, "cancel");

    const auto wall = GetTickCount64();
    if (!CAM::IS_SCREEN_FADED_OUT()) {
        if (Dark() || CAM::IS_SCREEN_FADING_IN()) return Stop(tick, "fade_interrupted");
        if (now - started_ >= kFadeWatchdogMs || wall - wallStart_ >= kFadeWatchdogMs)
            return Stop(tick, "fade_timeout", true);
        return;
    }
    if (SCRIPTS::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(vm::kBlackjack) != 1)
        return Stop(tick, "table_count", true);
    if (state_ == State::Closing) {
        state_ = State::Dark;
        blackAt_ = lastAdvance_ = now;
        wallStart_ = wall;
        if (trace) files.Log("skip dark id=" + std::to_string(id_) + " leg=" + Label(leg_) +
            " fade_ms=" + std::to_string(now - started_));
    }
    if (!counters_.controls && now - blackAt_ >= kMissingControlMs) return Stop(tick, "no_control", true);
    // An unresolved wager is a distinct wait from the deal. Never trap the
    // player behind a walking guest or keep a failed bet locked during play.
    if (f.AwaitingBets() && (now - blackAt_ >= kWagerWatchdogMs || wall - wallStart_ >= kWagerWatchdogMs)) {
        Stop(tick, "wager_timeout", true);
        state_ = State::WaitForDeal;
        return;
    }
    if (now - blackAt_ >= kBlackWatchdogMs || wall - wallStart_ >= kBlackWatchdogMs)
        return Stop(tick, "timeout", true);
    clock_ = now;
    Quiet(tick);
    TraceWait(tick);
}

void TableSkip::Update(Cells game, const Frame& f, int expectedPlayer, const Bindings& bindings,
                       const Files& files, bool trace, unsigned hand) {
    ObserveReveal(files);
    const Route path = f.Path();
    if (state_ == State::Idle && path.offer == Window::None) {
        if (offered_ || preparingResult_) Reset(game);
        const bool gesture = f.phase == 7 && f.actor == f.player && !f.choice &&
            (f.step == 35 || f.step == 36);
        if (trace && gesture && notice_ != Notice::Standing)
            files.Log("skip defer reason=stand hand=" + std::to_string(hand) +
                " phase=" + std::to_string(f.phase) + " step=" + std::to_string(f.step) +
                " motion=" + std::to_string(game[PedSlot(f.player)+6]) + SeatInfo(game, f));
        notice_ = gesture ? Notice::Standing : Notice::Off;
        return;
    }
    const Tick tick{game, f, files, static_cast<unsigned>(MISC::GET_GAME_TIMER()), trace};
    if (Active()) return Advance(tick, expectedPlayer);
    if (state_ == State::WaitForDeal || state_ == State::Followup) {
        const Node dest = f.Destination(leg_);
        const bool resume = state_ == State::WaitForDeal && f.phase > 2 &&
            path.leg == Leg::ToDecision && path.offer != Window::None;
        if (!resume && dest == Node::Waiting && f.phase >= 2 && f.phase <= 10) return;
        if (trace) files.Log("skip followup id=" + std::to_string(id_) + " eventual=" +
            (resume ? "retry_available" : Label(dest)) +
            " elapsed_ms=" + std::to_string(tick.now - started_) + " phase=" + std::to_string(f.phase) +
            " step=" + std::to_string(f.step));
        state_ = State::Idle;
        if (path.offer == Window::None) return;
    }
    if (const auto* blocked = Blocked(game, f, expectedPlayer)) {
        if (trace && notice_ != Notice::Blocked)
            files.Log("skip blocked reason=" + std::string(blocked) + " phase=" + std::to_string(f.phase) +
                " step=" + std::to_string(f.step) + " dealer=" + std::to_string(game[command]) +
                " leaving=" + std::to_string(game[base+1475]) + SeatInfo(game, f));
        Reset(game);
        notice_ = Notice::Blocked;
        return;
    }
    if (Ready(tick, bindings, path.offer == Window::Collection) && Tap(tick))
        Start(tick, path.leg, hand);
}

} // namespace bj
