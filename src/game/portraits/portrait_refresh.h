#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace bj::portraits {

constexpr int kMaxSeats = 6;

// A shared cache belongs to this table only at its vanilla capture origin.
inline bool StageMatches(const std::array<float, 3>& stage, const std::array<float, 3>& table) {
    return std::abs(stage[0] - table[0]) < 0.03f && std::abs(stage[1] - table[1]) < 0.03f &&
        std::abs(stage[2] + 2.0f - table[2]) < 0.03f;
}

// A row is eligible only when the table has associated it with a live actor.
struct Row {
    int actor{};
    std::uint32_t dictionary{};
    std::uint32_t texture{};
    bool visible{};
};

struct Capture {
    int actor{};
    bool requested{};
    bool ready{};
    unsigned epoch{};
};

enum class Change { None, Queue, Bind, Clear, Verified, Restore };

// Identify both ends of the stock clone operation: a ped model does not identify a face.
struct PhotoSubject {
    int seat{-1};
    int actor{};
    int clone{};
    // Match the precise capture lineage across graphics and cache calls.
    bool operator==(const PhotoSubject&) const = default;
};

enum class WriteAction { Stock, Retake, Replace, Discard };

// Track only the in-flight stock camera and one render retry for each seated actor.
class CaptureGuard {
public:
    // Preserve the exact original actor before the queue can be changed by a replacement.
    void Cloned(PhotoSubject photo) {
        cloned_ = photo;
        generated_ = {};
    }
    // Store the native result without treating success as proof of visible pixels.
    void Generated(PhotoSubject photo, bool ok) {
        generated_ = photo;
        ok_ = ok;
    }
    // Find the observed source of this exact clone, or zero if no clone record matched.
    int Source(PhotoSubject photo) const {
        return cloned_.seat == photo.seat && cloned_.clone == photo.clone ? cloned_.actor : 0;
    }
    // Only suppress writes with a positive source mismatch or an observed generation failure.
    WriteAction BeforeWrite(PhotoSubject photo) {
        if (photo.seat < 0 || photo.seat >= kMaxSeats || !photo.actor || !photo.clone)
            return WriteAction::Stock;
        const auto source = Source(photo);
        if (source && source != photo.actor) return WriteAction::Replace;
        if (photo != generated_) return WriteAction::Stock;
        auto& failure = failures_[photo.seat];
        if (ok_) {
            failure = {};
            return WriteAction::Stock;
        }
        if (failure.actor != photo.actor) failure = {photo.actor, false};
        if (failure.retried) return WriteAction::Discard;
        failure.retried = true;
        return WriteAction::Retake;
    }
    // Prevent a rejected actor from being queued forever by the HUD repair loop.
    void Block(PhotoSubject photo) { blocked_[photo.seat] = photo.actor; }
    // A delayed placeholder retry gets one exposure rather than another immediate render retry.
    void Rearm(int seat, int actor) {
        blocked_[seat] = 0;
        failures_[seat] = {actor, true};
    }
    // Unrelated seats and a new actor must remain eligible for a portrait.
    bool Blocked(int seat, int actor) const { return blocked_[seat] == actor && actor != 0; }
    // Reset only the in-flight association after a suppressed stock write.
    void ClearShot() { cloned_ = {}; generated_ = {}; }

private:
    struct FailedShot { int actor{}; bool retried{}; };
    PhotoSubject cloned_;
    PhotoSubject generated_;
    bool ok_{};
    std::array<FailedShot, kMaxSeats> failures_{};
    std::array<int, kMaxSeats> blocked_{};
};

// Remember the actual actor and strings, not just a slot or shared model hash.
class SeatPortrait {
public:
    // A thumbnail this mod previously installed can disappear even while its HUD strings remain unchanged.
    [[nodiscard]] const std::string* InstalledTexture(int actor) const {
        return actor > 0 && last_actor_ == actor && !last_texture_.empty() ? &last_texture_ : nullptr;
    }

