#include "check.h"
#include "core/files.h"
#include "game/performance.h"
#include <windows.h>
#include <fstream>

namespace bj::tests {

// A new install, a partial INI and malformed values must agree on the player defaults.
void TestPlayerDefaults() {
    namespace fs = std::filesystem;
    const auto dir = fs::current_path() / ("test-profile-" + std::to_string(GetCurrentProcessId()) + "-" +
                                            std::to_string(GetTickCount64()));
    CHECK(fs::create_directories(dir / "config"));
    const auto ini = dir / "config" / "TheBlackjackClub.ini";
    const auto history = dir / "logs" / "TheBlackjackClub.hands.log";
    Files files;
    files.Open(dir);
    const auto fresh = files.Load();
    CHECK(fresh.history == 10 && !fresh.trace);
    for (int i = 1; i <= 12; ++i) CHECK(files.Record("round-" + std::to_string(i)));
    std::ofstream(ini) << "[General]\nSkip=0\n";
    const auto partial = files.Load();
    CHECK(!partial.skip && !partial.trace && partial.history == 10);
    CHECK(files.Record("round-13"));
    {
        std::ifstream in(history);
        std::string line;
        for (int i = 4; i <= 13; ++i) {
            CHECK(std::getline(in, line) && line.ends_with("round-" + std::to_string(i)));
        }
        CHECK(!std::getline(in, line));
    }
    std::ofstream(ini) << "[General]\nHandHistoryHands=10001\nDiagnostics=2\n";
    const auto invalid = files.Load();
    CHECK(invalid.history == 10 && !invalid.trace);
    std::ofstream(ini) << "[General]\nHandHistoryHands=1000\nDiagnostics=1\n";
    const auto previous = files.Load();
    CHECK(previous.history == 1000 && previous.trace);
    for (auto file : {ini, history, dir / "logs" / "TheBlackjackClub.log",
                      dir / "config", dir / "logs", dir}) fs::remove(file);
}

// Isolated test writes verify bounds, restart behavior, and config parsing without a game install.
void TestFiles() {
    namespace fs = std::filesystem;
    const auto dir = fs::current_path() / ("test-club-" + std::to_string(GetCurrentProcessId()) + "-" +
                                            std::to_string(GetTickCount64()));
    CHECK(fs::create_directories(dir / "config"));
    const auto ini = dir / "config" / "TheBlackjackClub.ini";
    auto history = dir / "logs" / "TheBlackjackClub.hands.log";
    std::ofstream(ini) << "[General]\nHandHistoryHands=2\nSkip=0\nNPCWagers=0\n"
        "[VanHorn]\nDayBuyIn=12\nNightBuyIn=0\n[Rhodes]\nNightBuyIn=7\n[Blackwater]\nDayBuyIn=4abc\n";
    Files files;
    files.Open(dir);
    const auto log = dir / "logs" / "TheBlackjackClub.log";
    const auto original = fs::file_size(log);
    files.Batch(true);
    files.Log("first event"); files.Log("second event");
    CHECK(fs::file_size(log) == original);
    files.Flush();
    CHECK(fs::file_size(log) > original);
    files.Log("final event");
    files.Batch(false);
    {
        std::ifstream in(log);
        std::string a, b, c;
        std::getline(in,a); std::getline(in,a); std::getline(in,b); std::getline(in,c);
        CHECK(a.ends_with("first event") && b.ends_with("second event") && c.ends_with("final event"));
        CHECK(a.size() > 24 && a[19] == '.' && a[23] == ' ');
    }
    Performance perf;
    CHECK(perf.Due(100, false));
    perf.Sample(files,100,0,false);
    CHECK(!perf.Due(4099, false) && perf.Due(110, true));
    perf.Sample(files,4100,320,false);
    perf.Sample(files,4150,324,true);
    const auto start = Timing::Point{};
    perf.monitor.Add(start,start + std::chrono::microseconds(10));
    perf.monitor.Add(start,start + std::chrono::microseconds(60));
    perf.Sample(files,8150,484,true);
    perf.Sample(files,8200,486,false);
    perf.Sample(files,12200,726,false);
    {
        std::ifstream trace(log);
        const std::string text(std::istreambuf_iterator<char>{trace}, {});
        CHECK(text.find("perf state=before ms=4000 frames=320 fps=80.0") != std::string::npos);
        CHECK(text.find("perf state=seated ms=4000 frames=160 fps=40.0") != std::string::npos);
        CHECK(text.find("monitor_us=35 monitor_peak_us=60") != std::string::npos);
        CHECK(text.find("perf state=after ms=4000 frames=240 fps=60.0") != std::string::npos);
    }
    auto cfg = files.Load();
    CHECK(!cfg.skip && !cfg.npcBets && cfg.history == 2 && cfg.npcCash);
    CHECK(cfg.day[0] == 1200 && cfg.night[0] == 4000 && cfg.night[1] == 20000 && cfg.day[2] == 10000);
    CHECK(files.Record("one") && files.Record("two") && files.Record("three"));
    Files another;
    another.Open(dir);
    CHECK(another.Load().history == 2 && another.Record("four"));
    std::string first, second, third;
    {
        std::ifstream in(history);
        std::getline(in, first); std::getline(in, second); std::getline(in, third);
        CHECK(first.ends_with("three") && second.ends_with("four") && third.empty());
    }
    std::ofstream(ini) << "[General]\nHandHistoryHands=0\n";
    const auto size = fs::file_size(history);
    CHECK(another.Load().history == 0 && another.Record("five") && fs::file_size(history) == size);
    for (auto file : {ini, history, dir / "logs" / "TheBlackjackClub.log",
                      dir / "config", dir / "logs", dir}) fs::remove(file);
}
} // namespace bj::tests

int main() {
    using namespace bj::tests;
    try {
        TestTable();
        TestRound();
        TestSkip();
        TestCash();
        TestPlayerDefaults();
        TestFiles();
        std::cout << "All " << checks << " checks passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
