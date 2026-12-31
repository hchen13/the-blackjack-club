#pragma once

#include <cstdint>

namespace bj::portraits {

// A seat's cache wait belongs to one accepted photo, not just its reusable slot.
struct DeferredPortraitTicket {
    int actor{};
    unsigned epoch{};
    int cache_type{};

    // Reject cache results after the seat, write, or storage context has changed.
    bool operator==(const DeferredPortraitTicket&) const = default;
};

enum class DeferredPortraitAction { None, Probe, Stale };

// The scene can temporarily hide a seat while the stock queue keeps its actor.
struct DeferredSeat {
    int actor{};
    int slot_actor{};
    bool queued{};
    bool ready{};
};

// Let the original script complete fast downloads before detaching a verified slow write.
class CacheWaitGate {
public:
    // Advance only while the same accepted write owns the safely cleaned-up stock camera.
    [[nodiscard]] bool Due(int seat, DeferredPortraitTicket ticket, std::uint64_t now) {
        if (seat < 0 || ticket.actor <= 0 || !ticket.epoch) {
            Reset();
            return false;
        }
        if (seat != seat_ || ticket != ticket_) {
            seat_ = seat;
            ticket_ = ticket;
            since_ = now;
            return false;
        }
        return now - since_ >= kGraceMs;
    }

    // Drop elapsed time after a completion, capture transition, or table exit.
    void Reset() { *this = {}; }

private:
    static constexpr std::uint64_t kGraceMs = 750;
    int seat_{-1};
    DeferredPortraitTicket ticket_;
    std::uint64_t since_{};
};

// A slow cache read must not keep the shared stock camera occupied.
class DeferredPortraitWait {
public:
    // A new exposure replaces the previous work for this slot.
    void Start(DeferredPortraitTicket ticket, std::uint64_t now) {
        ticket_ = ticket;
        started_ = now;
        next_probe_ = now + kProbeMs;
        probes_ = 0;
    }

    // Expose the actor and write identity so the caller can verify the live seat.
    [[nodiscard]] DeferredPortraitTicket Ticket() const { return ticket_; }

    // Keep both HUD retry paths off the camera while this actor is waiting for a read.
    [[nodiscard]] bool WaitingFor(int actor) const { return actor > 0 && actor == ticket_.actor; }

    // Report actual cache calls rather than the number of monitor ticks.
    [[nodiscard]] unsigned Probes() const { return probes_; }

    // Track wall time across hands and hidden HUD rows without logging every poll.
    [[nodiscard]] std::uint64_t Age(std::uint64_t now) const { return now - started_; }

    // Back off without expiring; a missing HUD actor or a native requeue cannot authorize a write.
    [[nodiscard]] DeferredPortraitAction Poll(DeferredPortraitTicket current, DeferredSeat seat,
                                               std::uint64_t now) {
        if (!ticket_.actor) return DeferredPortraitAction::None;
        if (ticket_ != current || seat.slot_actor != ticket_.actor ||
            (seat.actor > 0 && seat.actor != ticket_.actor) || (seat.queued && seat.ready)) {
            Clear();
            return DeferredPortraitAction::Stale;
        }
        if (!seat.actor || seat.queued || seat.ready || now < next_probe_) return DeferredPortraitAction::None;
        next_probe_ = now + (Age(now) < kFastWindowMs ? kProbeMs : kSlowProbeMs);
        ++probes_;
        return DeferredPortraitAction::Probe;
    }

    // Stop checking after success or when the table context ends.
    void Clear() { *this = {}; }

private:
    static constexpr std::uint64_t kProbeMs = 250;
    static constexpr std::uint64_t kFastWindowMs = 2000;
    static constexpr std::uint64_t kSlowProbeMs = 1000;
    DeferredPortraitTicket ticket_;
    std::uint64_t started_{};
    std::uint64_t next_probe_{};
    unsigned probes_{};
};

}  // namespace bj::portraits
