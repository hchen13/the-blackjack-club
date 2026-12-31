#include "check.h"
#include "game/cash/wallet.h"

namespace bj::tests {
using namespace cash;
namespace {
int money = -1, writes{};
std::uintptr_t entity = 300;
bool empty{};

// The mock native interface preserves argument/result aliasing and native item layouts.
std::uintptr_t Lookup(int ped) { return ped == 222 ? entity : 0; }
void Yes(void* ptr) { *static_cast<vm::NativeContext*>(ptr)->result = 1; }
void Done(void* ptr) { *static_cast<vm::NativeContext*>(ptr)->result = empty; }
void Player(void* ptr) { *static_cast<vm::NativeContext*>(ptr)->result = 100; }
void Final(void* ptr) { *static_cast<vm::NativeContext*>(ptr)->result = static_cast<unsigned>(-1511724297); }
void Get(void* ptr) {
    auto* n = static_cast<vm::NativeContext*>(ptr);
    CHECK(n->arguments[1] == 222);
    *reinterpret_cast<std::uint64_t*>(n->arguments[0]) = static_cast<unsigned>(money);
}
void Write(void* ptr) {
    auto* n = static_cast<vm::NativeContext*>(ptr);
    CHECK(n->arguments[0] == 222 && n->arguments[3] == 13);
    auto* item = reinterpret_cast<std::uint64_t*>(n->arguments[1]);
    CHECK(item[1] == 10 && item[2] == vm::Joaat("currency_cash") && item[12] == 10);
    money = static_cast<int>(item[13]);
    CHECK(money <= 65535);
    ++writes;
    *n->result = 1;
}
std::array<std::uint64_t, 36> Event(int cents) {
    std::array<std::uint64_t, 36> data{};
    data[0] = 2; data[1] = data[12] = 10;
    data[2] = vm::Joaat("currency_cash"); data[13] = cents;
    data[3] = 42; data[14] = 1;
    data[26] = 100; data[27] = 222;
    return data;
}
} // namespace

void TestCash() {
    Handlers h;
    h.write = Write; h.read = Get; h.male = Yes; h.flags = Yes; h.looted = Done;
    h.playerPed = Player; h.eventType = Final;
    Wallets w;
    w.Configure(&h, Lookup);
    Fixture f({Town::Blackwater, 100000, true});
    f.Open();
    f.Guest(1, f.norm);
    w.Refresh(f.table, f.game);
    CHECK(writes == 1 && money == 54000);
    f.Bet(1, 8, false);
    w.Refresh(f.table, f.game);
    CHECK(writes == 1);
    f.state.Set(Seat(1) + wager, 0);
    f.Finish();
    w.Refresh(f.table, f.game);
    CHECK(f.table.At(1).settled == 392 && writes == 1);
    auto data = Event(money);
    data[27] = 333;
    w.ReceiptEvent(0, data.data());
    CHECK(data[13] == 54000 && !w.receipts);
    data[27] = 222;
    w.End();
    w.ReceiptEvent(0, data.data());
    CHECK(w.receipts == 1 && data[13] == 98000 && data[14] == 1 && data[3] == 42);
    data[13] = 0;
    w.ReceiptEvent(0, data.data());
    CHECK(w.receipts == 1 && data[13] == 0);
    w.Refresh(f.table, f.game);
    CHECK(writes == 1);
    ++entity;
    w.Prune();
    CHECK(w.Empty());

    Fixture low;
    low.Open();
    low.Guest(1, low.norm);
    w.End();
    w.Refresh(low.table, low.game);
    CHECK(money == 2000);
    low.Bet(1, 8, false);
    low.state.Set(Seat(1) + wager, 0);
    low.Finish();
    w.Refresh(low.table, low.game);
    CHECK(money == 1960);
    // The game requests departure cash after a robbery. Do not recreate it.
    money = 0;
    const auto request = low.game.At(4050);
    request.Set(0, 1); request.Set(1, 10); request.Set(12, 10);
    request.Set(2, static_cast<int>(vm::Joaat("currency_cash")));
    std::uint64_t args[]{222, request.address, 536905469, 13, 2, 0};
    std::uint64_t result{};
    vm::NativeContext call{&result, 6, args};
    CHECK(w.Departure(low.table, low.game, call) && result == 1 && money == 0);
    args[0] = 100;
    CHECK(!w.Departure(low.table, low.game, call));
    data = Event(0);
    w.ReceiptEvent(0, data.data());
    CHECK(data[13] == 0);
    Claim bonus{222, 1, 100000, 54000, 0, entity};
    data = Event(59400);
    CHECK(Restore(bonus, data).forwarded == 110000);
    Claim invalid{222, 1, 100000, 54000, 0, entity};
    data[0] = 11;
    CHECK(Restore(invalid, data).forwarded == -1 && !invalid.taken);
    data = Event(0);
    CHECK(Restore(invalid, data).forwarded == 0 && invalid.taken && data[13] == 0);
    Claim missing{222, 1, 100000, 54000, 0, entity};
    data[2] = 5678;
    CHECK(Restore(missing, data).forwarded == 0 && missing.taken && data[0] == 2);
    Claim partial{222, 1, 100000, 54000, 0, entity};
    data = Event(50);
    CHECK(Restore(partial, data).forwarded == 50 && data[13] == 50);
}
} // namespace bj::tests
