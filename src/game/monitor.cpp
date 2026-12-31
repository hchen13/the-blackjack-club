#include "monitor.h"
#include "cash/native_call.h"

namespace bj {
using namespace layout;
using vm::NativeContext;
Runtime* Runtime::instance{};

// Observe the stock debit, without substituting amounts or issuing a second transaction.
void Runtime::OnDebit(void* context) {
    auto& self = *instance;
    const auto& vm = self.bindings_;
    const auto thread = vm.Current();
    const auto* call = static_cast<const NativeContext*>(context);
    const int amount = thread.id && call && call->arguments && call->argument_count == 1
        ? static_cast<int>(call->arguments[0]) : 0;
    const bool opening = amount > 0 && !self.session_.id && thread.stack[human] == -1;
    const int before = opening && vm.natives.balance ? static_cast<int>(cash::Invoke(vm.natives.balance, {})) : -1;
    vm.natives.debit(context);
    if (!opening) return;
    self.before_ = before;
    self.after_ = vm.natives.balance ? static_cast<int>(cash::Invoke(vm.natives.balance, {})) : -1;
    self.session_ = thread;
    self.debited_ = amount;
    const auto rules = self.activities_.Locked(thread.stack);
    if ((before >= 0 && before < amount) || !self.table_.Begin(thread.stack, rules, amount)) ++self.rejected_;
}

// Before the UI dequeues a state, make the engine and exactly that outgoing snapshot agree.
void Runtime::OnMessage(void* context) {
    auto& self = *instance;
    const auto* call = static_cast<const NativeContext*>(context);
    if (self.table_.Armed() && call && call->arguments && call->argument_count == 3 &&
        static_cast<int>(call->arguments[0]) == messageType &&
        static_cast<int>(call->arguments[2]) == messageSize) {
        const Thread live = self.bindings_.Current();
        const auto ptr = static_cast<std::uintptr_t>(call->arguments[1]);
        if (live.Same(self.session_) && ptr % 8 == 0 &&
            ptr >= live.stack.address + requiredCells * 8 && ptr <= live.stack.address + 0x40000 &&
            vm::RegionHasAccess(reinterpret_cast<void*>(ptr), messageSize * 8, true)) {
            const auto change = self.table_.Publish(live.stack, {ptr}, self.config_.npcBets);
            if (change == Change::Rejected) ++self.rejected_;
            if (self.cashEnabled_ && change == Change::Settled) self.wallets_.Refresh(self.table_, live.stack);
        } else ++self.rejected_;
    }
    self.bindings_.natives.message(context);
}

// bjack_sp sets its private control context once per loop, immediately
// before the scene and HUD update. Always preserve the real input binding.
void Runtime::OnControl(void* context) {
    auto& self = *instance;
    const auto* call = static_cast<const NativeContext*>(context);
    constexpr auto blackjack = vm::Joaat("minigameblackjack");
    static_assert(blackjack == 0xe422842c);
    const bool requested = self.skip_.Applying();
    const bool matched = call && call->argument_count == 2 &&
        call->arguments && static_cast<int>(call->arguments[0]) == 4 &&
        static_cast<unsigned>(call->arguments[1]) == blackjack;
    self.bindings_.natives.control(context);
    if (self.config_.trace && self.session_.id && matched) self.perf_.BeginTableTick();
    if (!requested || !matched) return;
    const auto start = self.config_.trace ? Timing::Clock::now() : Timing::Point{};
    const auto live = self.bindings_.Current();
    if (live.Same(self.session_) && self.table_.Matches(live.stack) && LayoutValid(live.stack))
        self.skip_.BeforeScene(live.stack, self.bindings_.TableProgram());
    if (self.config_.trace) self.perf_.scene.Add(start);
}

// New scene actors become available after the native seat messages.
void Runtime::OnWait(void* context) {
    auto& self = *instance;
    const auto start = self.config_.trace ? Timing::Clock::now() : Timing::Point{};
    if (self.config_.trace) self.perf_.FinishTableTick(start);
    if (self.skip_.Active() || (self.cashEnabled_ && self.table_.Active())) {
        const Thread live = self.bindings_.Current();
        if (live.Same(self.session_)) {
            self.skip_.OnWait(live.stack);
            if (self.cashEnabled_ && self.table_.Active()) self.wallets_.Refresh(self.table_, live.stack);
        }
    }
    if (self.config_.trace) self.perf_.wait.Add(start);
    self.bindings_.natives.wait(context);
}

// Preserve the latest settled value when the original game tears down the table.
void Runtime::OnCash(void* context) {
    auto& self = *instance;
    if (self.cashEnabled_ && self.table_.Active() && context) {
        const auto live = self.bindings_.Current();
        if (live.Same(self.session_) && self.wallets_.Departure(self.table_, live.stack,
            *static_cast<NativeContext*>(context))) return;
    }
    self.bindings_.natives.write(context);
}

// Only a final AI loot event can arm the very next data read in short_update.
void Runtime::OnEvent(void* context) {
    auto& self = *instance;
    const auto* call = static_cast<const NativeContext*>(context);
    const bool ai = call && call->arguments && call->result && call->argument_count == 2 &&
                    static_cast<int>(call->arguments[0]) == 0;
    self.bindings_.natives.eventType(context);
    if (ai && static_cast<int>(*call->result) == -1511724297 && self.bindings_.AtLoot() &&
        !self.wallets_.Empty()) (void)self.bindings_.ArmReader(OnData);
}

// Unwrap first, then allow the existing reader to finish before examining its output.
void Runtime::OnData(void* context) {
    auto& self = *instance;
    const auto* call = static_cast<const NativeContext*>(context);
    const bool valid = call && call->result && call->arguments && call->argument_count == 4 &&
        static_cast<int>(call->arguments[0]) == 0 && static_cast<int>(call->arguments[3]) == 36;
    const auto index = valid ? call->arguments[1] : 0;
    auto* data = valid ? reinterpret_cast<std::uint64_t*>(call->arguments[2]) : nullptr;
    const auto next = self.bindings_.ReleaseReader();
    next(context);
    if (valid && static_cast<int>(*call->result) && self.bindings_.AtLoot())
        self.wallets_.ReceiptEvent(index, data);
}

// Disk work stays on the ScriptHook monitor, never inside an engine native.
void Runtime::Drain() {
    if (const auto result = table_.TakeResult()) {
        if (config_.history && !files_.Record(result->Line())) files_.Log("could not save history");
        if (config_.trace) files_.Log("settled hand=" + std::to_string(result->number) +
            " player_chips=" + std::to_string(result->seats[result->player].after));
    }
}

// Log a compact record for diagnosis without polling console input or reading cards ahead.
void Runtime::Report() {
    if (rejected_) {
        files_.Log("state validation refused count=" + std::to_string(rejected_) +
            " debit=" + std::to_string(debited_));
        rejected_ = 0;
    }
    if (failed_ != wallets_.failures) {
        failed_ = wallets_.failures;
        files_.Log("NPC cash post failures=" + std::to_string(failed_));
    }
    if (!config_.trace) return;
    if (posted_ != wallets_.posts || received_ != wallets_.receipts) {
        posted_ = wallets_.posts;
        received_ = wallets_.receipts;
        files_.Log("NPC cash updates=" + std::to_string(posted_) + " receipts=" +
            std::to_string(received_) + " last_cents=" + std::to_string(wallets_.last.forwarded));
    }
}

// Never dereference an old stack after a save reload or a thread switch.
void Runtime::EndTable() {
    skip_.Abort({}, files_, "session_end");
    if (config_.portraits) portraits_.Poll(0, 0, files_);
    Drain();
    files_.Log("session ended hands=" + std::to_string(table_.Count()));
    session_ = {};
    table_.Reset();
    wallets_.End();
    reported_ = false;
    phase_ = step_ = -1;
    hand_ = 0;
    debited_ = 0;
    before_ = after_ = -1;
}

// Render prompts only on the ScriptHook fiber. Use the native table even across clock changes.
void Runtime::Tick(Thread live) {
    if (!session_.Same(live)) { EndTable(); return; }
    const Cells game = live.stack;
    if (!reported_) {
        reported_ = true;
        files_.Log("session id=" + std::to_string(live.id) + " debit=" + std::to_string(debited_) +
            " before=" + std::to_string(before_) + " after=" + std::to_string(after_) +
            " activity=" + std::to_string(game[activity]) + " price=" + std::to_string(game[price]) +
            " player=" + std::to_string(table_.Player()) + " chip=" + std::to_string(game[unit]) +
            " min=" + std::to_string(game[minimum]) + " max=" + std::to_string(game[maximum]) +
            " managed=" + std::to_string(table_.Active()) +
            " scene_hook=" + std::to_string(config_.skip && bindings_.TableProgram()));
    }
    if (!table_.Matches(game) || !LayoutValid(game)) { skip_.Abort(game, files_, "layout"); return; }
    const Frame f = Frame::Read(game);
    if (phase_ != 2 && f.phase == 2) ++hand_;
    if (config_.trace && (phase_ != f.phase || step_ != f.step || lastActor_ != f.actor ||
        toast_ != f.toast || lastChoice_ != static_cast<int>(f.choice) || lastMotion_ != game[subcommand] ||
        lastCommand_ != game[command])) {
        step_ = f.step;
        lastActor_ = f.actor;
        toast_ = f.toast;
        lastChoice_ = f.choice;
        lastMotion_ = game[subcommand];
        lastCommand_ = game[command];
        std::string progress;
        if (f.phase == 7 && f.actor == f.player && ValidSeat(f.player)) {
            const auto row = game.At(shown + Seat(f.player));
            progress = " cursor=" + std::to_string(row[handIndex]) +
                " hands=" + std::to_string(row[handCount]) + " handoff=" + std::to_string(f.handoff);
        }
        files_.Log("phase=" + std::to_string(f.phase) + " step=" + std::to_string(step_) +
            " hand=" + std::to_string(hand_) + " request=" + std::to_string(skip_.Request()) +
            " node=" + Label(f.Destination(Leg::ToDecision)) +
            " actor=" + std::to_string(f.actor) + " choice=" + std::to_string(f.choice) +
            " toast=" + std::to_string(f.toast) + " scene=" + std::to_string(game[dealerPed + 29]) +
            " dealer=" + std::to_string(game[command]) + "." + std::to_string(game[subcommand]) +
            " cues=" + std::to_string(game[signals]) + "/" + std::to_string(game[consumed]) +
            " split_prompt=" + std::to_string(game[hud + 274]) + progress);
    }
    phase_ = f.phase;
    if (config_.skip) {
        const auto start = config_.trace ? Timing::Clock::now() : Timing::Point{};
        skip_.Update(game, f, table_.Player(), bindings_, files_, config_.trace, hand_);
        if (config_.trace) perf_.input.Add(start);
    }
    // Wait for the actual presentation of results before making a hand available on disk.
    if (f.phase == 9 || f.phase == 10 || f.phase == 2 || (f.phase == 8 && (f.step == 9 || f.step == 14)) ||
        (f.phase == 5 && f.step == 4)) Drain();
}

} // namespace bj
