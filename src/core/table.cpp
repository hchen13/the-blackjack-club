#include "table.h"

#include <algorithm>
#include <utility>

namespace bj {
using namespace layout;

// Preserve only the RNG stream and monotonically increasing occupant identifiers across sessions.
void Table::Reset() {
    terms_ = {};
    player_ = -1;
    originalUnits_ = finished_ = 0;
    seats_ = {};
    round_ = {};
    result_.reset();
}

// Entry is authorized only by an unmodified, matching stock payment.
bool Table::Begin(Cells game, Terms terms, int debit) {
    if (Armed() || !terms.Valid() || debit != terms.cents || game[price] != debit ||
        Saloons(game) != terms.town || !LayoutValid(game) || game[serial] != 0 ||
        game[unit] != NativeUnit(debit) || game[displayUnit] != game[unit]) return false;
    originalUnits_ = debit / game[unit];
    terms_ = terms;
    return true;
}

// Verify our price, identity and both representations of a chip on every subsequent operation.
bool Table::Matches(Cells game) const {
    return Active() && Saloons(game) == terms_.town && game[price] == terms_.cents &&
           game[human] == player_ && game[unit] == terms_.Unit() && game[displayUnit] == game[unit] &&
           game[minimum] == kMin && game[maximum] == kStack && game[rebuy] == kStack;
}

// The private engine and the outgoing state must agree. The dealer's hidden card is intentionally omitted.
bool Table::ValidUpdate(Cells game, Cells board) const {
    if (!LayoutValid(game) || !BoardValid(board) || game[serial] < finished_ ||
        game[engineStep] < 0 || game[engineStep] > 9) return false;
    const auto state = game.At(engine);
    for (int i = 0; i < kSeats; ++i) {
        const auto src = state.At(Seat(i)), dst = board.At(Seat(i));
        if (src[0] != dst[0]) return false;
        if (src[0] == -1) continue;
        for (int offset : {balance, insurance, handIndex, wager, wager + 1, betCount, handCount})
            if (src[offset] != dst[offset]) return false;
        if (!Plausible(src[balance]) || src[handCount] < 0 || src[handCount] > 2 ||
            src[betCount] < 0 || src[betCount] > 2) return false;
    }
    return true;
}

// The seat exists before its first state reaches the UI. Change scale and stack together.
bool Table::AcceptPlayer(Cells game, Cells board) {
    const int id = game[human];
    if (!ValidSeat(id) || game[price] != terms_.cents || Saloons(game) != terms_.town ||
        game[unit] != NativeUnit(terms_.cents) || game[displayUnit] != game[unit] ||
        game[minimum] != 2 || game[maximum] != 500 / game[unit] || game[rebuy] != originalUnits_ ||
        game[serial] != 0 || game[engineStep] != 0) return false;
    const auto row = board.At(Seat(id));
    if (row[0] != id || row[balance] != originalUnits_ || row[betCount] || row[handCount]) return false;
    for (int i = 0; i < kSeats; ++i)
        if (i != id && board[Seat(i)] != -1) return false;
    player_ = id;
    game.Set(unit, terms_.Unit());
    game.Set(displayUnit, terms_.Unit());
    game.Set(maximum, kStack);
    game.Set(rebuy, kStack);
    game.Set(engine + Seat(id) + balance, kStack);
    row.Set(balance, kStack);
    seats_[id].settled = kStack;
    seats_[id].generation = ++generation_;
    return true;
}

// Convert a new arrival exactly once. Leaving remains entirely under the game's control.
void Table::AcceptSeat(Cells state, Cells board, int i) {
    auto& person = seats_[i];
    if (board[Seat(i)] == -1) {
        person = {};
        return;
    }
    if (person.generation || i == player_) return;
    person.generation = ++generation_;
    const auto row = board.At(Seat(i));
    if (row[betCount] || row[handCount]) return;
    const int units = OpeningUnits(row[balance], originalUnits_);
    if (!units) return;
    row.Set(balance, units);
    state.Set(Seat(i) + balance, units);
    person.settled = units;
    person.gambler.type = PickStyle(random_);
}

// The native engine debits the opening wager, then publishes it before dealing.
// Rebalance that one debit and its matching bet before the snapshot is consumed.
void Table::FirstBet(Cells state, Cells board, int i, bool changeWagers) {
    auto& person = seats_[i];
    const auto row = board.At(Seat(i));
    if (person.wagered || person.settled < 0 || row[0] != i || row[betCount] != 1 ||
        row[handCount] != 0 || row[wager] <= 0 || row[wager] > kStack) return;
    person.wagered = true;
    if (i == player_ || !changeWagers || row[wager] > 4 * kMin || row[wager] % kMin) return;
    const int available = row[balance] + row[wager];
    if (available != person.settled) return;
    const int amount = person.gambler.Wager(random_, available, row[wager]);
    if (amount < kMin || amount == row[wager]) return;
    for (auto target : {row, state.At(Seat(i))}) {
        target.Set(balance, available - amount);
        target.Set(wager, amount);
    }
}

// The native serial increments after payouts or refunds, including the dealer-blackjack path.
void Table::Settle(Cells board, int sequence) {
    finished_ = sequence;
    round_.terms = terms_;
    round_.player = player_;
    round_.number = finished_;
    for (int i = 0; i < kSeats; ++i) {
        auto& person = seats_[i];
        if (board[Seat(i)] != i || person.settled < 0) continue;
        const int actual = board[Seat(i) + balance];
        if (round_.seats[i].opening) person.gambler.Result(actual - round_.seats[i].before);
        person.settled = actual;
        person.wagered = false;
    }
    if (round_.seats[player_].opening) result_ = round_;
    round_ = {};
}

// A frame may contain several messages. Only a verified 269-cell board can move money.
Change Table::Publish(Cells game, Cells packet, bool changeWagers) {
    if (!Armed() || packet[0] != messageType) return Change::Ignored;
    const auto state = game.At(engine), board = packet.At(1);
    if (!ValidUpdate(game, board)) return Change::Rejected;
    if (!Active()) return AcceptPlayer(game, board) ? Change::Opened : Change::Rejected;
    if (!Matches(game)) return Change::Rejected;
    for (int i = 0; i < kSeats; ++i) {
        AcceptSeat(state, board, i);
        if (board[Seat(i)] != i) continue;
        FirstBet(state, board, i, changeWagers);
        round_.Observe(board, i, seats_[i].gambler.type);
    }
    if (game[engineStep] == 0 && game[serial] > finished_) {
        round_.dealer.Read(board.At(dealer));
        Settle(board, game[serial]);
        return Change::Settled;
    }
    return Change::Updated;
}

// Publish a finished result at most once, outside the native callback.
std::optional<Round> Table::TakeResult() {
    return std::exchange(result_, std::nullopt);
}

} // namespace bj
