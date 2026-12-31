#include "table_skip.h"
#include "game/vm_layout.h"

#include <main.h>
#include <natives.h>

namespace bj {
using namespace layout;
namespace {
// Only the Blackjack action belongs to the current control context. It shares
// Tab / RB with Poker Skip. The game has sole use of it during every player turn.
constexpr Hash kSkip = 0x432B111F;
static_assert(vm::Joaat("input_minigame_blackjack_split") == kSkip);
constexpr unsigned kResultLeadMs = 350;

// bjack_sp only requests MGBLK. MGPKR_SKIP is not guaranteed to be loaded in that text block.
// Keep the original prompt and glyphs even when the Poker text database is absent.
const char* SkipLabel(bool& stock) {
    stock = HUD::DOES_TEXT_LABEL_EXIST("MGPKR_SKIP") != 0;
    if (stock) return MISC::VAR_STRING(2, "MGPKR_SKIP");
    constexpr const char* translated[]{"Skip", "Passer", "Überspringen", "Salta", "Omitir", "Pular",
        "Pomiń", "Пропустить", "건너뛰기", "跳過", "スキップ", "Omitir", "跳过"};
    const auto language = static_cast<unsigned>(LOCALIZATION::GET_CURRENT_LANGUAGE());
    return MISC::VAR_STRING(10, "LITERAL_STRING", translated[language < std::size(translated) ? language : 0]);
}

bool Held() {
    for (const int group : {0, 2}) {
        if (PAD::IS_CONTROL_PRESSED(group, kSkip) ||
            PAD::IS_DISABLED_CONTROL_PRESSED(group, kSkip)) return true;
    }
    return false;
}
} // namespace

// Look for a new edge, never a held action from the previous decision.
bool TableSkip::Pressed(unsigned action) {
    for (const int group : {0, 2}) {
        if (PAD::IS_CONTROL_JUST_PRESSED(group, action) ||
            PAD::IS_DISABLED_CONTROL_JUST_PRESSED(group, action)) return true;
    }
    return false;
}

// Match bjack_sp's standard prompt parameters, retaining the localized Skip label.
void TableSkip::Show() {
    if (prompt_ && HUD::_UI_PROMPT_IS_VALID(prompt_)) return;
    prompt_ = 0;
    const auto* text = SkipLabel(stockLabel_);
    if (!text) return;
    const auto prompt = HUD::_UI_PROMPT_REGISTER_BEGIN();
    if (prompt <= 0) return;
    HUD::_UI_PROMPT_SET_CONTROL_ACTION(prompt, kSkip);
    HUD::_UI_PROMPT_SET_TEXT(prompt, text);
    HUD::_UI_PROMPT_SET_PRIORITY(prompt, 3);
    HUD::_UI_PROMPT_SET_TRANSPORT_MODE(prompt, 0);
    HUD::_UI_PROMPT_SET_ATTRIBUTE(prompt, 18, true);
    HUD::_UI_PROMPT_SET_STANDARD_MODE(prompt, false);
    HUD::_UI_PROMPT_REGISTER_END(prompt);
    if (!HUD::_UI_PROMPT_IS_VALID(prompt)) return;
    HUD::_UI_PROMPT_SET_ENABLED(prompt, true);
    HUD::_UI_PROMPT_SET_VISIBLE(prompt, true);
    prompt_ = prompt;
}

void TableSkip::Hide() {
    if (prompt_ && HUD::_UI_PROMPT_IS_VALID(prompt_)) HUD::_UI_PROMPT_DELETE(prompt_);
    prompt_ = 0;
    offered_ = false;
}

// Do all eligibility checks before registration. No displayed prompt needs
// an extra release frame. A held Split/Skip must end before the next offer.
bool TableSkip::Ready(const Tick& tick, const Bindings& bindings, bool collect) {
    const auto& [game, f, files, now, trace] = tick;
    if (CAM::IS_SCREEN_FADED_OUT() || CAM::IS_SCREEN_FADING_OUT() || CAM::IS_SCREEN_FADING_IN()) {
        Hide();
        preparingResult_ = false;
        notice_ = Notice::Off;
        return false;
    }
    if (collect && !preparingResult_) {
        Hide();
        resultAt_ = now;
        notice_ = Notice::Off;
    }
    preparingResult_ = collect;
    if (collect && (now - resultAt_ < kResultLeadMs || !f.PayoutStarted(game))) return false;
    if (offered_) return true;
    if (Held()) {
        if (trace && notice_ != Notice::Held)
            files.Log("skip defer reason=held phase=" + std::to_string(f.phase) + " step=" + std::to_string(f.step));
        notice_ = Notice::Held;
        return false;
    }
    if (notice_ == Notice::Unbound && now - checkedAt_ < 100) return false;
    checkedAt_ = now;
    const auto* program = bindings.TableProgram();
    const char* issue = !program ? "scene_hook" :
        SCRIPTS::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(vm::kBlackjack) != 1 ?
        "table_count" : bridge_.Check(program, game);
    if (!issue) return true;
    if (trace && notice_ != Notice::Unbound)
        files.Log("skip blocked reason=" + std::string(issue) +
            " code_size=" + std::to_string(program ? program->code_size : 0) +
            " dispatch=" + std::to_string(game[Dispatch(f.phase)]) +
            " count=" + std::to_string(game[callbacks]));
    notice_ = Notice::Unbound;
    return false;
}

bool TableSkip::Tap(const Tick& tick) {
    const auto& [game, f, files, now, trace] = tick;
    PAD::ENABLE_CONTROL_ACTION(2, kSkip, false);
    PAD::ENABLE_CONTROL_ACTION(0, kSkip, false);
    if (!offered_) { offeredAt_ = now; offered_ = true; }
    Show();
    const bool visible = prompt_ && HUD::_UI_PROMPT_IS_ACTIVE(prompt_);
    const Notice state = visible ? Notice::Ready :
        now - offeredAt_ < 250 ? Notice::Pending : Notice::Suppressed;
    if (prompt_ && state == Notice::Suppressed && notice_ != state) {
        // A transition can suppress the first registration. Reassert only our own prompt once.
        HUD::_UI_PROMPT_SET_ENABLED(prompt_, true);
        HUD::_UI_PROMPT_SET_VISIBLE(prompt_, true);
    }
    if (trace && state != notice_) {
        files.Log("skip offer phase=" + std::to_string(f.phase) + " step=" + std::to_string(f.step) +
            " prompt=" + std::to_string(prompt_) + " active=" + std::to_string(visible) +
            " enabled=" + std::to_string(prompt_ && HUD::_UI_PROMPT_IS_ENABLED(prompt_)) +
            " keyboard=" + std::to_string(PAD::IS_USING_KEYBOARD_AND_MOUSE(0) != 0) +
            " label=" + (stockLabel_ ? "MGPKR_SKIP" : "localized") + " control=blackjack_split" + SeatInfo(game, f));
    }
    notice_ = state;
    // Registration and input must be independent. A suppressed HUD can still accept an edge.
    const bool fromPrompt = prompt_ && HUD::_UI_PROMPT_IS_JUST_PRESSED(prompt_);
    return fromPrompt || Pressed(kSkip);
}

} // namespace bj
