// Test host only. The post-package pass consumes files extracted from the ZIP.
// All settings overrides are made in the individual simulator's working directory.
constexpr auto kIni = "TheBlackjackClub/config/TheBlackjackClub.ini";
constexpr auto kPreviousIni =
    "[General]\nHandHistoryHands=1000\nDiagnostics=1\n; keep this user comment\n"
    "[VanHorn]\nDayBuyIn=12\n";

std::string ReadTestFile(const fs::path& path) {
    std::ifstream in(path);
    CHECK(in);
    return {std::istreambuf_iterator<char>{in}, {}};
}

struct HostInputs {
    fs::path binary, config;

    HostInputs(const char* asi, const char* ini) : binary(asi), config(ini) {
        std::wstring value(32768, L'\0');
        const auto n = GetEnvironmentVariableW(L"BJ_TEST_PAYLOAD", value.data(), static_cast<DWORD>(value.size()));
        CHECK(n < value.size());
        if (n) {
            value.resize(n);
            const fs::path root(value);
            binary = root / "TheBlackjackClub.asi";
            config = root / kIni;
            std::cout << "Extracted player payload " << root << '\n';
        }
    }

    void Stage(const fs::path& work, bool noIni = false, bool upgrade = false, bool trace = false) const {
        const auto ini = work / kIni;
        if (upgrade) {
            fs::create_directories(work / "TheBlackjackClub/logs");
            std::ofstream(ini) << kPreviousIni;
            std::ofstream(work / "TheBlackjackClub/logs/TheBlackjackClub.hands.log") << "prior hand\n";
        }
        fs::copy_file(binary, work / "TheBlackjackClub.asi");
        if (noIni || upgrade) return;
        fs::copy_file(config, ini);
        CHECK(ReadTestFile(ini).find("Diagnostics=0\n") != std::string::npos);
        CHECK(ReadTestFile(ini).find("HandHistoryHands=10\n") != std::string::npos);
        if (trace) CHECK(WritePrivateProfileStringW(L"General", L"Diagnostics", L"1", ini.c_str()));
    }
};

void VerifyUpgrade(const fs::path& work) {
    CHECK(ReadTestFile(work / kIni) == kPreviousIni);
    CHECK(ReadTestFile(work / "TheBlackjackClub/logs/TheBlackjackClub.hands.log").starts_with("prior hand\n"));
}

void VerifyLogging(const fs::path& work, bool trace, bool upgrade) {
    const auto log = ReadTestFile(work / "TheBlackjackClub/logs/TheBlackjackClub.log");
    CHECK(log.find("The Blackjack Club " BJ_VERSION " starting") != std::string::npos);
    const std::string profile = std::string(" diagnostics=") + (trace ? "1" : "0") +
        " history=" + (upgrade ? "1000" : "10") + "\n";
    CHECK(log.find(profile) != std::string::npos);
    CHECK(log.find("runtime stopped on network transition") != std::string::npos);
    if (!trace) {
        for (const auto text : {"skip start id=", "skip stop id=", "skip dark id=", "skip visible id=",
                                "skip wait id=", "perf state=", "fade_in_ms=", "fade_ms="})
            CHECK(log.find(text) == std::string::npos);
    }
}
