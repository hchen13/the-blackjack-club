#include "card_portraits.h"
#include "portrait_layout.h"
#include "portrait_route.h"
#include "core/files.h"

#include <natives.h>
#include <string_view>

namespace bj {
using namespace vm;
using namespace portraits;
namespace {

// Keep these labels separate: a name alone is not a ready texture.
const char* CacheLabel(CacheResult result) {
    switch (result) {
    case CacheResult::NoName: return "no_name";
    case CacheResult::EmptyName: return "empty_name";
    case CacheResult::InvalidName: return "invalid_name";
    case CacheResult::NotReady: return "name_not_ready";
    case CacheResult::Ready: return "ready";
    }
    return "unknown";
}

// Log only cache milestones and changes, not a line on every poll.
void ReportCache(const Files& log, const CardLayout& game, int thread, const char* status,
                 int seat, DeferredPortraitTicket ticket, const CacheTexture* texture = nullptr,
                 std::uint64_t elapsed = 0, unsigned probes = 0) {
    auto message = std::string("card_portrait table=") + game.label + " status=" + status +
        " thread=" + std::to_string(thread) + " seat=" + std::to_string(seat) +
        " ped=" + std::to_string(ticket.actor) + " write=" + std::to_string(ticket.epoch) +
        " cache=" + std::to_string(ticket.cache_type);
    if (texture) message += std::string(" result=") + CacheLabel(texture->result) +
        (texture->name.empty() ? "" : " texture=" + texture->name);
    if (elapsed || probes) message += " wait_ms=" + std::to_string(elapsed) + " probes=" + std::to_string(probes);
    log.Log(message);
}

// Only a completed, cleaned-up exposure can leave the shared stock camera safely.
bool CompletedExposure(std::uintptr_t manager, int seat, int count) {
    if (Local(manager, kState) != kWaitForTexture || seat < 0 || seat >= count ||
        Local(manager, kCapturing) || Local(manager, kUploadPending) || !Local(manager, kNativeComplete)) return false;
    const auto clone = Local(manager, kClone);
    return (!clone || !ENTITY::DOES_ENTITY_EXIST(clone)) &&
        (Local(manager, kQueued) & (1 << seat)) && !(Local(manager, kReady) & (1 << seat));
}

}  // namespace

// Read the same offline slot and validity check that short_update uses in state 6.
CacheTexture portraits::ReadCacheTexture(int index, int cache_type) {
    const auto* name = NETWORK::_REQUEST_PEDSHOT_TEXTURE_LOCAL_BACKUP_DOWNLOAD(index, cache_type);
    if (!name) return {CacheResult::NoName, {}};
    if (!*name) return {CacheResult::EmptyName, {}};
    for (std::size_t size = 1; size < 64; ++size) {
        if (name[size]) continue;
        std::string texture(name, size);
        if (texture == "avatar_generic" || !MatchesPhotoIndex(texture, index))
            return {CacheResult::InvalidName, std::move(texture)};
        const auto result = NETWORK::_TEXTURE_DOWNLOAD_TEXTURE_NAME_IS_VALID(texture.c_str())
            ? CacheResult::Ready : CacheResult::NotReady;
        return {result, std::move(texture)};
    }
    return {CacheResult::InvalidName, {}};
}

// Detach a slow disk-to-texture read without discarding the accepted portrait write.
bool CardPortraits::DetachCacheWait(std::uintptr_t manager, const Files& log, std::uint64_t now) {
    const auto& game = kTableLayout;
    const auto seat = Local(manager, kSelected);
    if (!CompletedExposure(manager, seat, game.count)) {
        wait_gate_.Reset();
        return false;
    }
    const auto& shot = accepted_[seat];
    const auto actor = Local(manager, kQueueActors + 1 + seat);
    const DeferredPortraitTicket ticket{actor, shot.epoch, Local(manager, kCacheType)};
    if (!shot.verified || shot.actor != actor || !wait_gate_.Due(seat, ticket, now)) {
        if (!shot.verified || shot.actor != actor) wait_gate_.Reset();
        return false;
    }
    const auto texture = ReadCacheTexture(CacheIndex(seat, ticket.cache_type), ticket.cache_type);
    if (texture.result == CacheResult::Ready) return false; // Stock can complete this itself.
    deferred_[seat].Start(ticket, now);
    deferred_result_[seat] = texture.result;
    SetLocal(manager, kQueued, Local(manager, kQueued) & ~(1 << seat));
    SetLocal(manager, kSelected, -1);
    SetLocal(manager, kState, kIdle);
    wait_gate_.Reset();
    ReportCache(log, game, id_, "cache_deferred", seat, ticket, &texture);
    return true;
}

// Resolve only the matching write; return the verified name directly to this seat's HUD refresh.
std::string CardPortraits::PollDeferredCache(std::uintptr_t manager, const CardLayout& game, int seat,
                                              const Row& row, const Files& log, std::uint64_t now) {
    auto& pending = deferred_[seat];
    const auto ticket = pending.Ticket();
    if (!ticket.actor) return {};
    const auto bit = 1 << seat;
    auto& shot = accepted_[seat];
    const DeferredSeat live{row.actor, Local(manager, kQueueActors + 1 + seat),
                            (Local(manager, kQueued) & bit) != 0, (Local(manager, kReady) & bit) != 0};
    const auto age = pending.Age(now);
    const auto previous = pending.Probes();
    const auto action = pending.Poll({shot.actor, shot.epoch, Local(manager, kCacheType)}, live, now);
    if (action == DeferredPortraitAction::None) return {};
    if (action == DeferredPortraitAction::Stale) {
        ReportCache(log, game, id_, "cache_late_stale", seat, ticket, nullptr, age, previous);
        return {};
    }
    auto texture = ReadCacheTexture(CacheIndex(seat, ticket.cache_type), ticket.cache_type);
    const auto probes = pending.Probes();
    if (texture.result == CacheResult::Ready) {
        SetLocal(manager, kQueued, Local(manager, kQueued) | bit);
        SetLocal(manager, kReady, Local(manager, kReady) | bit);
        shot.ready_reported = true;
        pending.Clear();
        ReportCache(log, game, id_, "cache_late_ready", seat, ticket, &texture, age, probes);
        return std::move(texture.name);
    }
    if (deferred_result_[seat] != texture.result) {
        deferred_result_[seat] = texture.result;
        ReportCache(log, game, id_, "cache_late_progress", seat, ticket, &texture, age, probes);
    } else if (probes == 8 || probes == 16 || probes % 60 == 0) {
        ReportCache(log, game, id_, "cache_still_waiting", seat, ticket, &texture, age, probes);
    }
    return {};
}

// Share the stock verification read with the HUD instead of requesting the same name twice.
std::string CardPortraits::ReportReady(std::uintptr_t manager, int seat, const Files& log) {
    auto& shot = accepted_[seat];
    if (!shot.epoch || shot.ready_reported || !(Local(manager, kReady) & (1 << seat)) ||
        Local(manager, kQueueActors + 1 + seat) != shot.actor) return {};
    const DeferredPortraitTicket ticket{shot.actor, shot.epoch, Local(manager, kCacheType)};
    auto texture = ReadCacheTexture(CacheIndex(seat, ticket.cache_type), ticket.cache_type);
    shot.ready_reported = true;
    ReportCache(log, kTableLayout, id_, "cache_stock_ready", seat, ticket, &texture);
    return texture.result == CacheResult::Ready ? std::move(texture.name) : std::string{};
}

}  // namespace bj
