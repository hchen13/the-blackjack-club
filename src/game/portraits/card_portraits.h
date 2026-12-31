#pragma once

#include "portrait_refresh.h"
#include "deferred_portraits.h"

#include <array>
#include <cstdint>

namespace bj {
class Files;
namespace vm { struct NativeContext; }
namespace portraits { struct CardLayout; enum class CacheResult; }

// Own capture state for a single active Story Mode card table.
class CardPortraits {
public:
    // Refresh only while a supported table is running and report material transitions.
    void Poll(std::uintptr_t blackjack, unsigned round, const Files& log);
    // Track an active table before the stock camera processes even the first player.
    void TrackCaptureTable(std::uintptr_t blackjack);
    // Remember native handlers owned by short_update for rejected clone cleanup.
    void Configure(void (*remove)(void*), void (*belongs)(void*), bool owner, bool posters);
    // Remember which real actor the stock camera cloned, including randomized NPC faces.
    void ObserveCaptureClone(const vm::NativeContext& call);
    // Record the rendering result before vanilla ignores it and starts the local write.
    void ObserveCaptureResult(const vm::NativeContext& call);
    // Prevent a previously failed or stale clone from publishing in the current seat slot.
    [[nodiscard]] bool AllowCaptureWrite(vm::NativeContext& call, bool& verified);
    // Pin the true subject of a stock write until that slot is ready or replaced.
    void ObserveAcceptedWrite(const vm::NativeContext& call, bool isolated);
    // Only a matching live table or its stock camera can read an isolated portrait.
    [[nodiscard]] bool UseIsolatedPhoto(std::uintptr_t caller, std::uint32_t hash) const;
    // Resolve the physical photo name for the HUD, deferred reads and the native camera.
    [[nodiscard]] int CacheIndex(int seat, int cache_type) const;

private:
    struct CaptureTrace {
        const char* status{};
        const char* table{};
        portraits::PhotoSubject photo;
        int source{};
        int thread{};
        unsigned write{};
        bool isolated{};
        int camera_available{};
        std::array<float, 3> stage{};
    };

    // Resolve only known Story Mode portrait requests using verified table state.
    portraits::PhotoSubject CaptureSubject(std::uintptr_t manager, int expected_state,
                                           int* seated_actor = nullptr) const;
    // Defer capture records to the normal monitor instead of formatting inside the VM call.
    void RecordCapture(std::uintptr_t manager, portraits::PhotoSubject photo, const char* status);
    // Release the exact owned clone when no retry or later seat is guaranteed to clean it up.
    void CleanupRejectedClone(std::uintptr_t manager, portraits::PhotoSubject photo) const;
    // Drain capture diagnostics on the slow monitor cadence.
    void ReportCaptureEvents(const Files& log);
    // Release an orphaned or repeatedly stalled cache slot without dropping other portraits.
    [[nodiscard]] bool RecoverCache(std::uintptr_t manager, const Files& log, std::uint64_t now);
    // Yield the shared camera after a verified completed write that is slow to become readable.
    [[nodiscard]] bool DetachCacheWait(std::uintptr_t manager, const Files& log, std::uint64_t now);
    // Continue a completed write independently and publish it only for its current seated actor.
    [[nodiscard]] std::string PollDeferredCache(std::uintptr_t manager, const portraits::CardLayout& game,
                                                int seat, const portraits::Row& row, const Files& log, std::uint64_t now);
    // Record whether the stock reader made this exact exposure available without intervention.
    [[nodiscard]] std::string ReportReady(std::uintptr_t manager, int seat, const Files& log);

    struct RecordedWrite {
        int actor{};
        unsigned epoch{};
        bool verified{};
        bool ready_reported{};
        bool isolated{};
    };

    std::array<portraits::SeatPortrait, portraits::kMaxSeats> seats_{};
    std::array<portraits::CacheRecovery, portraits::kMaxSeats> attempts_{};
    std::array<portraits::PlaceholderRetry, portraits::kMaxSeats> placeholders_{};
    std::array<portraits::DeferredPortraitWait, portraits::kMaxSeats> deferred_{};
    std::array<portraits::CacheResult, portraits::kMaxSeats> deferred_result_{};
    std::array<int, portraits::kMaxSeats> missing_rows_{};
    portraits::CacheWaitGate wait_gate_;
    int next_retake_seat_{-1};
    std::uintptr_t thread_{};
    int id_{};
    std::uint32_t pending_{};
    std::uint64_t pending_since_{};
    bool stall_reported_{};
    std::uintptr_t capture_thread_{};
    int capture_id_{};
    bool isolate_posters_{};
    bool owns_camera_{};
    int last_status_{-1};
    portraits::CaptureGuard capture_guard_;
    portraits::PhotoSubject rejected_write_;
    std::uint64_t rejected_since_{};
    bool lineup_seen_{};
    std::array<int, portraits::kMaxSeats> visible_actors_{};
    std::array<RecordedWrite, portraits::kMaxSeats> accepted_{};
    unsigned write_epoch_{};
    void (*remove_clone_)(void*){};
    void (*owns_clone_)(void*){};
    std::array<CaptureTrace, 24> capture_traces_{};
    std::size_t capture_trace_count_{};
};
} // namespace bj
