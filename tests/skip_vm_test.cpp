#include "skip_vm.h"
#include "game/skip/presentation.h"

namespace bj::tests {
using namespace skip;

struct Demo {
    Fixture fixture;
    SkipImage image;
    vm::ScriptProgram program{};
    Cells g = fixture.game;
    Continuation bridge;

    Demo() {
        fixture.Open(1);
        fixture.Guest(0, 300);
        image.Setup(program, g);
        g.Set(dealerPed, 111);
        g.Set(stage, 2); g.Set(step, 5); g.Set(accepted, 1);
    }

    void Motion(int phase, int s, int action, int motion, int n = 2) {
        g.Set(stage, phase); g.Set(step, s);
        g.Set(command, action); g.Set(subcommand, motion);
        g.Set(watched, action); g.Set(signals, 0); g.Set(consumed, 0); g.Set(dealerPed + 26, 1);
        g.Set(dealerPed + 33, n); g.Set(shown + dealer + cardCount, n);
        g.Set(dealerPed + 29, 101);
    }

    SkipVM Play(Leg leg, bool models = true) {
        auto backup = image.memory;
        const int p = g[stage], original = g[Dispatch(p)];
        const auto cut = Presentation(g, Frame::Read(g), leg);
        CHECK(cut.phase == p && !bridge.Check(&program, g));
        CHECK(bridge.Arm(&program, g, cut) && bridge.Pending());
        CHECK(g[Dispatch(p)] == original && !bridge.Arm(&program, g, cut));
        const auto previous = fixture.memory;
        SkipVM sim{g, models};
        CHECK(sim.Run(image) == (models ? 3 : 2));
        CHECK(sim.forwarded && bridge.Release(g) == (models ? Receipt::Applied : Receipt::Loading));
        CHECK(!g[1478]);
        CHECK(backup == image.memory && !bridge.Pending() && g[Dispatch(p)] == original);
        CHECK(!g[omit]);
        // No state published to the engine or the displayed hand by a presentation cut.
        for (int i = shown; i < stage; ++i) CHECK(previous[i] == fixture.memory[i]);
        return sim;
    }
};

void Dealer() {
    Demo d;
    const auto g = d.g;
    for (int count = 2; count <= 11; ++count) {
        for (int motion : {12,13,14}) {
            d.Motion(8, motion == 12 ? 13 : 22, 12, motion, count);
            g.Set(hud + 201, motion == 12 ? 0 : 24);
            const auto loading = d.Play(Leg::ToDecision, false);
            CHECK(!loading.posted && !loading.ended && !loading.removed);
            const auto cut = d.Play(Leg::ToDecision);
            CHECK(cut.posted == 4097 && cut.cards == count && cut.ended && !cut.rebuilt && !cut.updated);
            CHECK(g[command] == 12 && g[subcommand] == 13 && g[dealerPed + 53] == count);
            CHECK(!Presentation(g, Frame::Read(g), Leg::ToDecision).phase);
            g.Set(step, 14); g.Set(hud + 201, 27);
            CHECK(!Presentation(g, Frame::Read(g), Leg::ToDecision).phase);
            const auto collect = d.Play(Leg::ToBet);
            CHECK(collect.updated && collect.rebuilt && !collect.posted && !collect.cards && collect.facing == 4);
        }
    }
    for (int id : {10,11,12,13}) {
        d.Motion(5, 12, 10, 10);
        g.Set(hud + 201, 9);
        const auto cut = d.Play(Leg::ToDecision);
        CHECK(cut.cards == 2 && cut.posted == 1 && g[subcommand] == 11 && g[command] == 10);
        CHECK(!Presentation(g, Frame::Read(g), Leg::ToDecision).phase);
        g.Set(hud + 201, id); g.Set(consumed, 1);
        const auto paid = d.Play(Leg::ToBet);
        CHECK(paid.updated && paid.rebuilt && !paid.posted && g[consumed] == 1);
    }
}

void Opening() {
    Demo d;
    auto g = d.g;
    g.Set(PedSlot(0) + 6, 8);
    g.Set(PedSlot(1) + 6, 8);
    d.Motion(2, 5, 5, 1, 0);
    auto cut = d.Play(Leg::ToDecision);
    CHECK(cut.resets == 3 && cut.updated && cut.rebuilt);
    d.Motion(3, 8, 6, 7, 1);
    cut = d.Play(Leg::ToDecision);
    CHECK(cut.updated && cut.rebuilt && cut.cards == 0);
    d.Motion(6, 12, 11, 22, 1);
    cut = d.Play(Leg::ToDecision);
    CHECK(cut.updated && cut.posted == 1);
    // Largest non-reveal continuation, including all four seated gestures,
    // an insurance result and a different seat's blackjack reaction.
    for (int i = 0; i < kSeats; ++i) {
        g.Set(shown + Seat(i), i); g.Set(PedSlot(i), 400+i);
        g.Set(PedSlot(i)+6, 8);
    }
    g.Set(dealerPed+31, 4);
    d.Motion(6, 12, 11, 22, 1);
    cut = d.Play(Leg::ToDecision);
    CHECK(cut.updated && cut.resets == 15 && cut.posted == 7 && cut.rebuilt);
    g.Set(dealerPed+31, 0);
    for (int type : {7,8,9}) {
        g.Set(shown, 0);
        d.Motion(7, 22, type, 7, 1);
        cut = d.Play(Leg::ToDecision);
        CHECK(cut.updated && cut.rebuilt && !cut.cards);
    }
    g.Set(shown, 1);
    CHECK(!Presentation(g, Frame::Read(g), Leg::ToDecision).phase);
    d.Motion(9, 12, 13, 36);
    CHECK(d.Play(Leg::ToBet).discarded);
    g.Set(stage, 2); g.Set(step, 5);
    CHECK(!Presentation(g, Frame::Read(g), Leg::ToBet).phase);
}

// Recorded starting states of all 18 requests in the 21:06–21:09
// Rhodes session. Other fields (including model readiness) are simulated.
void FieldStarts() {
    constexpr struct Start { int phase, step, actor, toast, sceneId, action, sub, issued, read; } starts[]{
        {3,6,-1,5,-1,15,0,0,0}, // 06:26
        {3,8,-1,5,55,6,7,0,0}, // 06:32
        {6,12,-1,9,56,11,22,0,0}, // 06:35
        {7,17,3,0,-1,3,2,0,0}, // 07:24
        {8,14,3,26,60,12,18,20481,16384}, // 07:32
        {8,14,3,26,61,12,19,86017,81920}, // 07:36
        {3,6,-1,0,-1,15,0,0,0}, // 07:48
        {3,8,-1,0,63,6,7,0,0}, // 07:51
        {3,8,-1,0,63,6,7,0,0}, // 07:54
        {6,12,-1,9,64,11,22,0,0}, // 07:56
        {6,12,-1,9,64,11,22,0,0}, // 07:58
        {7,34,3,0,66,9,18,0,0}, // 08:08
        {7,34,3,0,67,9,19,0,0}, // 08:10
        {8,13,3,0,68,12,13,0,0}, // 08:13
        {8,14,3,25,68,12,15,4097,0}, // 08:15
        {8,14,3,25,70,12,19,20481,0}, // 08:18
        {8,14,3,25,71,12,36,20481,0}, // 08:21
        {2,5,-1,3,-1,15,0,0,0}, // 08:37
    };
    static_assert(std::size(starts) == 18);
    unsigned decisions{}, collections{};
    for (const auto& s : starts) {
        Demo d;
        const auto g = d.g;
        d.Motion(s.phase,s.step,s.action,s.sub);
        g.Set(shown,s.actor); g.Set(hud+201,s.toast);
        g.Set(dealerPed+29,s.sceneId); g.Set(signals,s.issued); g.Set(consumed,s.read);
        g.Set(accepted,s.phase == 2);
        const bool collect = s.phase == 8 && s.step == 14;
        const auto f = Frame::Read(g);
        CHECK((f.Eligible() == Window::Collection) == collect && f.Eligible() != Window::None);
        if (collect) {
            CHECK(f.PayoutStarted(g) && f.Destination(Leg::ToDecision) == Node::Result);
            ++collections;
        } else ++decisions;
        const auto vm = d.Play(collect ? Leg::ToBet : Leg::ToDecision);
        if (s.action == 12 && !collect) CHECK(vm.posted == 4097 && !vm.rebuilt);
        else CHECK(vm.updated);
        CHECK(g[consumed] == s.read && (g[signals] & s.issued) == s.issued);
    }
    CHECK(decisions == 13 && collections == 5);
}

void SeatChanges() {
    Demo d;
    const auto g = d.g;
    const auto stable = [&] { return Stable(g, Frame::Read(g)); };
    constexpr int guest = 3, p = PedSlot(guest), row = shown + Seat(guest);
    d.Motion(7, 17, 3, 2);
    g.Set(shown, 0);
    g.Set(row, guest); g.Set(p, 333);
    g.Set(p + 6, 3); g.Set(SeatTransition(guest), 1);
    CHECK(stable() && Frame::Read(g).Protected(guest));
    CHECK(d.Play(Leg::ToDecision).updated);
    CHECK(g[p+6] == 3 && g[SeatTransition(guest)] == 1);
    g.Set(p+6, 8);
    CHECK(d.Play(Leg::ToDecision).resets == 0);
    g.Set(shown, guest); CHECK(!stable()); g.Set(shown, 0);
    for (int stake : {handCount, betCount}) {
        g.Set(row + stake, 1); CHECK(!stable()); g.Set(row + stake, 0);
    }
    g.Set(SeatTransition(guest), 2);
    g.Set(p+6, 17);
    CHECK(stable() && Frame::Read(g).Protected(guest));
    g.Set(SeatTransition(guest), 3);
    CHECK(!stable());
    g.Set(SeatTransition(guest), 0);
    for (int motion : {-1, 0, 19}) {
        g.Set(p+6, motion); CHECK(!stable());
    }
    g.Set(p+6, 1);
    g.Set(SeatTransition(guest), 1);
    d.Motion(2, 5, 5, 0);
    g.Set(timers+1+3*guest, 1); g.Set(timers+2+3*guest, std::bit_cast<int>(102.f));
    Delays delays;
    delays.Apply(g, Frame::Read(g), 100.f);
    CHECK(delays.Count() == 0 && g.Real(timers+2+3*guest) == 102.f);
}

void EntryTimer() {
    Demo d;
    const auto g = d.g;
    constexpr int guest = 3, p = PedSlot(guest), row = shown + Seat(guest);
    constexpr int t = p+11, bet = timers+1+3*guest;
    g.Set(row, guest); g.Set(p, 335); g.Set(p+1, 1);
    g.Set(p+6, 3); g.Set(p+7, 4); g.Set(p+36, 1); g.Set(p+38, 1);
    g.Set(t, 1); g.Set(t+1, std::bit_cast<int>(99.f));
    g.Set(bet, 1); g.Set(bet+1, std::bit_cast<int>(103.f));
    Delays delays;
    const auto apply = [&] { delays.Apply(g, Frame::Read(g), 100.f); };
    const auto skip = [&](int index, int value) {
        const int original = g[index];
        g.Set(index, value);
        const auto before = d.fixture.memory;
        apply();
        CHECK(!delays.Count() && !delays.Entries());
        delays.Restore(g);
        CHECK(before == d.fixture.memory);
        g.Set(index, original);
    };
    skip(p, 0); skip(p+1, 0); skip(row, -1);
    skip(p+7, 1); skip(p+7, 3); skip(p+7, 5); skip(p+7, 6);
    skip(p+36, 2); skip(p+37, 1); skip(p+38, 0);
    skip(SeatTransition(guest), 1); skip(SeatTransition(guest), 2);
    skip(row+handCount, 1); skip(row+betCount, 1);
    skip(accepted, 0); skip(hud+253, 1); skip(stage, 3); skip(step, 0);
    skip(t, 0); skip(t, 3); skip(t+1, std::bit_cast<int>(77.f));
    g.Set(human, guest); skip(player, guest); g.Set(human, 1);

    const auto original = d.fixture.memory;
    apply();
    CHECK(delays.Count() == 1 && delays.Entries() == 8);
    CHECK(g.Real(t+1) < 80.f && g.Real(bet+1) == 103.f);
    delays.Restore(g);
    CHECK(original == d.fixture.memory);
    apply(); g.Set(stage, 3); delays.Restore(g);
    CHECK(g.Real(t+1) == 99.f);
    g.Set(stage, 2); apply(); g.Set(t+1, std::bit_cast<int>(100.f)); delays.Restore(g);
    CHECK(g.Real(t+1) == 100.f);
    apply(); const int applied = g[t+1];
    g.Set(p, 336); delays.Restore(g);
    CHECK(g[t+1] == applied && g.Real(bet+1) == 103.f);
}

void Integrity() {
    Demo d;
    auto& img = d.image;
    const auto g = d.g;
    auto ok = [&] { return d.bridge.Check(&d.program, g) == nullptr; };
    CHECK(ok());
    for (int index : {0x752,0x7ca,0x2108,0xaff5,0xb152,0x173c,0x1950,0x1b02f,0x20a76,0x7464,0x100f9}) {
        img.memory[index] ^= 0x20;
        CHECK(!ok());
        img.memory[index] ^= 0x20;
        CHECK(ok());
    }
    for (int slot : {1477,1478,1480,1486,1777,2870,3031,3044}) {
        g.Set(slot, g[slot] ^ 1);
        CHECK(!ok());
        g.Set(slot, g[slot] ^ 1);
        CHECK(ok());
    }
    for (int index : {0,1,8}) {
        const auto* page = img.pages[index]; img.pages[index] = nullptr;
        CHECK(!ok());
        img.pages[index] = page;
    }
    const auto stable = [&] { return Stable(g, Frame::Read(g)); };
    for (int slot : {base+1475, base+1533, SeatTransition(1)}) {
        g.Set(slot, 1); CHECK(!stable()); g.Set(slot, 0);
    }
    g.Set(shown + Seat(0) + handCount, 1);
    for (int motion : {3,17,18}) {
        g.Set(PedSlot(0)+6, motion);
        CHECK(!stable());
    }
    g.Set(PedSlot(0)+6, 1);
    CHECK(stable());
    d.Motion(8, 13, 12, 12, 3);
    for (int count : {0,1,4,12}) {
        g.Set(shown + dealer + cardCount, count);
        CHECK(!Presentation(g, Frame::Read(g), Leg::ToDecision).phase);
    }
    g.Set(shown + dealer + cardCount, 3);
    const auto cut = Presentation(g, Frame::Read(g), Leg::ToDecision);
    const auto snapshot = img.memory;
    CHECK(d.bridge.Arm(&d.program, g, cut));
    CHECK(d.bridge.Release(g) == Receipt::Missing && g[Dispatch(8)] == 0x7464 && snapshot == img.memory);
    // A competing script user gets to keep an independently changed callback.
    CHECK(d.bridge.Arm(&d.program, g, cut));
    g.Set(Dispatch(8), 9087);
    CHECK(d.bridge.Release(g) == Receipt::Missing && g[Dispatch(8)] == 9087 && snapshot == img.memory);
    g.Set(Dispatch(8), 0x7464);
    // Arriving naturally at a new motion during the same tick must yield, not dispatch twice.
    for (int changed : {command,signals}) {
        CHECK(d.bridge.Arm(&d.program, g, cut));
        const int previous = g[changed];
        g.Set(changed, changed == signals ? 4096 : 1);
        SkipVM sim{g}; CHECK(sim.Run(img) == 1 && sim.forwarded && !sim.posted && !sim.ended);
        CHECK(d.bridge.Release(g) == Receipt::Changed);
        g.Set(changed, previous);
    }
    // A foreign write must not be overwritten by cleanup.
    CHECK(d.bridge.Arm(&d.program, g, cut));
    img.memory[0x2108] = 0x11;
    CHECK(d.bridge.Release(g) == Receipt::Conflict && img.memory[0x2108] == 0x11);
    CHECK(std::equal(img.memory.begin()+0x18bb, img.memory.begin()+0x1958, snapshot.begin()+0x18bb));
    img.memory = snapshot;
    CHECK(d.bridge.Arm(&d.program, g, cut));
    img.memory[0x18bb] = 0x21;
    CHECK(d.bridge.Release(g) == Receipt::Conflict && img.memory[0x18bb] == 0x21);
    CHECK(img.memory[0x2108] == 0xf5 && img.memory[0x2109] == 0xaf);
}
} // namespace bj::tests

int main() {
    try {
        bj::tests::Opening();
        bj::tests::Dealer();
        bj::tests::FieldStarts();
        bj::tests::SeatChanges();
        bj::tests::EntryTimer();
        bj::tests::Integrity();
        std::cout << "Presentation VM checks passed " << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
