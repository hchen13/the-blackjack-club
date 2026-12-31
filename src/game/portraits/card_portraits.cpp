#include "card_portraits.h"
#include "portrait_layout.h"
#include "portrait_route.h"
#include "core/files.h"

#include <main.h>
#include <natives.h>
#include <windows.h>

#include <algorithm>
#include <string_view>

namespace bj {
using namespace vm;
using namespace portraits;
namespace {

constexpr std::uint64_t kWarnPendingMs = 8000;
constexpr const char* kDefaultDict = "minigames_hud";
constexpr const char* kDefaultIcon = "avatar_generic";

// Bound ownership checks to a valid entry in the table's own DataBinding.
bool ValidEntry(std::uint32_t entry) {
    return entry != 0 && DATABINDING::DATABINDING_IS_ENTRY_VALID(entry);
}

// Accept only the expected Story Mode scene and a complete native portrait row array.
std::uintptr_t TableStack(std::uintptr_t thread, const CardLayout& game) {
    if (!thread) return 0;
    const auto stack = Read<std::uintptr_t>(thread + kThreadStack);
    if (!RegionHasAccess(reinterpret_cast<const void*>(stack),
                         layout::requiredCells * 8ULL) ||
        !AllowsPortraitRepair(stack, game) || Local(stack, game.hud) != game.kind ||
        Local(stack, game.actors) != game.count ||
        Local(stack, game.hud + game.row_array) != game.count ||
        Local(stack, game.hud + game.occupied) != game.count ||
        !ValidEntry(static_cast<std::uint32_t>(Local(stack, game.hud + 6)))) return 0;
    return stack;
}

// The player is the current Story Mode ped, even if the launcher used a temporary actor.
Row ReadRow(std::uintptr_t stack, const CardLayout& game, int seat, int player, Ped protagonist) {
    const int base = game.hud + game.row_array + 1 + seat * game.row_stride;
    const auto dict = static_cast<std::uint32_t>(Local(stack, base + 2));
    const auto name = static_cast<std::uint32_t>(Local(stack, base + 3));
    const int ped = seat == player ? protagonist :
        Local(stack, game.actors + 1 + seat * game.actor_stride);
    const bool occupied = Local(stack, game.hud + game.occupied + 1 + seat * game.occupied_stride) == 1;
    return {ped > 0 ? ped : 0, dict, name, occupied && dict != 0 && name != 0};
}

// Read at most one native string and compare its contents, not pointer identity.
bool EqualsText(std::uint32_t entry, std::string_view text) {
    const auto* stored = reinterpret_cast<const char*>(DATABINDING::_DATABINDING_READ_DATA_STRING(entry));
    return stored && std::string_view(stored) == text;
}

// Change only the two string fields the vanilla widget already consumes.
bool SetPortrait(Row row, const char* dict, const char* name) {
    const bool match_dict = EqualsText(row.dictionary, dict);
    const bool match_name = EqualsText(row.texture, name);
    if (!match_dict) DATABINDING::_DATABINDING_WRITE_DATA_STRING(row.dictionary, dict);
    if (!match_name) DATABINDING::_DATABINDING_WRITE_DATA_STRING(row.texture, name);
    return !match_dict || !match_name;
}

// Let short_update take the real photo and own all clones/cache operations.
struct PortraitApi {
    std::uintptr_t manager;
    const CardPortraits& portraits;
    int cache_type;
    std::string verified_name;
    // Validate both fields immediately before a read or a repair.
    bool ValidFields(Row row) const {
        return ValidEntry(row.dictionary) && ValidEntry(row.texture);
    }
    // Detect both the game explicitly restoring its silhouette and vanishing texture content.
    const char* MissingReason(Row row, const std::string* installed) const {
        if (!ValidFields(row)) return nullptr;
        if (EqualsText(row.texture, kDefaultIcon) && EqualsText(row.dictionary, kDefaultDict)) return "hud_placeholder";
        return installed && EqualsText(row.texture, *installed) && EqualsText(row.dictionary, *installed) &&
            !TextureValid(*installed) ? "texture_unloaded" : nullptr;
    }
    // Recheck an identified actor's photo immediately before reusing its texture name.
    bool TextureValid(const std::string& texture) const {
        return NETWORK::_TEXTURE_DOWNLOAD_TEXTURE_NAME_IS_VALID(texture.c_str());
    }
    // Bind only a completed, available texture; the engine uses its name for both keys.
    std::string ReadyTexture(int seat) {
        if (!verified_name.empty()) return std::move(verified_name);
        auto texture = ReadCacheTexture(portraits.CacheIndex(seat, cache_type), cache_type);
        return texture.result == CacheResult::Ready ? std::move(texture.name) : std::string{};
    }
    // Avoid replacing a portrait the table has already installed.
    bool Show(Row row, const std::string& name) const {
        return SetPortrait(row, name.c_str(), name.c_str());
    }
    // Never overwrite an image already assigned by the stock seat change.
    bool HideIfCurrent(Row row, const std::string& previous) const {
        return EqualsText(row.dictionary, previous) && EqualsText(row.texture, previous) &&
            SetPortrait(row, kDefaultDict, kDefaultIcon);
    }
    // Queue only a new/missing actor while the native global camera is idle.
    bool Queue(int seat, int ped) const {
        if (ped <= 0 || !ENTITY::DOES_ENTITY_EXIST(ped) || PED::IS_PED_INJURED(ped) || !PED::IS_PED_READY_TO_RENDER(ped)) return false;
        const auto bit = 1 << seat;
        SetLocal(manager, kQueueActors + 1 + seat, ped);
        SetLocal(manager, kReady, Local(manager, kReady) & ~bit);
        SetLocal(manager, kQueued, Local(manager, kQueued) | bit);
        return true;
    }
};

// Report only actual rebinds/requests, so a stable table does not generate recurring logs.
void ReportChange(const Files& log, const CardLayout& game, Change change, int seat, int actor, int thread, unsigned write) {
    if (change == Change::None) return;
    const auto event = change == Change::Bind ? "bound" : change == Change::Queue ? "queued" :
        change == Change::Verified ? "native_binding_match" : change == Change::Restore ? "hud_restored" : "cleared";
    log.Log(std::string("card_portrait table=") + game.label + " status=" + event +
             " seat=" + std::to_string(seat) + " ped=" + std::to_string(actor) +
             " thread=" + std::to_string(thread) + " write=" + std::to_string(write) +
             " model=" + std::to_string(actor > 0 ? ENTITY::GET_ENTITY_MODEL(actor) : 0));
}

} // namespace

// Limit recovery to the verified Story Mode camera state and its six slots.
std::uintptr_t portraits::PortraitManager() {
    const auto address = reinterpret_cast<std::uintptr_t>(getGlobalPtr(kManager));
    if (!RegionHasAccess(reinterpret_cast<const void*>(address), (kCacheType + 1) * 8ULL, true))
        return 0;
    const int state = Local(address, kState);
    const auto slots = Local(address, kQueueActors);
    const auto cache = Local(address, kCacheType);
    return state >= 1 && state <= 7 && slots == kMaxSeats &&
           (cache == 1 || cache == 3) ? address : 0;
}

// The saloon script stages the clone two meters below their activity origin.
bool portraits::IsTableStage(std::uintptr_t manager, std::uintptr_t stack, const CardLayout& game) {
    std::array<float, 3> stage{};
    std::array<float, 3> table{};
    for (int axis = 0; axis < 3; ++axis) {
        stage[axis] = Read<float>(manager + 8ULL * (kStage + axis));
        table[axis] = Read<float>(stack + 8ULL * (game.activity_origin + axis));
    }
    return StageMatches(stage, table);
}

// Keep stock camera recovery confined to its post-cleanup state and the exact selected seat.
bool CardPortraits::RecoverCache(std::uintptr_t manager, const Files& log, std::uint64_t now) {
    const auto& game = kTableLayout;
    const int selected = Local(manager, kSelected);
    const bool waiting = Local(manager, kState) == kWaitForTexture;
    const int clone = waiting ? Local(manager, kClone) : 0;
    const bool safe = waiting && !Local(manager, kCapturing) && !Local(manager, kUploadPending) &&
        Local(manager, kNativeComplete) && (!clone || !ENTITY::DOES_ENTITY_EXIST(clone));
    const auto resume = [&] {
        SetLocal(manager, kSelected, -1);
        SetLocal(manager, kState, kIdle);
    };
    if (safe && selected == -1 &&
        attempts_.front().Observe(0, true, true, true, now) == CacheAction::ResumeOrphan) {
        // The original game can cancel a slot without advancing the downloader's state.
        resume();
        log.Log(std::string("card_portrait table=") + game.label + " status=cache_orphan_released");
        return true;
    }
    for (int seat = 0; seat < game.count; ++seat) {
        if (!waiting || seat != selected) {
            attempts_[seat].Observe(0, false, false, false, now);
            continue;
        }
        const int bit = 1 << seat;
        const int queued = Local(manager, kQueueActors + 1 + seat);
        const bool current = queued > 0 && (Local(manager, kQueued) & bit) && !(Local(manager, kReady) & bit);
        const bool proven_stale = current && accepted_[seat].actor && accepted_[seat].actor != queued;
        // The independent read path owns verified writes, even after a slow clone cleanup.
        const bool verified = accepted_[seat].verified && accepted_[seat].actor == queued;
        const auto action = attempts_[seat].Observe(queued, current && !verified, safe, false, now);
        if (!safe || (!proven_stale && (action == CacheAction::None || !current))) continue;
        const bool skip = !proven_stale && action == CacheAction::Skip;
        if (skip) {
            SetLocal(manager, kQueued, Local(manager, kQueued) & ~bit);
            SetLocal(manager, kReady, Local(manager, kReady) & ~bit);
            SetLocal(manager, kQueueActors + 1 + seat, 0);
            capture_guard_.Block({seat, queued, 0});
        }
        accepted_[seat] = {};
        resume();
        log.Log(std::string("card_portrait table=") + game.label + " status=" +
                 (proven_stale ? "cache_stale_retake" : "cache_skip") +
                 " seat=" + std::to_string(seat) + " ped=" + std::to_string(queued));
        return true;
    }
    return false;
}

// Reconcile the stock camera and HUD in the normal ScriptHook monitor, not in the renderer.
void CardPortraits::Poll(std::uintptr_t blackjack, unsigned round, const Files& log) {
    ReportCaptureEvents(log);
    TrackCaptureTable(blackjack);
    const auto thread = capture_thread_;
    const int id = thread ? Read<int>(thread + kThreadId) : 0;
    if (thread != thread_ || id != id_) {
        seats_ = {};
        attempts_ = {};
        placeholders_ = {};
        missing_rows_ = {};
        next_retake_seat_ = -1;
        pending_ = 0;
        pending_since_ = 0;
        stall_reported_ = false;
        last_status_ = -1;
        thread_ = thread;
        id_ = id;
    }
    if (!thread) return;
    const auto& game = kTableLayout;
    const auto stack = TableStack(thread, game);
    const auto player = stack ? Local(stack, game.participant) : -1;
    const auto manager = stack ? PortraitManager() : 0;
    const int status = !stack ? 1 : !ValidSeat(player) ? 2 : !manager ? 3 :
        !IsTableStage(manager, stack, game) ? 4 : 0;
    if (status != last_status_) {
        constexpr const char* names[]{"watching", "waiting_for_hud", "waiting_for_player",
                                      "waiting_for_camera", "wrong_stage"};
        const auto raw = Read<std::uintptr_t>(thread + kThreadStack);
        // Running() has already validated all Blackjack locals on this fiber.
        log.Log(std::string("card_portrait status=") + names[status] + " thread=" + std::to_string(id) +
                " player=" + std::to_string(player) + " owner=" + std::to_string(owns_camera_) +
                " mode=" + std::to_string(Local(raw, layout::base)) +
                " hud=" + std::to_string(Local(raw, game.hud)) +
                " rows=" + std::to_string(Local(raw, game.hud + game.row_array)) +
                " occupied=" + std::to_string(Local(raw, game.hud + game.occupied)) +
                " cache=" + std::to_string(manager ? Local(manager, kCacheType) : -1));
        last_status_ = status;
    }
    if (status != 0 || (!owns_camera_ && Local(stack, layout::base) != 1)) return;
    const auto now = GetTickCount64();
    if (owns_camera_ && (DetachCacheWait(manager, log, now) || RecoverCache(manager, log, now))) return;
    const int queued = Local(manager, kQueued);
    const int ready = Local(manager, kReady);
    const auto state = Local(manager, kState);
    const auto mask = static_cast<std::uint32_t>((1 << game.count) - 1);
    const auto pending = static_cast<std::uint32_t>(queued & ~ready) & mask;
    if (pending != pending_) {
        pending_ = pending;
        pending_since_ = now;
        stall_reported_ = false;
    } else if (pending && !stall_reported_ && now - pending_since_ > kWarnPendingMs) {
        stall_reported_ = true;
        const int selected = Local(manager, kSelected);
        const auto* shot = ValidSeat(selected) ? &accepted_[selected] : nullptr;
        log.Log(std::string("card_portrait table=") + game.label + " status=capture_pending" +
                 " state=" + std::to_string(state) + " pending=" + std::to_string(pending) +
                 " thread=" + std::to_string(id) + " owner=" + std::to_string(owns_camera_) +
                 " selected=" + std::to_string(selected) + " queued=" + std::to_string(queued) +
                 " ready=" + std::to_string(ready) + " verified=" + std::to_string(shot && shot->verified) +
                 " capturing=" + std::to_string(Local(manager, kCapturing)) +
                 " clone=" + std::to_string(Local(manager, kClone)) +
                 " upload_pending=" + std::to_string(Local(manager, kUploadPending)) +
                 " native_complete=" + std::to_string(Local(manager, kNativeComplete)));
    }
    const auto protagonist = PLAYER::PLAYER_PED_ID();
    const auto first_seat = next_retake_seat_ < 0 ? player : next_retake_seat_;
    bool idle = owns_camera_ && state == kIdle && Local(manager, kSelected) == -1 && !Local(manager, kUploadPending);
    const int cache_type = Local(manager, kCacheType);
    bool player_visible{};
    // Priority begins with the protagonist, then rotates so one missing face does not starve its neighbors.
    for (int offset = 0; offset < game.count; ++offset) {
        const int seat = (first_seat + offset) % game.count;
        const auto row = ReadRow(stack, game, seat, player, protagonist);
        const auto bit = 1 << seat;
        // A competing camera can use a private key for its first seat. Do not guess that key.
        if (!owns_camera_ && isolate_posters_ && seat == 0) continue;
        if (row.visible && row.actor > 0) {
            visible_actors_[seat] = row.actor;
            player_visible = player_visible || seat == player;
        }
        PortraitApi api{manager, *this, cache_type, PollDeferredCache(manager, game, seat, row, log, now)};
        if (api.verified_name.empty()) api.verified_name = ReportReady(manager, seat, log);
        auto& shot = accepted_[seat];
        auto& retry = placeholders_[seat];
        const bool probe = retry.Probe(row.actor, row.visible, now);
        retry.BeginRound(round);
        const auto* installed = seats_[seat].InstalledTexture(row.actor);
        const auto* missing = probe ? api.MissingReason(row, installed) : nullptr;
        portraits::Capture capture{Local(manager, kQueueActors + 1 + seat),
                                   (Local(manager, kQueued) & bit) != 0,
                                   (Local(manager, kReady) & bit) != 0, shot.epoch};
        const bool waiting_for_read = deferred_[seat].WaitingFor(row.actor);
        const bool can_queue = idle && pending == 0 && !waiting_for_read && !installed &&
            !capture_guard_.Blocked(seat, row.actor);
        if (probe && (!missing || missing_rows_[seat] != row.actor)) {
            missing_rows_[seat] = missing ? row.actor : 0;
            if (missing) log.Log(std::string("card_portrait table=") + game.label + " status=" + missing +
                " thread=" + std::to_string(id_) + " seat=" + std::to_string(seat) +
                " ped=" + std::to_string(row.actor) + " write=" + std::to_string(shot.epoch) +
                " had_photo=" + std::to_string(installed != nullptr) +
                " prior_texture_valid=" + std::to_string(installed && api.TextureValid(*installed)) +
                (installed ? " prior_texture=" + *installed : ""));
        }
        const bool untrusted_poster = seat == 0 && isolate_posters_ && cache_type == kStoryPhotoCache &&
            !shot.isolated;
        const bool conflict = capture.ready && ((shot.actor && shot.actor != capture.actor) || untrusted_poster);
        if (row.visible && conflict) {
            // A texture published after a roster change can still contain the old head.
            if (api.ValidFields(row)) {
                const auto stale_name = api.ReadyTexture(seat);
                if (!stale_name.empty()) api.HideIfCurrent(row, stale_name);
            }
            // Take the ordinary repair path without ever binding this untrusted ready result.
            capture = {};
            // Limit re-takes of pre-existing or unverified slot zero images to the retry budget.
            if (untrusted_poster) capture = {row.actor, true, false, 0};
        }
        const auto change = seats_[seat].Refresh(api, seat, row, capture, can_queue, missing && !conflict);
        ReportChange(log, game, change, seat, row.actor, id_, shot.epoch);
        if (change == Change::Queue) {
            next_retake_seat_ = (seat + 1) % game.count;
            idle = false;
        }
        const bool still_missing = (missing || (untrusted_poster && conflict)) && change != Change::Restore &&
            change != Change::Bind && change != Change::Verified;
        const bool retry_due = probe && retry.Observe(still_missing, now, true);
        if (idle && pending == 0 && !waiting_for_read && retry_due && api.Queue(seat, row.actor)) {
            retry.Consume(now);
            capture_guard_.Rearm(seat, row.actor);
            next_retake_seat_ = (seat + 1) % game.count;
            idle = false;
            log.Log(std::string("card_portrait table=") + game.label + " status=missing_retake" +
                     " seat=" + std::to_string(seat) + " ped=" + std::to_string(row.actor) +
                     " thread=" + std::to_string(id_) + " hand=" + std::to_string(round));
        }
    }
    lineup_seen_ = lineup_seen_ || player_visible;
}

} // namespace bj
