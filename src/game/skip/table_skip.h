#pragma once
#include "core/files.h"
#include "game/bindings.h"
#include "presentation.h"

namespace bj {

class TableSkip {
public:
    void Update(layout::Cells game, const Frame& f, int expectedPlayer, const Bindings& bindings,
                const Files& files, bool trace, unsigned hand);
    void BeforeScene(layout::Cells game, const vm::ScriptProgram* program);
    void OnWait(layout::Cells game);
    void Abort(layout::Cells game, const Files& files, const char* reason);
    void Detach(layout::Cells game);
    bool Active() const { return state_ == State::Closing || Dark(); }
    bool Applying() const { return state_ == State::Dark; }
    bool Dark() const { return Applying() || state_ == State::Settling; }
    unsigned Request() const { return state_ == State::Idle ? 0 : id_; }
private:
    enum class State { Idle, Closing, Dark, Settling, Followup, WaitForDeal };
    enum class Notice { Off, Blocked, Unbound, Standing, Held, Pending, Suppressed, Ready };
    struct Tick {
        layout::Cells game;
        const Frame& frame;
        const Files& files;
        unsigned now;
        bool trace;
    };
    static std::string SeatInfo(layout::Cells game, const Frame& f);
    static bool Pressed(unsigned action);
    void Reset(layout::Cells game);
    void Show();
    void Hide();
    void Reveal();
    void ObserveReveal(const Files& files);
    bool Ready(const Tick& tick, const Bindings& bindings, bool collect);
    bool Tap(const Tick& tick);
    void Start(const Tick& tick, Leg leg, unsigned hand);
    void Advance(const Tick& tick, int player);
    void Arrive(const Tick& tick, Node destination);
    void Stop(const Tick& tick, const char* reason, bool failed = false);
    void Trace(const Files& files, unsigned now);
    void FinishScene(layout::Cells game, bool atWait);
    void Quiet(const Tick& tick);
    void TraceWait(const Tick& tick);

    struct Sample {
        int phase{}, step{}, actor{}, motion{}, sub{};
        int next{}, nextStep{}, nextMotion{}, nextSub{};
        unsigned timers{}, entryMask{};
        const char* outcome{};
    };
    struct Counters {
        unsigned controls{}, waits{}, fallback{}, arms{}, applied{}, changed{}, loading{}, missing{},
            timers{}, native{}, speeches{}, entryMask{};
    };
    State state_{State::Idle};
    Notice notice_{Notice::Off};
    int prompt_{};
    bool offered_{}, stockLabel_{}, preparingResult_{}, executing_{}, trace_{}, measuring_{}, waitLogged_{};
    unsigned started_{}, blackAt_{}, offeredAt_{}, resultAt_{}, clock_{}, id_{}, hand_{}, lastAdvance_{}, checkedAt_{};
    unsigned revealAt_{}, speechMask_{}, arrivedAt_{}, settleTicks_{};
    Node arrived_{Node::Waiting};
    unsigned long long wallStart_{};
    std::uintptr_t stack_{};
    Leg leg_{Leg::ToDecision};
    const char* failure_{};
    Counters counters_{};
    Sample current_{}, previous_{};
    std::array<Sample, 8> samples_{};
    unsigned count_{};
    Delays delays_;
    skip::Continuation bridge_;
};

} // namespace bj