    // Reconcile a visible row with the original camera's current subject.
    template<class Api>
    Change Refresh(Api& api, int seat, const Row& row, const Capture& capture, bool can_queue, bool fallback = false) {
        // The stock HUD briefly hides every row when populating another seat.
        if (!row.visible) { finished_ = false; return Change::None; }
        if (dictionary_ != row.dictionary || texture_ != row.texture || actor_ != row.actor) finished_ = false;
        dictionary_ = row.dictionary;
        texture_ = row.texture;
        actor_ = row.actor;
        if (!actor_) return HidePrevious(api, row);
        if (fallback && CanRestore(capture)) {
            const auto* prior = InstalledTexture(actor_);
            if (prior && api.ValidFields(row) && api.TextureValid(*prior)) {
                finished_ = true;
                return api.Show(row, *prior) ? Change::Restore : Change::Verified;
            }
        }
        if (capture.requested && capture.actor == actor_ && capture.ready) {
            const bool new_photo = capture.epoch && capture.epoch != last_epoch_;
            if ((finished_ && !new_photo && !fallback) || !api.ValidFields(row)) return Change::None;
            auto name = api.ReadyTexture(seat);
            if (name.empty()) return HidePrevious(api, row);
            // A fresh exposure can reuse the same native name, but a HUD redraw alone is not a new exposure.
            if (name == last_texture_) {
                if (last_actor_ != actor_ && HidePrevious(api, row) == Change::Clear) return Change::Clear;
                // Let a proven new exposure refresh the same name without a frame of generic art.
                if (new_photo) (void)api.HideIfCurrent(row, last_texture_);
            }
            const auto changed = api.Show(row, name);
            last_texture_ = std::move(name);
            last_actor_ = actor_;
            last_epoch_ = capture.epoch;
            finished_ = true;
            return changed ? Change::Bind : Change::Verified;
        }
        finished_ = false;
        const auto hidden = HidePrevious(api, row);
        if (can_queue && (!capture.requested || capture.actor != actor_) && api.Queue(seat, actor_))
            return Change::Queue;
        return hidden;
    }

private:
    // A detached write clears the request bit, but its slot may already belong to a different face.
    [[nodiscard]] bool CanRestore(const Capture& capture) const {
        const bool cleared = !capture.actor && !capture.requested && !capture.ready;
        return (cleared || capture.actor == actor_) && (!capture.epoch || capture.epoch == last_epoch_);
    }

    // Remove only our prior occupant's texture while the new actor is still waiting.
    template<class Api>
    Change HidePrevious(Api& api, const Row& row) {
        if (last_texture_.empty() || last_actor_ == actor_) return Change::None;
        if (!api.ValidFields(row)) return Change::None;
        const auto removed = api.HideIfCurrent(row, last_texture_);
        last_texture_.clear();
        last_epoch_ = 0;
        finished_ = false;
        return removed ? Change::Clear : Change::None;
    }

    int actor_{};
    int last_actor_{};
    std::uint32_t dictionary_{};
    std::uint32_t texture_{};
    std::string last_texture_;
    unsigned last_epoch_{};
    bool finished_{};
};

enum class CacheAction { None, Skip, ResumeOrphan };

// Release an unverified stuck cache request without repeating it ahead of the rest of the table.
class CacheRecovery {
public:
    // Resolve only known post-cleanup waits, leaving unrelated seat requests untouched.
    CacheAction Observe(int actor, bool waiting, bool may_reset, bool orphaned, std::uint64_t now) {
        if (actor > 0 && actor != actor_) {
            *this = {};
            actor_ = actor;
        }
        if (!waiting) {
            since_.reset();
            skipped_ = false;
            return CacheAction::None;
        }
        if (orphaned) return may_reset ? CacheAction::ResumeOrphan : CacheAction::None;
        if (actor <= 0 || skipped_) return CacheAction::None;
        if (!since_) since_ = now;
        if (!may_reset || now - *since_ < 2000) return CacheAction::None;
        skipped_ = true;
        return CacheAction::Skip;
    }

private:
    int actor_{};
    std::optional<std::uint64_t> since_;
    bool skipped_{};
};

// Recheck an unchanged row at low frequency, with per-occupant backoff for a genuinely missing image.
class PlaceholderRetry {
public:
    // Each new hand grants a fresh budget, but does not reset a running capture.
    void BeginRound(unsigned round) {
        if (round == round_) return;
        round_ = round;
        spent_ = 0;
        retry_after_ = 0;
    }

    // Hidden rows commonly occur during normal HUD updates; they are not evidence of a missing photo.
    bool Probe(int actor, bool visible, std::uint64_t now) {
        if (actor > 0 && actor != actor_) {
            *this = {};
            actor_ = actor;
        }
        if (actor <= 0 || !visible) {
            since_.reset();
            return false;
        }
        if (now < next_probe_) return false;
        next_probe_ = now + 750;
        return true;
    }

    // A persistent gap earns up to three attempts per round (or each 30s in blackjack).
    bool Observe(bool missing, std::uint64_t now, bool renew_on_time = false) {
        if (!missing) {
            since_.reset();
            return false;
        }
        if (renew_on_time && spent_ >= 3 && now >= retry_after_ + 30000) spent_ = 0;
        if (!since_) since_ = now;
        return spent_ < 3 && now >= retry_after_ && now - *since_ >= 750;
    }

    // Spend the budget only when the idle stock camera accepted the request.
    void Consume(std::uint64_t now) {
        ++spent_;
        retry_after_ = now + 750;
    }

private:
    int actor_{};
    unsigned spent_{}, round_{};
    std::uint64_t next_probe_{}, retry_after_{};
    std::optional<std::uint64_t> since_;
};

}  // namespace bj::portraits
