#include "table_skip.h"

namespace bj {
using namespace layout;

// These hooks run inside bjack_sp itself. Do not call ScriptHook UI natives
// here. Only this script's verified control-context call can arm a scene.
void TableSkip::BeforeScene(Cells game, const vm::ScriptProgram* program) {
    if (!Applying() || failure_ || stack_ != game.address || executing_) return;
    const Frame f = Frame::Read(game);
    if (!f.Continues(leg_) || !skip::Stable(game, f)) return;
    ++counters_.controls;
    executing_ = true;
    current_ = {f.phase, f.step, f.actor, game[command], game[subcommand]};
    const auto cut = skip::Presentation(game, f, leg_);
    if (cut.phase) {
        if (!program || !bridge_.Arm(program, game, cut)) {
            failure_ = "binding";
            return;
        }
        ++counters_.arms;
    }
    delays_.Apply(game, f, static_cast<float>(clock_) / 1000.f);
    current_.timers = delays_.Count();
    current_.entryMask = delays_.Entries();
    counters_.timers += current_.timers;
    counters_.entryMask |= current_.entryMask;
}

// The script has run its scene, HUD, gameplay and normal decision logic by
// this WAIT. A missing WAIT is observable separately from a rejected command.
void TableSkip::FinishScene(Cells game, bool atWait) {
    if (!executing_) return;
    executing_ = false;
    if (atWait) ++counters_.waits;
    else ++counters_.fallback;
    const bool armed = bridge_.Pending();
    const auto mark = bridge_.Release(game);
    delays_.Restore(game);
    if (!armed) {
        ++counters_.native;
        current_.outcome = failure_ ? failure_ : "native";
    } else switch (mark) {
    case skip::Receipt::Applied: ++counters_.applied; current_.outcome = "applied"; break;
    case skip::Receipt::Loading: ++counters_.loading; current_.outcome = "models"; break;
    case skip::Receipt::Changed: ++counters_.changed; current_.outcome = "changed"; break;
    case skip::Receipt::Conflict: failure_ = current_.outcome = "conflict"; break;
    default:
        current_.outcome = "no_receipt";
        if (++counters_.missing >= 2) failure_ = "no_receipt";
        break;
    }
    if (!game.address || stack_ != game.address) return;
    current_.next = game[stage];
    current_.nextStep = game[step];
    current_.nextMotion = game[command];
    current_.nextSub = game[subcommand];
    const auto& s = current_;
    const auto& p = previous_;
    const bool moved = s.phase != p.phase || s.step != p.step || s.actor != p.actor ||
        s.motion != p.motion || s.sub != p.sub || s.next != p.next || s.nextStep != p.nextStep ||
        s.nextMotion != p.nextMotion || s.nextSub != p.nextSub;
    if (moved) { lastAdvance_ = clock_; waitLogged_ = false; }
    if (trace_ && (moved || s.outcome != p.outcome || s.timers != p.timers || s.entryMask != p.entryMask) &&
        count_ < samples_.size()) samples_[count_++] = s;
    previous_ = current_;
}

void TableSkip::Trace(const Files& files, unsigned now) {
    if (trace_) for (unsigned i = 0; i < count_; ++i) {
        const auto& s = samples_[i];
        files.Log("skip scene id=" + std::to_string(id_) + " ms=" + std::to_string(now - started_) +
            " from=" + std::to_string(s.phase) + "." + std::to_string(s.step) +
            " actor=" + std::to_string(s.actor) + " dealer=" + std::to_string(s.motion) +
            "." + std::to_string(s.sub) + " vm=" + s.outcome + " timers=" + std::to_string(s.timers) +
            " entry_mask=" + std::to_string(s.entryMask) +
            " to=" + std::to_string(s.next) + "." + std::to_string(s.nextStep) +
            " dealer_after=" + std::to_string(s.nextMotion) + "." + std::to_string(s.nextSub));
    }
    count_ = 0;
}

void TableSkip::OnWait(Cells game) {
    if (stack_ == game.address) FinishScene(game, true);
}

void TableSkip::Detach(Cells game) {
    FinishScene(game, false);
    bridge_.Release(game);
    delays_.Restore(game);
}

} // namespace bj
