#pragma once
#include "layout.h"

namespace bj {

enum class Window { None, Opening, Handoff, OtherSeats, Dealer, Collection };
enum class Leg { None, ToDecision, ToBet };
// A handoff may be traversed by a previous tap without accepting a new one.
struct Route {
    Leg leg{Leg::None};
    Window offer{Window::None};
};
enum class Node { Waiting, Bet, Insurance, Play, Rebuy, Result, OtherInput };
const char* Label(Node node);
struct Frame {
    int phase{}, step{}, actor{-1}, player{-1}, toast{};
    bool confirmed{}, choice{}, natural{}, paid{}, rebuyPrompt{}, betPrompt{}, playPrompt{};
    bool comparisonPending{}, handoff{};
    unsigned protectedSeats{}, blockingSeats{};
    bool Protected(int seat) const { return (protectedSeats & (1u << seat)) != 0; }
    bool ClosingPlayerHand() const { return phase == 7 && actor == player && (step == 4 || step == 3); }
    bool AwaitingBets() const { return phase == 2 && step == 5 && confirmed && !choice; }
    static Frame Read(layout::Cells game);
    Node Destination(Leg leg) const;
    bool PayoutStarted(layout::Cells game) const;
    Route Path() const;
    Window Eligible() const { return Path().offer; }
    bool Continues(Leg leg) const { return leg != Leg::None && Path().leg == leg; }
    bool Result() const;
};

// A single dark frame can release the script's pending presentation timers.
class Delays {
public:
    void Apply(layout::Cells game, const Frame& frame, float now);
    void Restore(layout::Cells game);
    int Count() const { return count_; }
    unsigned Entries() const { return entries_; }
    void Clear() { *this = {}; }
private:
    bool Shorten(layout::Cells game, int timer, int seat, float now, float elapsed);
    struct Edit { int timer{}, seat{}, ped{}, previous{}, applied{}; };
    std::array<Edit, kSeats + 1> edits_{};
    int count_{};
    unsigned entries_{};
    std::uintptr_t stack_{};
    int phase_{}, step_{};
};

} // namespace bj
