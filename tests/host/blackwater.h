// Included inside the table host to share its VM registry and original native handlers.
// Run both released plugin entry points on the same simulated game thread.
namespace blackwater {
using namespace photos;

void* control{};
struct Plugin {
    void (*entry)(){};
    void* fiber{};
    bool stopped{};
    static void WINAPI Drive(void* arg) {
        auto& p = *static_cast<Plugin*>(arg);
        p.entry();
        p.stopped = true;
        SwitchToFiber(control);
    }
    void Load(const fs::path& path) {
        auto& driver = Interface();
        driver.main = nullptr;
        CHECK(LoadLibraryW(path.c_str()) && driver.main);
        entry = driver.main;
        fiber = CreateFiber(0, Drive, this);
        CHECK(fiber);
    }
    void Poll() { SwitchToFiber(fiber); CHECK(!stopped); }
};
Plugin first, second;
void YieldToHost(DWORD) { SwitchToFiber(control); }
void Poll(unsigned ms = 125) {
    if (ms) Sleep(ms);
    ++ticks;
    mockCurrent = 0;
    first.Poll();
    second.Poll();
}

// Verify that Poker can still create and consume its own portraits before and after Blackjack.
void PokerVisit(std::uint8_t id) {
    pokerActive = true;
    pokerThread[8] = id;
    pokerCells = {};
    Open(test.game, 1);
    pg.Set(14, 0);
    pg.Set(18, 1);
    for (int axis = 0; axis < 3; ++axis) pg.Set(24 + axis, test.game[3520 + axis]);
    pg.Set(137, 1);
    pg.Set(2993, 2);
    pg.Set(2999, 1);
    for (int index : {3027, 3190, 4109}) pg.Set(index, 6);
    for (int j : {0, 1, 3}) {
        pg.Set(4110 + 52 * j, j == 0 ? 333 : j == 1 ? 100 : 444);
        pg.Set(3191 + 12 * j, 1);
        pg.Set(3030 + 19 * j, 2 + 2 * j);
        pg.Set(3031 + 19 * j, 3 + 2 * j);
        photos::hud[2 + 2 * j] = "minigames_hud";
        photos::hud[3 + 2 * j] = "avatar_generic";
    }
    const Scenario s{pokerFns, lootFns, mockCurrent, threads[2], threads[1], pg, pokerThread[8]};
    s.Shoot(1, 100, false);
    s.Shoot(3, 444, false);
    s.Shoot(0, 333, false);
    Poll(280);
    Poll(280);
    CHECK(Visible(0) && Visible(1) && Visible(3));
    pokerThread[8] = 0;
    pokerActive = false;
    Poll(280);
}

// Preserve every original binding on exit. The two cache readers may have different owners.
auto Routes() { return std::array{lootFns[2], lootFns[3], lootFns[4], lootFns[5], tableFns[4]}; }
void Visit(std::uint8_t id, int hero) {
    active = true;
    thread[8] = id;
    const auto g = test.game;
    g.Set(activity, 0);
    g.Set(activity + 6, std::bit_cast<unsigned>(-813.2971f));
    g.Set(activity + 7, std::bit_cast<unsigned>(-1324.2848f));
    CHECK(Saloons(g) == Town::Blackwater);
    Open(g, hero);
    g.Set(3463 + 3 * 2, 0);
    g.Set(2685 + 3 * 46, 0);
    photos::Seat(g, 2, 333);
}

void Leave() {
    active = false;
    thread[8] = 0;
    Poll(285);
}

void Stuck(int selected, unsigned pendingMask) {
    manager[0] = 6;
    manager[10] = selected;
    manager[22] = pendingMask | manager[23];
    manager[26] = 1;
    for (int j = 0; j < 4; ++j)
        if (pendingMask & (1u << j)) manager[15 + j] = test.game[2685 + 46 * j];
}

void WaitForQueue(int seat, unsigned actor) {
    auto queued = [&] {
        return manager[0] == 1 && (manager[22] & ~manager[23] & (1ull << seat)) &&
               manager[15 + seat] == actor;
    };
    for (int i = 0; i < 36 && !queued(); ++i) Poll();
    std::cout << "thread=" << int(thread[8]) << " seat=" << seat << " ped=" << actor
              << " manager=" << manager[0] << " pending=" << (manager[22] & ~manager[23]) << std::endl;
    CHECK(queued());
}

void Replay() {
    const auto saved = Routes();
    CHECK(lootFns[2] != Clone && lootFns[3] != Render && lootFns[4] != Save);
    const Scenario s{tableFns, lootFns, mockCurrent, threads[0], threads[1], test.game, thread[8]};

    // Native capture starts during entry. On joining, the protagonist's result is missing.
    Visit(98, 0);
    test.game.Set(14, 0);
    s.Shoot(2, 333, false);
    Poll(285);
    CHECK(Routes() == saved);
    Stuck(0, 1);
    test.game.Set(14, 1);
    Poll(285);
    CHECK(!Visible(0));
    WaitForQueue(0, 100);
    s.Shoot(0, 100);
    Poll();
    CHECK(Visible(0) && Visible(2));
    Leave();
    CHECK(Routes() == saved);

    // Same stack, new session, pending 6 then 14. An in-flight upload cannot be discarded.
    Visit(103, 1);
    Stuck(1, 6);
    manager[25] = 1;
    Poll(285);
    photos::Seat(test.game, 3, 444);
    Stuck(1, 14);
    Poll(2050);
    CHECK(manager[0] == 6 && manager[22] == 14 && manager[10] == 1 && !Visible(1));
    manager[25] = 0;
    for (int i = 0; i < 22 && manager[0] == 6; ++i) Poll();
    CHECK(manager[0] == 1 && (manager[22] & 12) == 12);
    s.Shoot(2, 333);
    s.Shoot(3, 444);
    WaitForQueue(1, 100);
    s.Shoot(1, 100);
    Poll();
    CHECK(Visible(1) && Visible(2) && Visible(3));

    // Recycle the thread and stack without an intervening idle poll. Then replace the fourth player.
    Visit(108, 0);
    photos::Seat(test.game, 3, 444);
    Poll();
    CHECK(!Visible(0) && !Visible(2) && !Visible(3));
    WaitForQueue(0, 100);
    s.Shoot(0, 100);
    // The new owner saw this write. A slow first image must let the NPCs go first.
    Stuck(0, 13);
    manager[23] = 0;
    stalled = true;
    Poll();
    CHECK(manager[0] == 6 && !Visible(0));
    Poll(840);
    CHECK(manager[0] == 1 && manager[22] == 12 && !Visible(0));
    WaitForQueue(2, 333);
    s.Shoot(2, 333);
    WaitForQueue(3, 444);
    s.Shoot(3, 444);
    Poll();
    CHECK(!Visible(0) && Visible(2) && Visible(3));
    stalled = false;
    Poll(540);
    CHECK(Visible(0) && Visible(2) && Visible(3));
    photos::Seat(test.game, 3, 555);
    Poll();
    CHECK(!Visible(3));
    WaitForQueue(3, 555);
    s.Shoot(3, 555);
    Poll();
    CHECK(Visible(0) && Visible(2) && Visible(3));
    Leave();
    CHECK(Routes() == saved);
}

// Exercise both readers already installed by Poker, a foreign replacement,
// a different camera scene and the return to entry mode on the same thread.
void Boundaries() {
    Visit(112, 0);
    const auto g = test.game;
    g.Set(14, 0);
    const Scenario s{tableFns, lootFns, mockCurrent, threads[0], threads[1], g, thread[8]};
    s.Shoot(0, 100, false);
    Poll(285);
    const auto poker = Routes();
    if (posters) CHECK(poker[3] != ReadPhoto && poker[4] == poker[3]);
    g.Set(14, 1);
    const Word stageX = manager[11];
    manager[11] = 0;
    Poll();
    CHECK(poker == Routes());
    manager[11] = stageX;
    g.Set(activity + 13, 4);
    Poll();
    CHECK(poker == Routes());
    g.Set(activity + 13, 0);
    Poll();
    CHECK(poker != Routes());
    tableFns[4] = OtherReader;
    Poll();
    auto foreignRoutes = poker;
    foreignRoutes[4] = OtherReader;
    CHECK(Routes() == foreignRoutes);
    tableFns[4] = poker[4];
    Poll();
    CHECK(poker != Routes());
    g.Set(14, 0);
    Poll();
    CHECK(Routes() == poker);
    Leave();
}

int Run(char** argv, const HostInputs& inputs) {
    const auto work = fs::current_path() / ("dual-" + std::to_string(GetCurrentProcessId()) +
                                            "-" + std::to_string(GetTickCount64()));
    std::cout << work << std::endl;
    fs::create_directories(work / "TheBlackjackClub" / "config");
    const auto bj = work / "TheBlackjackClub.asi", pk = work / "ThePokerClub.asi";
    inputs.Stage(work);
    fs::copy_file(argv[4], pk);
    companion = true;
    posters = std::string_view(argv[6]) == "posters";
    if (posters) {
        // Only model the module-presence flag and cache conflict. No real bounty mod runs here.
        const auto fake = work / "BountiesExpansion.asi";
        fs::copy_file(fs::current_path() / "ThePokerClub.asi", fake);
        CHECK(LoadLibraryW(fake.c_str()));
    }
    control = ConvertThreadToFiber(nullptr);
    CHECK(control);
    originalReader = Yes;
    Setup(true);
    Interface() = {nullptr, YieldToHost, Global, Invoke};
    const bool reverse = std::string_view(argv[5]) == "blackjack_first";
    first.Load(reverse ? bj : pk);
    second.Load(reverse ? pk : bj);
    Poll(0);
    Poll(280);
    PokerVisit(56);
    Replay();
    Boundaries();
    PokerVisit(116);
    std::cout << "Blackwater passed " << checks << " checks.\n";
    return 0;
}
} // namespace blackwater
