#include "continuation.h"

#include <algorithm>
#include <cstring>

namespace bj::skip {
using namespace layout;
namespace {
using Byte = std::uint8_t;
using vm::RegionHasAccess;
using vm::ScriptProgram;

// All reads below belong to one inspection of a loaded program. Do not carry
// permissions across frames. Several dozen helpers share just a few pages.
class Pages {
public:
    explicit Pages(const ScriptProgram& p) : p_(p) {}
    bool Validate() const {
        return RegionHasAccess(p_.code_pages, pages_.size() * sizeof(void*));
    }
    const Byte* At(unsigned address) {
        const unsigned n = address / pageSize, offset = address % pageSize;
        if (n >= pages_.size() || address + 5 > p_.code_size || offset + 5 > pageSize) return nullptr;
        auto& bytes = pages_[n];
        if (!bytes) {
            const auto* start = reinterpret_cast<const Byte*>(p_.code_pages[n]);
            if (!RegionHasAccess(start, (std::min)(pageSize, p_.code_size - n * pageSize), n == 0))
                return nullptr;
            bytes = start;
        }
        return bytes + offset;
    }
    bool Function(int address, int args) {
        const auto* entry = At(address);
        return entry && entry[0] == 0x22 && entry[1] == args && entry[2] >= args + 2 &&
            entry[3] == 0 && entry[4] == 0;
    }
private:
    static constexpr unsigned pageSize = 0x4000;
    const ScriptProgram& p_;
    std::array<const Byte*, 13> pages_{};
};

// Registration in func_85 is executed once before seating. Match every byte,
// including argument indices and each target. Its final LEAVE is never touched.
constexpr auto Registrations() {
    constexpr int entries[]{0x4e7d, 0x4f55, 0x5467, 0x5833, 0x5d12, 0x6106, 0x6483, 0x7464,
        0x78b0, 0x7966, 0x7b58, 0x7e0d, 0x7fa9, 0x8039};
    constexpr int small[]{0x2f,0x09,0x11,0x1d,0x42,0x62,0x4d,0x0d};
    constexpr int args[]{1,2,3,4,5,6,7,8,9,10,1,2,2,3};
    std::array<Byte, maxBytes + 3> result{};
    unsigned offset = 0;
    auto emit = [&](int value) { result.at(offset++) = static_cast<Byte>(value); };
    for (int i = 0; i < 14; ++i) {
        const int target = i < 10 ? 0x4f42 : i < 12 ? 0x7dfa : 0x8026;
        emit(0x66); emit(0);
        if (args[i] < 8) emit(small[args[i]]);
        else { emit(0x6d); emit(args[i]); }
        emit(0x21); emit(entries[i]); emit(entries[i] >> 8); emit(0);
        emit(0x39); emit(target); emit(target >> 8); emit(0);
    }
    emit(0x50); emit(1); emit(0);
    return result;
}

constexpr auto registrations = Registrations();
constexpr unsigned registrationStart = next - static_cast<unsigned>(registrations.size());
static_assert(registrationStart == 0x18bb);

// func_10 sets the Blackjack controls, then passes the table to func_98.
// Only the low two bytes of its scene CALL change. Both functions live in
// the same script page as the completed registrations. HUD and phases stay stock.
constexpr unsigned operand = 0x2108;
constexpr Byte context[]{0x42,0x37,0x2c,0x84,0x22,0xe4,0x03,0x08,0x01,0x85};
constexpr Byte tail[]{0x89,14,0x39,0xfc,0x20,0,0x2f,0x50,0,1};
constexpr Byte sceneCall[]{0x22,1,3,0,0,0x66,0,0x18,0xbc,6,0x09,0x39,0xf5,0xaf,0,
                           0x66,0,0x18,0x92,12,0x39,0x13,0xb0,0,0x50,1,0};
constexpr Byte stockTarget[]{0xf5,0xaf};
constexpr Byte temporaryTarget[]{0xbb,0x18};
static_assert(operand == 0x20fc + 12 && updateScene == 0xaff5 && registrationStart == 0x18bb);

const char* Inspect(const ScriptProgram* p, Cells game, const Byte*& page) {
    if (!RegionHasAccess(p, sizeof(*p)) || p->hash != vm::kBlackjack || p->code_size < 0x32378 ||
        p->code_size > 0x34000 || p->static_count < requiredCells || p->static_count > 6400)
        return "program";
    if (!game.address || game[callbacks] != 11 || game[stage] < 2 || game[stage] > 10 ||
        game[omit] != 0 || game[receiptSlot] != 0) return "layout";
    Pages pages(*p);
    if (!pages.Validate() || !(page = pages.At(0))) return "page";
    if (!pages.Function(0x743,0) || std::memcmp(page + 0x752, context, sizeof context) ||
        std::memcmp(page + 0x7c8, tail, sizeof tail) ||
        std::memcmp(page + 0x20fc, sceneCall, sizeof sceneCall)) return "scene_call";
    if (!pages.Function(init,1) ||
        !std::equal(registrations.begin(), registrations.end(), page + registrationStart))
        return "registration";
    for (int n = 1; n <= 10; ++n)
        if (game[Dispatch(n)] != stock[n] || !pages.Function(stock[n],5)) return "dispatch";
    constexpr int motions[]{0xf21d,0xf225,0xf22d,0xf264,0xf321,0xf3c1,0xf48d,0xf6cf,
        0xf818,0xf8d1,0xfa4e,0xfc84,0x100f9,0x10782,0x1087a,0x10908};
    if (game[scene + 1293] != 16 || game[scene + 1132] != 19) return "motions";
    for (int i = 0; i < 16; ++i)
        if (game[scene + 1294 + i] != motions[i] || !pages.Function(motions[i],2))
            return "dealer_dispatch";
    constexpr int targets[][2]{{removeProps,2}, {placeProps,2}, {endScenes,1}, {updateDealer,2},
        {seatIdle,3}, {dealerIdle,3}, {seatModels,1}, {dealerModels,1}, {dealerCard,5},
        {cardLayout,2}, {setMotion,2}, {signal,2}, {isCommand,2}, {hasCue,2}, {clearDealerCards,1},
        {updateScene,2}, {allModels,2}};
    for (const auto& fn : targets) if (!pages.Function(fn[0],fn[1])) return "routine";
    return nullptr;
}
} // namespace

const char* Continuation::Check(const ScriptProgram* p, Cells game) const {
    const Byte* page{};
    return Pending() ? "pending" : Inspect(p, game, page);
}

bool Continuation::Arm(const ScriptProgram* p, Cells game, Cut cut) {
    const Byte* page{};
    if (Pending() || Inspect(p, game, page) || game[stage] != cut.phase) return false;
    const Code body = Assemble(cut);
    if (!body.valid || !body.size || body.size > maxBytes) return false;
    page_ = const_cast<Byte*>(page);
    code_ = body;
    owner_ = p;
    stack_ = game.address;
    std::memcpy(page_ + registrationStart, body.bytes.data(), body.size);
    std::memcpy(page_ + operand, temporaryTarget, sizeof temporaryTarget);
    return true;
}

Receipt Continuation::Release(Cells game) {
    if (!Pending()) return Receipt::Missing;
    Receipt result = Receipt::Missing;
    if (game.address && game.address == stack_) {
        const int code = game[receiptSlot];
        if (code >= static_cast<int>(Receipt::Changed) && code <= static_cast<int>(Receipt::Applied)) {
            result = static_cast<Receipt>(code);
            game.Set(receiptSlot, 0);
        } else if (code != 0) result = Receipt::Conflict;
    }
    if (RegionHasAccess(owner_, sizeof(*owner_)) && owner_->hash == vm::kBlackjack &&
        RegionHasAccess(owner_->code_pages, sizeof(void*)) &&
        reinterpret_cast<const Byte*>(owner_->code_pages[0]) == page_ &&
        RegionHasAccess(page_, 0x4000, true)) {
        // Disconnect the caller before removing the body. Leave any foreign edits alone.
        if (!std::memcmp(page_ + operand, temporaryTarget, sizeof temporaryTarget))
            std::memcpy(page_ + operand, stockTarget, sizeof stockTarget);
        else result = Receipt::Conflict;
        if (!std::memcmp(page_ + registrationStart, code_.bytes.data(), code_.size))
            std::memcpy(page_ + registrationStart, registrations.data(), code_.size);
        else result = Receipt::Conflict;
    } else result = Receipt::Conflict;
    page_ = nullptr;
    owner_ = nullptr;
    stack_ = 0;
    return result;
}
} // namespace bj::skip
