#include "check.h"

namespace bj::tests {

void TestSkip() {
    Fixture s;
    s.Open();
    s.Guest(1, s.norm);
    const auto g = s.game;
    g.Set(PedSlot(0)+6, 1);
    g.Set(PedSlot(1)+6, 1);
    const auto read = [&] { return Frame::Read(g).Eligible(); };
    g.Set(stage, 2); g.Set(step, 5);
    CHECK(read() == Window::None);
    g.Set(accepted, 1);
    CHECK(read() == Window::Opening);
    Delays timersTest;
    const int start = timers + 2;
    for (int n : {start, start + 3}) {
        g.Set(n - 1, 1);
        g.Set(n, std::bit_cast<int>(104.f));
    }
    timersTest.Apply(g, Frame::Read(g), 100.f);
    CHECK(g.Real(start) == 104.f && g.Real(start + 3) < 100.f && g.Real(start + 3) > 99.9f);
    timersTest.Restore(g);
    CHECK(g.Real(start + 3) == 104.f);
    timersTest.Apply(g, Frame::Read(g), 100.f);
    g.Set(start + 3, std::bit_cast<int>(103.f));
    timersTest.Restore(g);
    CHECK(g.Real(start + 3) == 103.f);
    g.Set(stage, 3); g.Set(step, 6); g.Set(hud + 201, 5);
    CHECK(read() == Window::Opening);
    g.Set(step, 8);
    CHECK(read() == Window::Opening);
    g.Set(hud + 274, 17);
    CHECK(read() == Window::None);
    g.Set(hud + 274, 0);
    CHECK(read() == Window::Opening);
    g.Set(stage, 4); g.Set(step, 19); g.Set(hud + 253, 1);
    CHECK(read() == Window::None);
    g.Set(hud + 253, 0);
    CHECK(read() == Window::Opening);
    g.Set(stage, 5); g.Set(step, 12);
    CHECK(read() == Window::Dealer);
    g.Set(watched, 10);
    g.Set(signals, 1);
    CHECK(read() == Window::Dealer);
    g.Set(consumed, 1);
    CHECK(read() == Window::Collection && !Frame::Read(g).Continues(Leg::ToDecision));
    g.Set(consumed, 0);
    for (int n : {10, 11, 12, 13}) {
        g.Set(hud + 201, n);
        CHECK(read() == Window::Collection && Frame::Read(g).Continues(Leg::ToBet));
    }
    g.Set(hud + 201, 0);
    g.Set(stage, 6); g.Set(step, 12);
    g.Set(shown + Seat(0) + handCount, 1);
    g.Set(shown + Seat(0) + hands + cardCount, 2);
    g.Set(shown + Seat(0) + hands + total, 21);
    g.Set(hud + 201, 16);
    g.Set(shown + Seat(1) + handCount, 1);
    CHECK(Frame::Read(g).Continues(Leg::ToDecision));
    g.Set(shown + Seat(1) + handCount, 0);
    CHECK(Frame::Read(g).Result() && read() == Window::Collection);
    g.Set(shown + Seat(0) + hands + total, 19);
    g.Set(hud + 201, 0);
    g.Set(stage, 7); g.Set(shown, 0);
    for (int hand = 0; hand <= 1; ++hand) {
        g.Set(shown + Seat(0) + handCount, 2);
        g.Set(shown + Seat(0) + handIndex, hand);
        for (int j = 0; j <= 41; ++j) {
            g.Set(step, j);
            const bool handoff = hand == 1 && (j == 3 || j == 4);
            CHECK(read() == (handoff ? Window::Handoff : Window::None));
        }
    }
    g.Set(shown + Seat(0) + handCount, 1);
    g.Set(shown + Seat(0) + handIndex, 0);
    g.Set(step, 36);
    CHECK(read() == Window::None && !Frame::Read(g).Continues(Leg::ToDecision));
    g.Set(PedSlot(0)+6, 13);
    CHECK(read() == Window::None);
    g.Set(step, 3);
    CHECK(read() == Window::Handoff);
    g.Set(hud+274, 5);
    CHECK(read() == Window::None);
    g.Set(hud+274, 0);
    g.Set(shown, 1); g.Set(step, 17);
    CHECK(read() == Window::OtherSeats);
    g.Set(PedSlot(0)+7, 1); g.Set(PedSlot(0)+37, 1);
    CHECK(read() == Window::OtherSeats);
    g.Set(stage, 8); g.Set(step, 11);
    CHECK(read() == Window::Dealer);
    g.Set(PedSlot(0)+6, 1);
    CHECK(read() == Window::Dealer);
    g.Set(stage, 7); g.Set(shown, 0); g.Set(step, 17);
    CHECK(read() == Window::None && Frame::Read(g).Continues(Leg::ToDecision));
    // A displayed three-card total can precede the double card on the table.
    g.Set(doubled, 1); g.Set(shown + Seat(0) + hands + cardCount, 3);
    g.Set(command, 7); g.Set(step, 25); g.Set(dealerPed+17, 1);
    CHECK(read() == Window::None);
    g.Set(step, 26); g.Set(dealerPed+17, 0);
    CHECK(read() == Window::None);
    g.Set(dealerPed+17, 1);
    CHECK(read() == Window::Handoff);
    g.Set(shown + Seat(0) + handCount, 2);
    CHECK(read() == Window::None);
    g.Set(shown + Seat(0) + handCount, 1);
    g.Set(step, 19); g.Set(hud+269, 1);
    CHECK(read() == Window::None);
    g.Set(hud+269, 0);
    CHECK(read() == Window::Handoff);
    g.Set(doubled, 0); g.Set(dealerPed+17, 0); g.Set(command, 1);
    g.Set(step, 34); g.Set(shown + Seat(0) + hands + total, 25);
    CHECK(read() == Window::Handoff);
    const auto hero = g.At(shown + Seat(0));
    for (int n : {1, 2}) {
        hero.Set(handCount, n); hero.Set(handIndex, n - 1);
        hero.Set(Hand(n - 1) + total, 25);
        for (int closing : {32, 33, 34}) {
            g.Set(step, closing); CHECK(read() == Window::Handoff);
            if (n == 2) {
                hero.Set(handIndex, 0);
                CHECK(read() == Window::None && !Frame::Read(g).Continues(Leg::ToDecision));
                hero.Set(handIndex, 1);
            }
        }
        for (int closing : {4, 3}) {
            g.Set(step, closing);
            for (int index : {-1, 0, 1, 2, 3}) {
                hero.Set(handIndex, index);
                const bool last = index == n - 1 || index == n;
                CHECK(read() == (last ? Window::Handoff : Window::None));
                CHECK(Frame::Read(g).Continues(Leg::ToDecision));
                g.Set(hud+269, 1);
                CHECK(read() == Window::None && !Frame::Read(g).Continues(Leg::ToDecision));
                CHECK(Frame::Read(g).Destination(Leg::ToDecision) == Node::Play);
                g.Set(hud+269, 0);
            }
            hero.Set(handCount, 0);
            CHECK(read() == Window::None && Frame::Read(g).Continues(Leg::ToDecision));
            hero.Set(handCount, n);
        }
        g.Set(step, 34); hero.Set(handIndex, n);
        CHECK(read() == Window::None);
    }
    hero.Set(handCount, 1); hero.Set(handIndex, 0);
    g.Set(shown + Seat(0) + hands + total, 19);
    CHECK(read() == Window::None);
    g.Set(step, 19);
    CHECK(Frame::Read(g).Continues(Leg::ToDecision));
    g.Set(hud + 269, 1);
    CHECK(!Frame::Read(g).Continues(Leg::ToDecision));
    CHECK(Frame::Read(g).Destination(Leg::ToDecision) == Node::Play);
    g.Set(hud + 269, 0);
    g.Set(shown, 1);
    CHECK(read() == Window::OtherSeats);
    for (int ui : {239, 253, 269, 274}) {
        g.Set(hud + ui, 1);
        CHECK(read() == Window::None);
        g.Set(hud + ui, 0);
    }
    g.Set(stage, 8); g.Set(step, 13);
    CHECK(read() == Window::Dealer);
    for (int id : {25, 26, 27}) {
        g.Set(hud + 201, id);
        CHECK(read() == Window::None);
    }
    g.Set(step, 22); g.Set(hud + 201, 24);
    CHECK(read() == Window::Dealer && Frame::Read(g).Continues(Leg::ToDecision));
    for (int j : {4, 9, 14}) {
        g.Set(step, j);
        CHECK(read() == Window::Collection && !Frame::Read(g).Continues(Leg::ToDecision));
    }
    g.Set(command,12);
    for (int motion : {12,13,14,15,18,19,36}) {
        g.Set(subcommand,motion);
        CHECK(Frame::Read(g).PayoutStarted(g) == (motion >= 15));
    }
    g.Set(command,1);
    g.Set(stage, 9);
    CHECK(read() == Window::Collection);
    g.Set(stage, 10);
    CHECK(read() == Window::None && Frame::Read(g).Continues(Leg::ToBet));
    for (int p : {0, 1}) { g.Set(stage, p); CHECK(read() == Window::None); }
    g.Set(stage, 2); g.Set(step, 5); g.Set(accepted, 0);
    CHECK(Frame::Read(g).Continues(Leg::ToBet));
    g.Set(hud + 253, 1);
    CHECK(Frame::Read(g).Destination(Leg::ToBet) == Node::Bet);
    CHECK(!Frame::Read(g).Continues(Leg::ToBet));
    g.Set(hud + 253, 0);
    g.Set(hud + 239, 1);
    CHECK(Frame::Read(g).Destination(Leg::ToBet) == Node::Rebuy);
    g.Set(hud + 239, 0);
    g.Set(stage, 7); g.Set(step, 21);
    g.Set(stage + 2, 1); g.Set(stage + 3, std::bit_cast<int>(100.f));
    timersTest.Apply(g, Frame::Read(g), 100.f);
    CHECK(g.Real(stage + 3) < 99.5f);
    timersTest.Restore(g);
    CHECK(g.Real(stage + 3) == 100.f);
    g.Set(shown, 0);
    timersTest.Apply(g, Frame::Read(g), 100.f);
    CHECK(g.Real(stage + 3) == 100.f);
}
} // namespace bj::tests
