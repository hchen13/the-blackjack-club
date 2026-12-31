#include "../monitor.h"
#include "portrait_route.h"
#include "portrait_layout.h"

#include <windows.h>
#include <main.h>
#include <natives.h>

namespace bj {
using vm::NativeContext;
namespace {
// The VM may overwrite argument zero with the result; preserve the original inputs.
template <std::size_t N, typename Observer>
void ObserveNative(void* context, Handler original, Observer observe) {
    const auto* native = static_cast<const NativeContext*>(context);
    if (!native || !native->arguments || !native->result || native->argument_count != N) {
        original(context);
        return;
    }
    std::array<std::uint64_t, N> arguments;
    std::memcpy(arguments.data(), native->arguments, sizeof(arguments));
    const NativeContext captured{native->result, native->argument_count, arguments.data()};
    original(context);
    observe(captured);
}

// Poker 0.12.1 stops observing Blackjack at the join message (mode 0 -> 1).
// Only a seated player at the matching Story Mode saloon can fill that gap.
bool Seated(Thread live) {
    return live.id > 0 && live.stack[layout::base] == 1 && ValidSeat(live.stack[layout::player]) &&
           layout::Saloons(live.stack) != Town::Unknown;
}

bool CanBorrowCamera(Thread live) {
    if (!Seated(live)) return false;
    const auto manager = portraits::PortraitManager();
    return manager && portraits::IsTableStage(manager, live.stack.address, portraits::kTableLayout) &&
        !SCRIPTS::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(vm::Joaat("poker_sp"));
}

} // namespace

// The handoff is limited to the seated portion of a verified Blackjack session.
void Runtime::MonitorPortraits(bool running) {
    if (!config_.portraits) return;
    Handlers callbacks;
    callbacks.photoClone = OnPhotoClone;
    callbacks.photoRender = OnPhotoRender;
    callbacks.photoSave = OnPhotoSave;
    callbacks.photoRead = OnPhotoRead;
    const auto live = bound_ && running ? bindings_.Running() : Thread{};
    const bool borrow = legacyCamera_ && CanBorrowCamera(live);
    const bool owner = bound_ && (!poker_ || borrow) && bindings_.BindPortraits(callbacks);
    if (!cameraReported_ || owner != ownsCamera_) {
        cameraReported_ = true;
        ownsCamera_ = owner;
        if (!owner) bindings_.ReleasePortraits();
        portraits_.Poll(0, 0, files_);
        portraits_.Configure(bindings_.natives.removeClone, bindings_.natives.ownsClone, owner, posters_);
        files_.Log(std::string("card_portrait camera=") +
            (owner ? (borrow ? "blackjack_seated" : "blackjack") : poker_ ? "delegated_poker" : "unavailable") +
            " poker_0121=" + std::to_string(legacyCamera_) +
            " poster_isolation=" + std::to_string(owner && posters_));
    }
    // An unknown camera owner is not a supported reader. Leave its entire HUD alone.
    const bool readOnly = poker_ && !legacyCamera_;
    portraits_.Poll(owner || readOnly ? live.address : 0, table_.Count(), files_);
}

// Inspect the table again before taking ownership of a shot. A new game can reuse the previous stack.
bool Runtime::CaptureTable() {
    if (!ownsCamera_ || !bindings_.AtLoot()) return false;
    const auto live = bindings_.Running();
    if (legacyCamera_ && !Seated(live)) return false;
    portraits_.TrackCaptureTable(live.address);
    return live.id > 0;
}

void Runtime::OnPhotoClone(void* context) {
    auto& self = *instance;
    const auto original = self.bindings_.natives.photoClone;
    if (!self.CaptureTable()) return self.bindings_.PreviousPhoto(PhotoRoute::Clone, original)(context);
    ObserveNative<4>(context, original, [&](const NativeContext& call) {
        self.portraits_.ObserveCaptureClone(call);
    });
}

void Runtime::OnPhotoRender(void* context) {
    auto& self = *instance;
    const auto original = self.bindings_.natives.photoRender;
    if (!self.CaptureTable()) return self.bindings_.PreviousPhoto(PhotoRoute::Render, original)(context);
    ObserveNative<3>(context, original, [&](const NativeContext& call) {
        self.portraits_.ObserveCaptureResult(call);
    });
}

// Redirect the physical photo key only after matching the original clone to the live table's first seat.
void Runtime::OnPhotoSave(void* context) {
    auto& self = *instance;
    const auto original = self.bindings_.natives.photoSave;
    auto* call = static_cast<NativeContext*>(context);
    if (!call || !call->arguments || !call->result || call->argument_count != 4 ||
        !self.CaptureTable() || !self.bindings_.PortraitsActive())
        return self.bindings_.PreviousPhoto(PhotoRoute::Save, original)(context);
    bool verified{};
    if (!self.portraits_.AllowCaptureWrite(*call, verified)) return;
    const auto* args = call->arguments;
    if (portraits::IsolatePhoto(self.posters_, verified, static_cast<int>(args[1]), static_cast<int>(args[3]))) {
        std::array<std::uint64_t, 4> logical;
        std::memcpy(logical.data(), args, sizeof(logical));
        portraits::CallIsolatedPhoto<4, 1>(*call, original);
        self.portraits_.ObserveAcceptedWrite({call->result, 4, logical.data()}, true);
        return;
    }
    ObserveNative<4>(context, original, [&](const NativeContext& captured) {
        self.portraits_.ObserveAcceptedWrite(captured, false);
    });
}

// The portrait manager and Blackjack retain their logical seat numbers. External readers are untouched.
void Runtime::OnPhotoRead(void* context) {
    auto& self = *instance;
    const bool camera = self.bindings_.AtLoot();
    const auto route = camera ? PhotoRoute::CameraRead : PhotoRoute::TableRead;
    const auto original = self.bindings_.PreviousPhoto(route, self.bindings_.natives.photoRead);
    auto* call = static_cast<NativeContext*>(context);
    if (!self.ownsCamera_ || !self.posters_ || !call || !call->arguments || !call->result ||
        call->argument_count != 2 || static_cast<int>(call->arguments[0]) != 0 ||
        static_cast<int>(call->arguments[1]) != portraits::kStoryPhotoCache || !self.bindings_.OnOwner())
        return original(context);
    if (self.legacyCamera_ && !Seated(self.bindings_.Running())) return original(context);
    const auto caller = camera ? 0 : self.bindings_.Current().address;
    if ((!camera && !caller) ||
        !self.portraits_.UseIsolatedPhoto(caller, camera ? vm::Joaat("short_update") : vm::kBlackjack))
        return original(context);
    portraits::CallIsolatedPhoto<2, 0>(*call, self.bindings_.natives.photoRead);
    const auto* name = reinterpret_cast<const char*>(*call->result);
    if (!portraits::IsIsolatedName(name)) *call->result = 0;
}

} // namespace bj
