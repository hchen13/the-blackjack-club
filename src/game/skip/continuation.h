#pragma once

#include "core/layout.h"
#include "game/vm_program.h"

namespace bj::skip {

// Existing bjack_sp functions, 1491.50. The ten phase handlers are read-only.
inline constexpr std::array<int, 11> stock{0, 0x4e7d, 0x4f55, 0x5467, 0x5833, 0x5d12,
    0x6106, 0x6483, 0x7464, 0x78b0, 0x7966};
inline constexpr int init = 0x173c, next = 0x195b;
inline constexpr int updateScene = 0xaff5, allModels = 0xb152;
inline constexpr int removeProps = 0x2a6f, placeProps = 0x3562, endScenes = 0xc429;
inline constexpr int seatIdle = 0xd549, dealerIdle = 0xda4e, updateDealer = 0x1b02f;
inline constexpr int seatModels = 0x1b969, dealerModels = 0x1b9d6, dealerCard = 0x20a76;
inline constexpr int cardLayout = 0x20b4a, setMotion = 0x21c85, signal = 0x21ee6;
inline constexpr int isCommand = 0x13535, hasCue = 0x18ee3;
inline constexpr int clearDealerCards = 0x222b0;
inline constexpr int maxBytes = 157;
// Entry zero is initialized to zero, never registered, and excluded by
// func_106's nonzero-phase check. Refuse to share a nonempty slot.
inline constexpr int receiptSlot = layout::Dispatch(0);
enum class Receipt { Missing, Changed, Loading, Applied, Conflict };

struct Cut {
    int phase{}, dealerAction{}, direction{-1}, seatMask{}, reveal{}, cues{};
    bool rebuild{};
};

struct Code {
    std::array<std::uint8_t, maxBytes> bytes{};
    unsigned size{};
    bool valid{true};
};
Code Assemble(Cut cut);

// Arm only from inside the table's own control-context call in func_10.
// One synchronous scene update, then restore at the table's WAIT.
class Continuation {
public:
    const char* Check(const vm::ScriptProgram* program, layout::Cells game) const;
    bool Arm(const vm::ScriptProgram* program, layout::Cells game, Cut cut);
    bool Pending() const { return page_ != nullptr; }
    Receipt Release(layout::Cells game);
private:
    const vm::ScriptProgram* owner_{};
    std::uint8_t* page_{};
    std::uintptr_t stack_{};
    Code code_{};
};

} // namespace bj::skip
