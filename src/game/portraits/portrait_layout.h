#pragma once

#include "../vm_layout.h"
#include "core/layout.h"
#include "portrait_refresh.h"

#include <string>

namespace bj::portraits {

// Global_1899750 is the shared local portrait manager in build 1491.50.
constexpr int kManager = 1899750;
constexpr int kState = 0;
constexpr int kCapturing = 1;
constexpr int kPhotoLabel = 2;
constexpr int kSelected = 10;
constexpr int kStage = 11;
constexpr int kQueueActors = 14;
constexpr int kClone = 21;
constexpr int kQueued = 22;
constexpr int kReady = 23;
constexpr int kCameraAvailable = 24;
constexpr int kUploadPending = 25;
constexpr int kNativeComplete = 26;
constexpr int kCacheType = 27;
constexpr int kIdle = 1;
constexpr int kClonePed = 2;
constexpr int kGenerate = 3;
constexpr int kWriteLocal = 4;
constexpr int kWaitForTexture = 6;

struct CardLayout {
    const char* label;
    std::uint32_t hash;
    int count;
    int participant;
    int hud, kind, row_array, row_stride;
    int occupied, occupied_stride;
    int actors, actor_stride;
    int activity_origin, handoff_type;
};

// bjack_sp queues four players in a shared six-entry camera. The dealer has no HUD row.
constexpr CardLayout kTableLayout{"blackjack", vm::kBlackjack, kSeats, layout::player, layout::hud, 0,
                                 40, 38, 230, 2, layout::peds, 46,
                                 layout::activity + 6, layout::launcher + 38};

// The join message (func_290) sets the first local to 1. Both entry and play need portraits.
inline bool AllowsPortraitRepair(std::uintptr_t stack, const CardLayout& game) {
    const layout::Cells live{stack};
    const int state = live[layout::base];
    return game.hash == vm::kBlackjack && (state == 0 || state == 1) &&
           layout::Saloons(live) != Town::Unknown;
}

// Accept only the known build's local camera and six-slot array, never a network capture.
std::uintptr_t PortraitManager();
// Make sure that the shared manager is staging the current table's actors.
bool IsTableStage(std::uintptr_t manager, std::uintptr_t stack, const CardLayout& game);

enum class CacheResult { NoName, EmptyName, InvalidName, NotReady, Ready };
struct CacheTexture {
    CacheResult result;
    std::string name;
};

// Preserve the reason for failure before translating a native cache result into a usable image.
CacheTexture ReadCacheTexture(int index, int cache_type);

} // namespace bj::portraits
