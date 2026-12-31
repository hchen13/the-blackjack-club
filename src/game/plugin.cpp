#include "monitor.h"

#include <windows.h>
#include <main.h>
#include <natives.h>

namespace bj {
namespace {
HMODULE module{};

// ScriptHook resolves a game handle to its current entity, including after the minigame ends.
std::uintptr_t Actor(int handle) {
    return reinterpret_cast<std::uintptr_t>(getScriptHandleBaseAddress(handle));
}

bool Online() {
    return NETWORK::NETWORK_IS_SESSION_ACTIVE() || NETWORK::NETWORK_IS_GAME_IN_PROGRESS();
}
} // namespace

// Preload the script before exposing a custom price in the activity prompt.
bool Runtime::Bind() {
    if (!SCRIPTS::HAS_SCRIPT_WITH_NAME_HASH_LOADED(vm::kBlackjack)) {
        SCRIPTS::REQUEST_SCRIPT_WITH_NAME_HASH(vm::kBlackjack);
        return false;
    }
    Handlers hooks;
    hooks.wait = OnWait;
    hooks.control = config_.skip ? OnControl : nullptr;
    hooks.message = OnMessage;
    hooks.debit = OnDebit;
    hooks.write = config_.npcCash ? OnCash : nullptr;
    return bindings_.BindTable(hooks);
}

// Recheck idle table records at a lower cadence. The active skip controller runs once per frame.
void Runtime::Monitor() {
    const auto now = GetTickCount64();
    if (config_.trace && perf_.Due(now, session_.id != 0))
        perf_.Sample(files_, now, static_cast<unsigned>(MISC::GET_FRAME_COUNT()), session_.id != 0);
    const auto start = config_.trace ? Timing::Clock::now() : Timing::Point{};
    if (session_.id) Tick(bindings_.Running());
    if (now >= nextPoll_) {
        const bool ready = Bind();
        if (ready != bound_) {
            if (!ready && !session_.id) activities_.Restore();
            bound_ = ready;
            cashEnabled_ = ready && config_.npcCash && bindings_.CashReady();
            files_.Log(std::string("bjack_sp bound=") + (bound_ ? "1" : "0") +
                " cash=" + std::to_string(cashEnabled_));
        }
        if (!ready && now >= nextError_) {
            nextError_ = now + 15000;
            files_.Log("waiting for verified bjack_sp native table");
        }
        const bool running = session_.id ||
            (ready && SCRIPTS::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(vm::kBlackjack));
        const auto photos = config_.trace ? Timing::Clock::now() : Timing::Point{};
        MonitorPortraits(running);
        if (config_.trace) perf_.portraits.Add(photos);
        if (ready && !running && !Activities::Handoff())
            activities_.Refresh(config_, files_);
        nextPoll_ = now + (running ? 90 : bound_ ? 150 : 50);
    }
    if (config_.npcCash && !wallets_.Empty() && (now >= nextPrune_ || !events_)) {
        wallets_.Prune();
        const bool ready = !wallets_.Empty() && bindings_.BindEvents(OnEvent);
        if (ready != events_) files_.Log(ready ? "NPC loot listener active" : "NPC loot listener released");
        if (!ready && !wallets_.Empty() && now >= nextError_) {
            files_.Log("loot event reader unavailable, large NPC payouts may be capped");
            nextError_ = now + 15000;
        }
        if (wallets_.Empty()) bindings_.ReleaseEvents();
        events_ = ready;
        nextPrune_ = now + 1000;
    }
    if (events_) (void)bindings_.ReleaseReader();
    Report();
    if (now >= nextFlush_ && files_.Pending() && !skip_.Dark()) {
        const auto flush = config_.trace ? Timing::Clock::now() : Timing::Point{};
        files_.Flush();
        nextFlush_ = now + 300;
        if (config_.trace) perf_.disk.Add(flush);
    }
    if (config_.trace) {
        perf_.monitor.Add(start);
        if (skip_.Dark()) ++perf_.dark;
    }
}

// Keep the game's original script handlers alive only for the current Story Mode session.
void Runtime::Unbind() {
    const auto live = bindings_.Running();
    skip_.Detach(session_.Same(live) ? live.stack : layout::Cells{});
    bindings_.Release();
    instance = nullptr;
}

// Abort on mismatched builds, multiplayer, missing native signatures or disabled configuration.
void Runtime::Run(const std::filesystem::path& home) {
    files_.Open(home);
    config_ = files_.Load();
    if (!config_.enabled) { files_.Log("disabled in INI"); return; }
    const auto* name = DEBUG::GET_GAME_VERSION_NAME();
    const std::string version = name ? name : "unknown";
    if (version.find("1491.50") == std::string::npos || Online()) {
        files_.Log("unsupported build or multiplayer " + version);
        return;
    }
    poker_ = GetModuleHandleW(L"ThePokerClub.asi") != nullptr;
    posters_ = GetModuleHandleW(L"BountiesExpansion.asi") != nullptr;
    files_.Log("Story Mode " + version + " poker=" + std::to_string(poker_) +
        " bounties=" + std::to_string(posters_) + " portraits=" + std::to_string(config_.portraits) +
        " skip=" + std::to_string(config_.skip) + " diagnostics=" + std::to_string(config_.trace) +
        " history=" + std::to_string(config_.history));
    if (!bindings_.Install()) { files_.Log("VM signatures or handlers unavailable"); return; }
    legacyCamera_ = config_.portraits && poker_ && bindings_.IdentifyPokerCamera();
    wallets_.Configure(&bindings_.natives, Actor);
    instance = this;
    files_.Batch(true);
    SCRIPTS::REQUEST_SCRIPT_WITH_NAME_HASH(vm::kBlackjack);
    while (!Online()) {
        Monitor();
        WAIT(session_.id || !bound_ ? 0 : 85);
    }
    const auto live = bindings_.Running();
    skip_.Abort(session_.Same(live) ? live.stack : layout::Cells{}, files_, "network");
    Unbind();
    files_.Batch(false);
    files_.Log("runtime stopped on network transition");
}

// All compiler and test binaries stay in the source repository.
void ScriptMain() {
    wchar_t path[32768]{};
    const DWORD n = GetModuleFileNameW(module, path, static_cast<DWORD>(std::size(path)));
    if (!n || n >= std::size(path)) return;
    static Runtime runtime(static_cast<unsigned>(GetTickCount64()));
    runtime.Run(std::filesystem::path(path).parent_path() / "TheBlackjackClub");
}

} // namespace bj

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        bj::module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, bj::ScriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (!reserved && bj::Runtime::instance) bj::Runtime::instance->Unbind();
        scriptUnregister(module);
    }
    return TRUE;
}
