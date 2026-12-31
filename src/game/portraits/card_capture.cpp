#include "card_portraits.h"
#include "portrait_layout.h"
#include "portrait_route.h"
#include "core/files.h"
#include "../cash/native_call.h"

#include <main.h>
#include <windows.h>

#include <algorithm>
#include <string>
#include <string_view>

namespace bj {
using namespace vm;
using namespace portraits;
namespace {

constexpr int kHandoff = 1899528 + 61;
constexpr int kHandoffActors = 134;
constexpr int kStoryPlayer = 35;
constexpr char kMaleLabel[] = "MINIGAME_PROFILE_PHOTO";
constexpr char kFemaleLabel[] = "MINIGAME_PROFILE_PHOTO_F";

// Check the same scene and session even if the last monitor ran before a table transition.
std::uintptr_t CaptureStack(std::uintptr_t thread, int id, const CardLayout& game) {
    if (!RegionHasAccess(reinterpret_cast<const void*>(thread), kThreadStack + 8) ||
        Read<std::uint32_t>(thread + kThreadHash) != game.hash ||
        Read<int>(thread + kThreadId) != id || Read<int>(thread + kThreadState) == 2) return 0;
    const auto stack = Read<std::uintptr_t>(thread + kThreadStack);
    const auto last_actor = game.actors + 1 + (game.count - 1) * game.actor_stride;
    const auto last = std::max({last_actor, game.activity_origin + 2, game.handoff_type});
    return RegionHasAccess(reinterpret_cast<const void*>(stack), (last + 1) * 8ULL) &&
        AllowsPortraitRepair(stack, game) ? stack : 0;
}

// During entry, stock queues its reserved actor before the HUD scene actor exists.
int HandoffActor(std::uintptr_t stack, const CardLayout& game, int seat) {
    const auto handoff = reinterpret_cast<std::uintptr_t>(getGlobalPtr(kHandoff));
    if (!RegionHasAccess(reinterpret_cast<const void*>(handoff), (kHandoffActors + 7) * 8ULL) ||
        Local(handoff, 1) != Local(stack, game.handoff_type)) return 0;
    return Local(handoff, kHandoffActors + 1 + seat);
}

// Resolve the protagonist or recorded NPC, without inferring anyone's face from their model.
int ExpectedActor(std::uintptr_t stack, const CardLayout& game, int seat) {
    const auto player = Local(stack, game.participant);
    if (player < 0 || player >= game.count) return 0;
    if (seat == player) {
        const auto* ped = getGlobalPtr(kStoryPlayer);
        return ped ? static_cast<int>(*ped) : 0;
    }
    const int actor = Local(stack, game.actors) == game.count ?
        Local(stack, game.actors + 1 + seat * game.actor_stride) : 0;
    return actor > 0 ? actor : HandoffActor(stack, game, seat);
}

// Match the stock global text label, not another use of the same photo native.
bool IsPhotoCall(const NativeContext& call, unsigned argc, std::uintptr_t manager) {
    if (!manager || !call.result || !call.arguments || call.argument_count != argc ||
        call.arguments[0] != manager + kPhotoLabel * 8ULL) return false;
    const auto* label = reinterpret_cast<const char*>(call.arguments[0]);
    return std::string_view(label, sizeof(kMaleLabel)) == std::string_view(kMaleLabel, sizeof(kMaleLabel)) ||
        std::string_view(label, sizeof(kFemaleLabel)) == std::string_view(kFemaleLabel, sizeof(kFemaleLabel));
}

// Give control back to the stock camera without marking a failed capture ready.
void ReleaseCamera(std::uintptr_t manager, const PhotoSubject& photo, bool discard) {
    const int bit = 1 << photo.seat;
    SetLocal(manager, kReady, Local(manager, kReady) & ~bit);
    if (discard) {
        SetLocal(manager, kQueued, Local(manager, kQueued) & ~bit);
        SetLocal(manager, kQueueActors + 1 + photo.seat, 0);
    }
    SetLocal(manager, kSelected, -1);
    SetLocal(manager, kState, kIdle);
}

} // namespace

// The VM watcher may start before the HUD watcher; keep the session identities independent.
void CardPortraits::TrackCaptureTable(std::uintptr_t thread) {
    const auto id = thread ? Read<int>(thread + kThreadId) : 0;
    if (thread == capture_thread_ && id == capture_id_) return;
    capture_guard_ = {};
    rejected_write_ = {};
    rejected_since_ = 0;
    accepted_ = {};
    deferred_ = {};
    wait_gate_.Reset();
    visible_actors_ = {};
    lineup_seen_ = false;
    capture_thread_ = thread;
    capture_id_ = id;
}

// Only the cache key changes: all callers continue indexing six seats by their logical IDs.
int CardPortraits::CacheIndex(int seat, int cache_type) const {
    return PhotoIndex(seat, cache_type, accepted_[0].isolated);
}

// The stock camera reads during both completion and keep-alive, when selected may be -1.
bool CardPortraits::UseIsolatedPhoto(std::uintptr_t caller, std::uint32_t hash) const {
    const auto& shot = accepted_[0];
    if (!shot.isolated || !capture_thread_) return false;
    if (hash != Joaat("short_update") && (hash != kTableLayout.hash || caller != capture_thread_)) return false;
    const auto& game = kTableLayout;
    const auto stack = CaptureStack(capture_thread_, capture_id_, game);
    if (!stack) return false;
    const auto manager = PortraitManager();
    return manager && Local(manager, kCacheType) == kStoryPhotoCache &&
        Local(manager, kQueueActors + 1) == shot.actor && IsTableStage(manager, stack, game);
}

// Use the stock script's own clone cleanup handlers only when both were resolved.
void CardPortraits::Configure(void (*remove)(void*), void (*belongs)(void*), bool owner, bool posters) {
    remove_clone_ = remove;
    owns_clone_ = belongs;
    owns_camera_ = owner;
    isolate_posters_ = posters;
}

// Gate the capture by its exact stage, queued source, and live card-table session.
PhotoSubject CardPortraits::CaptureSubject(std::uintptr_t manager, int expected_state, int* seated_actor) const {
    if (!capture_thread_ || !manager || Local(manager, kState) != expected_state ||
        Local(manager, kCapturing) || Local(manager, kUploadPending)) return {};
    const auto& game = kTableLayout;
    const int seat = Local(manager, kSelected);
    if (seat < 0 || seat >= game.count || !(Local(manager, kQueued) & (1 << seat))) return {};
    const auto stack = CaptureStack(capture_thread_, capture_id_, game);
    if (!stack || !IsTableStage(manager, stack, game)) return {};
    const auto queued = Local(manager, kQueueActors + 1 + seat);
    if (queued <= 0) return {};
    if (seated_actor) *seated_actor = ExpectedActor(stack, game, seat);
    return {seat, queued, Local(manager, kClone)};
}

// Stamp the true clone source before the script is able to change that seat's queued actor.
void CardPortraits::ObserveCaptureClone(const NativeContext& call) {
    if (!capture_thread_ || !call.result || !call.arguments || call.argument_count != 4) return;
    const auto* args = call.arguments;
    if (static_cast<std::uint32_t>(args[1]) != 0 || static_cast<std::uint32_t>(args[2]) != 1 ||
        static_cast<std::uint32_t>(args[3]) != 1) return;
    auto photo = CaptureSubject(PortraitManager(), kClonePed);
    if (photo.seat < 0 || photo.actor != static_cast<int>(args[0])) return;
    photo.clone = static_cast<int>(*call.result);
    if (photo.clone > 0 && photo.clone != photo.actor) capture_guard_.Cloned(photo);
    else capture_guard_.ClearShot();
}

// Remember the source and result, even though stock does not check the return value.
void CardPortraits::ObserveCaptureResult(const NativeContext& call) {
    if (!capture_thread_) return;
    const auto manager = PortraitManager();
    if (!IsPhotoCall(call, 3, manager) || static_cast<std::uint32_t>(call.arguments[2]) != 0) return;
    const auto photo = CaptureSubject(manager, kGenerate);
    if (photo.seat < 0 || photo.clone <= 0 || photo.clone == photo.actor ||
        photo.clone != static_cast<int>(call.arguments[1])) return;
    const bool ok = static_cast<std::uint32_t>(*call.result) != 0;
    capture_guard_.Generated(photo, ok);
    RecordCapture(manager, photo, ok ? "render_success" : "render_failed");
}

// Don't ask the stock cache to publish a failed or confirmed stale exposure.
bool CardPortraits::AllowCaptureWrite(NativeContext& call, bool& verified) {
    verified = false;
    if (!capture_thread_) return true;
    const auto manager = PortraitManager();
    if (!IsPhotoCall(call, 4, manager) || static_cast<std::uint32_t>(call.arguments[2]) != 1 ||
        static_cast<int>(call.arguments[3]) != Local(manager, kCacheType)) return true;
    int seated{};
    const auto photo = CaptureSubject(manager, kWriteLocal, &seated);
    if (photo.seat < 0 || photo.clone <= 0 || photo.clone == photo.actor ||
        photo.seat != static_cast<int>(call.arguments[1])) return true;
    const bool departed = seated > 0 && seated != photo.actor;
    const auto action = departed ? WriteAction::Replace : capture_guard_.BeforeWrite(photo);
    if (action == WriteAction::Stock) {
        verified = capture_guard_.Source(photo) == photo.actor;
        return true;
    }
    const bool discard = action == WriteAction::Discard;
    RecordCapture(manager, photo, discard ? "discard_render" :
        action == WriteAction::Replace ? "retry_stale_clone" : "retry_render");
    if (discard) capture_guard_.Block(photo);
    if (discard || departed) CleanupRejectedClone(manager, photo);
    capture_guard_.ClearShot();
    ReleaseCamera(manager, photo, discard || departed);
    *call.result = 0;
    return false;
}

// Record acceptance or rejection before vanilla can move to another actor or repeat the write.
void CardPortraits::ObserveAcceptedWrite(const NativeContext& call, bool isolated) {
    if (!capture_thread_) return;
    const auto manager = PortraitManager();
    if (!IsPhotoCall(call, 4, manager) || static_cast<std::uint32_t>(call.arguments[2]) != 1 ||
        static_cast<int>(call.arguments[3]) != Local(manager, kCacheType)) return;
    const auto photo = CaptureSubject(manager, kWriteLocal);
    if (photo.seat < 0 || photo.clone <= 0 || photo.seat != static_cast<int>(call.arguments[1])) return;
    if (!static_cast<std::uint32_t>(*call.result)) {
        const auto now = GetTickCount64();
        if (photo != rejected_write_) {
            RecordCapture(manager, photo, "write_rejected");
            rejected_write_ = photo;
            rejected_since_ = now;
        } else if (now - rejected_since_ >= 2000 && capture_guard_.Source(photo) == photo.actor) {
            // No accepted write or upload exists; let the next seat use the stock camera.
            RecordCapture(manager, photo, "write_rejected_timeout");
            CleanupRejectedClone(manager, photo);
            capture_guard_.Block(photo);
            capture_guard_.ClearShot();
            ReleaseCamera(manager, photo, true);
        }
        return;
    }
    rejected_write_ = {};
    const int source = capture_guard_.Source(photo);
    const int actor = source > 0 ? source : photo.actor;
    const auto& game = kTableLayout;
    const auto stack = CaptureStack(capture_thread_, capture_id_, game);
    const bool protagonist = stack && Local(stack, game.participant) == photo.seat;
    const bool early = (lineup_seen_ || protagonist) && visible_actors_[photo.seat] != actor;
    // A stock requeue can reuse the same actor and texture name. Never let its predecessor publish.
    deferred_[photo.seat].Clear();
    accepted_[photo.seat] = {actor, ++write_epoch_, source > 0 && source == photo.actor, false, isolated};
    RecordCapture(manager, photo, early ? "cache_write_early" : "cache_write_accepted");
}

// On final rejection there may be no next seat to run the normal stock clone cleanup.
void CardPortraits::CleanupRejectedClone(std::uintptr_t manager, PhotoSubject photo) const {
    const int source = capture_guard_.Source(photo);
    if (!remove_clone_ || !owns_clone_ || source != photo.actor ||
        Local(manager, kUploadPending) || Local(manager, kClone) != photo.clone) return;
    for (int seat = 0; seat < kMaxSeats; ++seat) {
        if (Local(manager, kQueueActors + 1 + seat) == photo.clone) return;
    }
    const auto clone = static_cast<std::uint32_t>(photo.clone);
    if (!cash::Invoke(owns_clone_, {clone, 0})) return;
    cash::Invoke(remove_clone_, {manager + kClone * 8ULL});
}

// Save diagnostics once per capture without adding native I/O inside a render callback.
void CardPortraits::RecordCapture(std::uintptr_t manager, PhotoSubject photo, const char* status) {
    if (capture_trace_count_ == capture_traces_.size()) return;
    auto& record = capture_traces_[capture_trace_count_++];
    const auto& write = accepted_[photo.seat];
    const bool saved = std::string_view(status).starts_with("cache_write_");
    record = {status, kTableLayout.label, photo,
              capture_guard_.Source(photo), capture_id_, saved ? write.epoch : 0,
              saved && write.isolated, Local(manager, kCameraAvailable), {}};
    for (std::size_t axis = 0; axis < record.stage.size(); ++axis)
        record.stage[axis] = Read<float>(manager + 8ULL * (kStage + axis));
}

// The monitor can correlate the returned photo, capture subject and staging position.
void CardPortraits::ReportCaptureEvents(const Files& log) {
    for (std::size_t i = 0; i < capture_trace_count_; ++i) {
        const auto& r = capture_traces_[i];
        log.Log(std::string("card_portrait table=") + r.table + " status=" + r.status +
            " seat=" + std::to_string(r.photo.seat) + " ped=" + std::to_string(r.photo.actor) +
            " source_ped=" + std::to_string(r.source) + " clone=" + std::to_string(r.photo.clone) +
            " thread=" + std::to_string(r.thread) + " write=" + std::to_string(r.write) +
            (r.isolated ? " photo_index=6 source=bounties_isolation" : "") +
            " camera_available=" + std::to_string(r.camera_available) + " stage=" +
            std::to_string(r.stage[0]) + ',' + std::to_string(r.stage[1]) + ',' + std::to_string(r.stage[2]));
    }
    capture_trace_count_ = 0;
}

} // namespace bj
