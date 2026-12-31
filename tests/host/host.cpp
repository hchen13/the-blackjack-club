#include "api.h"
#include "check.h"
#include "game/bindings.h"
#include "photos.h"
#include "skip_replay.h"
#include "rhodes.h"
#include "handover.h"
#include "boundary.h"

#include <bit>
#include <cstring>
#include <filesystem>
#include <fstream>

using namespace bj;
using namespace bj::tests;
using namespace bj::vm;
namespace fs = std::filesystem;
using Word = std::uint64_t;
struct ThreadList { std::uintptr_t* data{}; std::uint16_t size{}, capacity{}; };
extern "C" {
extern std::uint8_t fixtureMarker;
ThreadList mockThreads;
alignas(8) std::uint8_t mockPrograms[2048]{};
Word mockCurrent{}, mockSeed{};
// Keep the whole native array in one protection region, even with two ASIs loaded.
alignas(4096) const NativeRegistration* mockBuckets[256]{};
}

namespace {
Fixture test;
SkipImage tableImage;
ScriptProgram tableProgram{}, lootProgram{};
NativeRegistration registry[3]{};
std::array<Word, 300> globals{};
std::array<Word, 900> prompts{};
std::array<Word, 152> handoff{};
std::array<std::uintptr_t, 3> threads{};
constexpr unsigned kPokerScript = Joaat("poker_sp");
std::array<std::uint8_t, 2048> pokerThread{};
std::array<Word, 6400> pokerCells{};
Cells pg{reinterpret_cast<Word>(pokerCells.data())};
photos::Script pokerFns{};
ScriptProgram pokerProgram{};
bool pokerActive{};
std::array<std::uint8_t, 2048> thread{}, lootThread{};
photos::Script tableFns{};
photos::Camera lootFns{};
Handler originalReader{};
std::array<std::byte, 0x4000> eventPage{};
const std::byte* eventPages[10]{};
bool online{}, pressed{}, paused{}, dark{}, registered{}, active{};
int ticks{}, hour = 20, money = 250000, npcCash = -1, priceText{}, fades{}, waits{}, messages{};
unsigned action{}, enabled{}, priority{};
bool hidden{}, held{}, fallback{}, gamepad{}, localized{};
bool replay{}, rhodes{}, occupied{}, cancel{}, stand{}, opening{}, fullTable{}, speaking{}, reload{};
unsigned timerReads{}, threadReads{};
int fadeTick{}, revealTick{-100}, reveals{};
bool collecting{};
Boundary boundary;
bool RealFades() { return boundary.Active() || stand || opening || fullTable; }
bool Revealing() { return RealFades() && !dark && ticks - revealTick < 40; }
float rate = 1.f;
constexpr int kActivity = 1392915, kSlot = 1 + 12 * 1;

// Marker globals are real contiguous cells, as returned by Alexander Blade's getGlobalPtr.
UINT64* Global(int id) {
    if (id == 1899750) return photos::manager.data();
    if (id == 35) return &photos::player;
    if (id >= kActivity && id < kActivity + 300) return &globals[id - kActivity];
    if (id >= 1945188 && id < 1945188 + 900) return &prompts[id - 1945188];
    if (id >= 1899589 && id <= 1899590) return &handoff[id - 1899589];
    return nullptr;
}

// Simulate the game's original native results without linking to a game installation.
void Wait(void*) { ++waits; }
int controls{};
void Control(void*) { ++controls; }
void Message(void*) { ++messages; }
void Debit(void* p) {
    auto* n = static_cast<NativeContext*>(p);
    money -= static_cast<int>(n->arguments[0]);
    *n->result = 1;
}
void Balance(void* p) { *static_cast<NativeContext*>(p)->result = money; }
void Write(void* p) {
    auto* n = static_cast<NativeContext*>(p);
    const auto* item = reinterpret_cast<const Word*>(n->arguments[1]);
    npcCash = static_cast<int>(item[13]);
    *n->result = 1;
}
void ReadItem(void* p) {
    const auto* n = static_cast<NativeContext*>(p);
    *reinterpret_cast<Word*>(n->arguments[0]) = static_cast<unsigned>(npcCash);
}
void Yes(void* p) { *static_cast<NativeContext*>(p)->result = 1; }
void No(void* p) { *static_cast<NativeContext*>(p)->result = 0; }
void PlayerPed(void* p) { *static_cast<NativeContext*>(p)->result = 100; }
void Event(void* p) { *static_cast<NativeContext*>(p)->result = static_cast<unsigned>(-1511724297); }

// Only UI, timing and game-state natives used by the real ASI appear here.
Word Invoke(Word id, const Word* args) {
    switch (id) {
    case 0x05A5F662AD35C573ULL: return reinterpret_cast<Word>("1.0.1491.50");
    case 0xD83C2B94E7508980ULL: return online;
    case 0xA5D8E0C2F3C7EEBCULL: return 1;
    case 0xFD340785ADF8CFB7ULL: return Joaat(reinterpret_cast<const char*>(args[0]));
    case 0x8E34C953364A76DDULL: ++threadReads; return args[0] == kPokerScript ? pokerActive : active;
    case 0xC82CF208C2B19199ULL: return hour;
    case 0x096275889B8E0EE0ULL: return 100;
    case 0xD42BD6EB2E0F1677ULL: return args[0] >= 100 && args[0] < 1000;
    case 0x4F67E8ECA7D3F667ULL:
        ++timerReads;
        // Jump the deliberately frozen replay past the black-screen watchdog.
        return 1000 + (rhodes || RealFades() ? 25 : 50) * ticks + (replay && ticks >= 79 ? 4000 : 0);
    case 0x77DFA958FCF100C1ULL: return ticks;
    case 0x535384D6067BA42EULL: return paused;
    case 0x347469FBDD1589A9ULL: return args[0] == 35 || (args[0] == 45 && registered);
    case 0x04F97DE45A519419ULL: registered = true; return 45;
    case 0x00EDE88D4D13CF59ULL: registered = false; return 0;
    case 0xB5352B7494A08258ULL: action = static_cast<unsigned>(args[1]); return 0;
    case 0x2787CC611D3FACC5ULL: return pressed && registered && !hidden;
    case 0x546E342E01DE71CFULL: return registered && !hidden;
    case 0x0D00EDDFB58B7F28ULL: return registered;
    case 0xCA24F528D0D16289ULL: priority = static_cast<unsigned>(args[1]); return 0;
    case 0xA571D46727E2B718ULL: return !gamepad;
    case 0x73C258C68D6F55B6ULL: return photos::companion;
    case 0xDB917DA5C6835FCCULL: return 12;
    case 0x351220255D64C155ULL:
        CHECK(args[1] == 0x432B111F && !args[2]);
        enabled |= 1u << args[0];
        return 0;
    case 0xE2587F8CBBD87B1DULL: return held && args[1] == 0x432B111F;
    case 0x91AEF906BCA88877ULL: return fallback && args[0] == 2 && args[1] == 0x432B111F;
    case 0x580417101DDB492FULL: return cancel && args[1] == 0x156F7119;
    case 0xFA925AC00EB830B9ULL:
        if (args[0] == 10 && std::string_view(reinterpret_cast<const char*>(args[1])) == "MG_START" &&
            std::string_view(reinterpret_cast<const char*>(args[2])) == "MG_BJACK")
            priceText = static_cast<int>(args[3]);
        if (args[0] == 10 && std::string_view(reinterpret_cast<const char*>(args[1])) == "LITERAL_STRING")
            localized = std::string_view(reinterpret_cast<const char*>(args[2])) == "跳过";
        if (args[0] == 2 && std::string_view(reinterpret_cast<const char*>(args[1])) == "MGPKR_SKIP")
            localized = photos::companion;
        return reinterpret_cast<Word>("test-label");
    case 0x40C719A5E410B9E4ULL:
        CHECK(args[0] == 1000);
        collecting = (test.game[stage] == 8 && test.game[step] == 14) ||
            (test.game[stage] == 5 && test.game[hud+201] == 10);
        dark = true; fadeTick = ticks; ++fades; return 0;
    case 0x6A053CF596F67DF7ULL:
        CHECK(args[0] == 1000);
        if (RealFades() || rhodes) CHECK(dark && reveals + 1 == fades);
        ++reveals;
        dark = false; revealTick = ticks; return 0;
    case 0x37F9A426FBCF4AF2ULL: return !dark && !Revealing();
    case 0x0CECCC63FFA2EF24ULL: return Revealing();
    case 0x02F39BEFE7B88D00ULL: return RealFades() && dark && ticks - fadeTick < 40;
    case 0xF5472C80DF2FF847ULL: return dark && (!(rhodes || RealFades()) || ticks - fadeTick >= 40);
    case 0x729072355FA39EC9ULL:
        CHECK(!RealFades() || (dark && ticks - fadeTick >= 40 && args[0] != 333));
        if (args[0] == 335) CHECK(test.game[PedSlot(3)+6] != 3);
        return speaking && args[0] == 100;
    case 0x79D2F0E66F81D90DULL:
        CHECK(opening && speaking && args[0] == 100);
        speaking = false; return 0;
    case 0x25557E324489393CULL:
    case 0xCBFC7725DE6CE2E0ULL: return args[0] == 42;
    case 0x3AB6C7B0BB0DF4B1ULL: return args[0] == 111 && args[1] == 42;
    case 0xAE5ADA4FE3E21ADCULL: return 144;
    case 0x43C21623E42B821BULL: return std::bit_cast<unsigned>(rate);
    case 0x75820B801CFF262AULL:
    case 0x9682AF6050854856ULL:
    case 0x11CDABDC7783B2BCULL:
    case 0xEAA885BA3CEA4E4AULL:
        throw std::runtime_error("unexpected animation speed write");
    default: return photos::Invoke(id, args);
    }
}

void Credit(void* p) { *static_cast<NativeContext*>(p)->result = 1; }
void Pocket(void* p) { *static_cast<NativeContext*>(p)->result = 100; }
void Setup(bool dual = false) {
    std::cout << "Host fixture " << static_cast<int>(fixtureMarker) << '\n';
    const Word keys[]{0x4EDE34FBADD967A6ULL,0xE1F365C4C8F259D8ULL,0x466BC8769CF26A7AULL,
        0x0C02DABFA3B98176ULL,0xA88E215CEB0435C0ULL,0xBA2A089E60ED1163ULL,0x6D9F5FAA7488BA46ULL,
        0x6569F31A01B4C097ULL,0x8DE41E9902E85756ULL,0xA85E614430EFF816ULL,0x57EC5FA4D4D6AFCAULL,
        0x096275889B8E0EE0ULL,0xD9C24F53631F2372ULL,0x2A48D9567940598FULL,0x356F9FB0698C1FEBULL,
        0xEF29A16337FACADBULL,0xCC0EF140F99365C5ULL,0x622B1980CBE13332ULL,0x2804658EB7D8A50BULL,
        0xBC3422DC91667621ULL, 0x3F69145BBA87BAE7ULL};
    const Handler functions[]{Wait, Message, Debit, Balance, Write, ReadItem, Yes, Yes, No, Event, Yes, PlayerPed,
        photos::Render, photos::Save, photos::ReadPhoto, photos::Clone, photos::Remove, photos::Owns, Control,
        Credit, Pocket};
    static_assert(std::size(keys) == std::size(functions));
    for (unsigned i = 0; i < std::size(keys); ++i) {
        auto& node = registry[i / 7];
        node.keys[i % 7] = std::rotl(~keys[i], 31);
        node.handlers[i % 7] = functions[i];
        ++node.count;
    }
    mockBuckets[0] = &registry[0];
    mockBuckets[1] = &registry[1];
    mockBuckets[2] = &registry[2];
    tableFns = {Wait, Message, Debit, Write, photos::foreign ? photos::OtherReader : photos::ReadPhoto};
    tableFns[389] = occupied ? Yes : Control;
    if (occupied) tableFns[388] = Control;
    lootFns = {Event, originalReader, photos::Clone, photos::Render, photos::Save, photos::ReadPhoto};
    const std::uint8_t marker[]{109, 36, 3, 17, 0, 1};
    std::memcpy(eventPage.data() + 0x1cd + 24, marker, sizeof(marker));
    eventPages[9] = eventPage.data();
    lootProgram.code_pages = eventPages;
    const auto script = [](ScriptProgram& p, unsigned hash, int link, auto& functions) {
        p.hash = hash;
        p.native_count = static_cast<unsigned>(functions.size());
        p.natives = reinterpret_cast<void**>(functions.data());
        p.static_count = 3658;
        p.argument_count = 34;
        p.code_size = 0x31000;
        auto& head = mockPrograms[1 + (hash & 31)];
        mockPrograms[33 + link] = head;
        head = static_cast<std::uint8_t>(link);
        ScriptProgram* ptr = &p;
        std::memcpy(mockPrograms + 200 + link * 8, &ptr, sizeof(ptr));
    };
    script(tableProgram, kBlackjack, 1, tableFns);
    tableImage.Setup(tableProgram, test.game);
    script(lootProgram, Joaat("short_update"), 2, lootFns);
    threads[0] = reinterpret_cast<Word>(thread.data());
    threads[1] = reinterpret_cast<Word>(lootThread.data());
    mockThreads = {threads.data(), 2, 2};
    if (dual) {
        pokerFns = {Wait, Message, Debit, Write, photos::ReadPhoto, Credit};
        script(pokerProgram, kPokerScript, 3, pokerFns);
        pokerProgram.static_count = 4450;
        threads[2] = reinterpret_cast<Word>(pokerThread.data());
        std::memcpy(pokerThread.data() + 0x6b8, &pg.address, 8);
        std::memcpy(pokerThread.data() + 12, &pokerProgram.hash, 4);
        mockThreads = {threads.data(), 3, 3};
    }
    const auto addr = test.game.address;
    std::memcpy(thread.data() + 0x6b8, &addr, 8);
    std::memcpy(thread.data() + 12, &tableProgram.hash, 4);
    std::memcpy(lootThread.data() + 12, &lootProgram.hash, 4);
    globals[0] = 10;
    const auto a = &globals[kSlot];
    a[0] = 1;
    a[6] = std::bit_cast<unsigned>(1339.5615f);
    a[7] = std::bit_cast<unsigned>(-1372.1733f);
    a[10] = 400; a[11] = 1;
    globals[121 + 1 + 20 + 3] = 2;
    prompts[0] = 48;
    prompts[1 + 36 + 1] = 2;
    prompts[1 + 36 + 3] = 35;
    prompts[1 + 36 + 4] = Joaat("input_context_y");
}

// Drive actual callback pointers with VM arguments where the result aliases argument zero.
void Call(Handler target, std::initializer_list<Word> values) {
    Word params[8]{};
    std::copy(values.begin(), values.end(), params);
    NativeContext ctx{params, static_cast<unsigned>(values.size()), params};
    target(&ctx);
}

void Publish() {
    test.packet.Set(0, 74303845);
    for (int i = 0; i < 268; ++i) test.packet.Set(i + 1, test.state[i]);
    Call(tableFns[1], {74303845, test.packet.address, 269});
    for (int i = 0; i < 268; ++i) test.visible.Set(i, test.packet[i + 1]);
}

void BeginPlaytest() {
    const auto g = test.game;
    thread[8] = 11;
    active = true;
    mockCurrent = threads[0];
    Call(tableFns[2], {2000});
    const int hero = boundary.Active() ? boundary.Hero() : stand ? 0 : 1;
    g.Set(28, 2); g.Set(29, 50); g.Set(30, 200); g.Set(1352, hero);
    test.state.Set(Seat(hero), hero); test.state.Set(Seat(hero)+1, 200);
    Publish();
    g.Set(23, hero);
    const int guest = rhodes || opening || fullTable ? 3 : stand ? 1 : 0;
    test.state.Set(Seat(guest), guest); test.state.Set(Seat(guest)+1, 180);
    Publish();
    g.Set(PedSlot(hero), 100); g.Set(PedSlot(guest), 222); g.Set(2977, 111);
}

// Older replays index events by gameplay changes. Insert the camera-only
// frames while the recorded HUD remains unchanged.
bool HoldRecordedHUD() {
    static unsigned heldTicks{};
    const auto g = test.game;
    const bool result = (g[stage] == 8 && g[step] == 14) || (g[stage] == 5 && g[hud+201] == 10);
    if (!dark || !(g[hud+269] || g[hud+253] || (result && !collecting))) {
        heldTicks = 0;
        return false;
    }
    CHECK(++heldTicks <= 5 && !registered && tableImage.memory[0x2108] == 0xf5);
    return true;
}

void ReplayStep(DWORD) {
    if (HoldRecordedHUD()) return;
    const auto g = test.game;
    if (++ticks == 1) BeginPlaytest();
    if (occupied) {
        CHECK(tableFns[389] == Yes && tableFns[388] == Control && !registered && !dark);
        CHECK(tableFns[1] != Message && tableFns[0] != Wait && tableFns[2] != Debit);
        g.Set(stage,3); g.Set(step,8); g.Set(command,6); g.Set(subcommand,7);
        pressed = true;
        Call(tableFns[0], {0});
        online = ticks == 6;
        return;
    }
    Replay flow{g, tableImage, pressed, held, gamepad, paused, dark, registered, cancel};
    CHECK(tableImage.memory[0x2108] == 0xf5 && !g[1478]);
    Call(tableFns[389], {4, 0xe422842c});
    if (flow.Advance(ticks)) online = true;
    if (ticks != 99) Call(tableFns[0], {0}); // exercise one missed WAIT
}

void RhodesStep(DWORD) {
    if (HoldRecordedHUD()) return;
    static Rhodes scenario;
    if (++ticks == 1) BeginPlaytest();
    Replay flow{test.game, tableImage, pressed, held, gamepad, paused, dark, registered, cancel};
    online = scenario.Tick(flow, ticks, fades, fadeTick, timerReads, threadReads,
        [](bool proper) { Call(tableFns[389], {4, proper ? 0xe422842cULL : 0ULL}); },
        [] { Call(tableFns[0], {0}); });
}

void HandoverStep(DWORD) {
    if (++ticks == 1) BeginPlaytest();
    Replay flow{test.game, tableImage, pressed, held, gamepad, paused, dark, registered, cancel};
    CHECK(tableImage.memory[0x2108] == 0xf5 && !test.game[1478] && ticks <= 280);
    Call(tableFns[389], {4, 0xe422842c});
    const bool armed = tableImage.memory[0x2108] == 0xbb;
    if (armed) CHECK(dark && ticks - fadeTick > 40);
    if (Revealing()) CHECK(!armed && !registered);
    online = boundary.Active() ? boundary.Tick(flow, ticks, fades, armed) :
             fullTable ? Handover::FullTable(flow, ticks, fades, armed) :
             stand ? Handover::Stand(flow, ticks, fades, armed) :
                     Handover::Opening(flow, ticks, fades, armed, speaking);
    Call(tableFns[0], {0});
}

// Relocate the live thread, then invalidate the thread registry during a
// fade. A cached stack is still readable but no longer belongs to a session.
void ReloadStep(DWORD) {
    static const ThreadList original = mockThreads;
    static std::array<std::uintptr_t, 3> moved{threads[1], 0, threads[0]};
    switch (++ticks) {
    case 1:
        BeginPlaytest();
        test.game.Set(stage, 3); test.game.Set(step, 8);
        test.game.Set(command, 6); test.game.Set(subcommand, 7);
        break;
    case 2:
        CHECK(registered && !dark);
        mockThreads = {moved.data(), 3, 3};
        break;
    case 3:
        CHECK(registered && !dark);
        pressed = true;
        break;
    case 4:
        CHECK(!registered && dark);
        pressed = false;
        mockThreads = {reinterpret_cast<std::uintptr_t*>(std::uintptr_t{1}), 3, 3};
        break;
    case 5:
        CHECK(!registered && !dark && !test.game[1478]);
        mockThreads = original;
        ++thread[8];
        break;
    case 6:
        CHECK(!registered && !dark && tableImage.memory[0x2108] == 0xf5);
        online = true;
        break;
    default: CHECK(false);
    }
}

void FrameStep(DWORD) {
    const auto g = test.game;
    auto hero = test.state.At(28), guest = test.state.At(88);
    if (++ticks >= 16) {
        CHECK(globals[kSlot + 10] == 20000 && priceText == 20000);
        active = true;
        const photos::Scenario scenario{tableFns, lootFns, mockCurrent, threads[0], threads[1], g, thread[8]};
        online = !scenario.Advance(ticks - 16);
        return;
    }
    switch (ticks) {
    case 1:
        CHECK(tableFns[0] != Wait && tableFns[1] != Message && tableFns[2] != Debit);
        CHECK(globals[kSlot + 10] == 2000 && priceText == 2000);
        thread[8] = 11;
        active = true;
        mockCurrent = threads[0];
        Call(tableFns[2], {2000});
        CHECK(money == 248000);
        g.Set(28, 2); g.Set(29, 50); g.Set(30, 200); g.Set(1352, 0);
        hero.Set(0, 0); hero.Set(1, 200);
        Publish();
        CHECK(hero[1] == 400 && test.visible[29] == 400 && g[1578] == 5 && g[29] == 400);
        g.Set(23, 0); g.Set(2685, 100);
        guest.Set(0, 1); guest.Set(1, 180);
        Publish();
        CHECK(guest[1] == 360);
        g.Set(2731, 222); g.Set(2977, 111); g.Set(3006, 42);
        g.Set(1472, 2); g.Set(1473, 5); g.Set(3485, 1);
        Call(tableFns[0], {0});
        CHECK(npcCash == 1800 && waits == 1);
        hour = 22;
        Sleep(165);
        break;
    case 2:
        CHECK(!registered && rate == 1.f && !dark && globals[kSlot + 10] == 2000);
        g.Set(3485, 0); g.Set(1567, 1);
        hero.Set(1, 390); hero.Set(5, 10); hero.Set(7, 1);
        guest.Set(1, 358); guest.Set(5, 2); guest.Set(7, 1);
        g.Set(1350, 1); Publish();
        CHECK(guest[1] + guest[5] == 360 && hero[5] == 10);
        break;
    case 3:
        CHECK(registered && action == 0x432B111F && rate == 1.f && !dark);
        CHECK(enabled == 5 && priority == 3 && localized);
        pressed = true;
        break;
    case 4:
        CHECK(!registered && dark && rate == 1.f);
        pressed = false;
        g.Set(1472, 4); g.Set(1473, 19); g.Set(3485, 1);
        break;
    case 5:
        CHECK(!registered && !dark && rate == 1.f);
        enabled = 0;
        gamepad = true;
        hidden = true;
        g.Set(3485, 0); g.Set(1472, 7); g.Set(31, 0); g.Set(1473, 27);
        break;
    case 6:
        CHECK(!registered && !dark && rate == 1.f);
        CHECK(!enabled);
        // One frame with a lingering split action, then two with RB held across the transition.
        g.Set(3506, 17); g.Set(31, 1);
        held = true;
        fallback = true;
        break;
    case 7:
        CHECK(!enabled && !registered && !dark);
        g.Set(3506, 0);
        break;
    case 8:
        CHECK(!registered && !dark && rate == 1.f);
        held = false;
        fallback = false;
        break;
    case 9:
        CHECK(registered && enabled == 5);
        fallback = true;
        break;
    case 10:
        CHECK(dark && rate == 1.f);
        pressed = false;
        fallback = false;
        hidden = false;
        paused = true;
        break;
    case 11:
        CHECK(!dark && rate == 1.f);
        paused = false;
        g.Set(1472, 3); g.Set(1473, 8); g.Set(3433, 5); g.Set(31, -1);
        break;
    case 12:
        CHECK(registered && !dark && rate == 1.f);
        g.Set(1472, 8); g.Set(1473, 13);
        break;
    case 13:
        CHECK(registered);
        pressed = true;
        break;
    case 14:
        CHECK(dark && rate == 1.f);
        pressed = false;
        g.Set(1473, 9); g.Set(3433, 25);
        hero.Set(1, 410); hero.Set(5, 0); hero.Set(59, 1);
        guest.Set(5, 0); guest.Set(59, 1);
        g.Set(1350, 0); g.Set(1471, 1); Publish();
        CHECK(npcCash == guest[1] * 5);
        break;
    case 15: {
        CHECK(!registered && !dark && rate == 1.f && fades == 3);
        CHECK(messages == 4 && lootFns[0] != Event && lootFns[1] == originalReader);
        mockCurrent = threads[1];
        Call(lootFns[0], {0, 1});
        CHECK(lootFns[1] != originalReader);
        Word data[36]{};
        data[0] = 1; data[1] = data[12] = 10; data[2] = Joaat("currency_cash");
        data[13] = npcCash; data[26] = 100; data[27] = 222;
        Call(lootFns[1], {0, 1, reinterpret_cast<Word>(data), 36});
        CHECK(lootFns[1] == originalReader && data[13] == static_cast<Word>(npcCash));
        active = false;
        thread[8] = 0;
        Sleep(165);
        break;
    }
    default: throw std::runtime_error("test loop overrun");
    }
}

#include "release_inputs.h"
#include "blackwater.h"
} // namespace

int main(int argc, char** argv) {
    try {
        CHECK(argc >= 3);
        const HostInputs inputs(argv[1], argv[2]);
        if (argc == 7 && std::string_view(argv[3]) == "blackwater")
            return blackwater::Run(argv, inputs);
        const bool trace = argc == 6 && std::string_view(argv[5]) == "--trace";
        if (trace) --argc;
        CHECK(argc >= 3 && argc <= 5);
        originalReader = Yes;
        HMODULE prior{};
        photos::companion = argc >= 4 && std::string_view(argv[3]) != "-";
        photos::posters = argc == 5 && std::string_view(argv[4]) == "posters";
        photos::foreign = argc == 5 && std::string_view(argv[4]) == "foreign";
        photos::disabled = argc == 5 && std::string_view(argv[4]) == "disabled";
        replay = argc == 5 && std::string_view(argv[4]) == "replay";
        rhodes = argc == 5 && std::string_view(argv[4]) == "rhodes";
        stand = argc == 5 && std::string_view(argv[4]) == "stand";
        opening = argc == 5 && std::string_view(argv[4]) == "opening";
        fullTable = argc == 5 && std::string_view(argv[4]) == "full_table";
        if (argc == 5 && std::string_view(argv[4]) == "arrival") boundary.which = Boundary::Case::Arrival;
        if (argc == 5 && std::string_view(argv[4]) == "retry") boundary.which = Boundary::Case::Retry;
        if (argc == 5 && std::string_view(argv[4]) == "double_card") boundary.which = Boundary::Case::Double;
        if (argc == 5 && std::string_view(argv[4]) == "bust_q69") boundary.which = Boundary::Case::Bust25;
        if (argc == 5 && std::string_view(argv[4]) == "bust_9kq") boundary.which = Boundary::Case::Bust29;
        if (argc == 5 && std::string_view(argv[4]) == "bust_q5k") boundary.which = Boundary::Case::BustGap;
        reload = argc == 5 && std::string_view(argv[4]) == "reload";
        occupied = argc == 5 && std::string_view(argv[4]) == "occupied";
        const bool noIni = argc == 5 && std::string_view(argv[4]) == "no_ini";
        const bool upgrade = argc == 5 && std::string_view(argv[4]) == "upgrade";
        CHECK(!trace || RealFades() || rhodes);
        if (photos::companion) {
            prior = LoadLibraryW(fs::path(argv[3]).c_str());
            CHECK(prior);
            const auto symbol = GetProcAddress(prior, "ReadEvent");
            originalReader = std::bit_cast<Handler>(symbol);
            CHECK(originalReader);
        }
        const auto work = fs::current_path() / ("sim-" + std::to_string(GetCurrentProcessId()) +
                                                 "-" + std::to_string(GetTickCount64()));
        fs::create_directories(work / "TheBlackjackClub" / "config");
        inputs.Stage(work, noIni, upgrade, trace);
        HMODULE posters{};
        if (photos::posters) {
            fs::copy_file(fs::current_path() / "ThePokerClub.asi", work / "BountiesExpansion.asi");
            posters = LoadLibraryW((work / "BountiesExpansion.asi").c_str());
            CHECK(posters);
            // A 0.1.0 configuration has no RepairCardPortraits key.
            std::ofstream(work / "TheBlackjackClub/config/TheBlackjackClub.ini") << "[General]\nSkip=1\n";
        }
        if (photos::disabled)
            std::ofstream(work / "TheBlackjackClub/config/TheBlackjackClub.ini") << "[General]\nRepairCardPortraits=0\n";
        std::cout << "Isolated ASI test in " << work << '\n';
        Setup();
        auto& driver = Interface();
        driver = {nullptr, reload ? ReloadStep : RealFades() ? HandoverStep : rhodes ? RhodesStep :
            replay || occupied ? ReplayStep : FrameStep, Global, Invoke};
        HMODULE module = LoadLibraryW((work / "TheBlackjackClub.asi").c_str());
        CHECK(module && driver.main);
        driver.main();
        CHECK((RealFades() ? ticks > 100 : (occupied || reload) ? ticks == 6 : rhodes ? ticks > 4096 : replay ? ticks == 121 : ticks == 16 || ticks == 32) &&
            tableFns[0] == Wait && tableFns[1] == Message && lootFns[0] == Event);
        CHECK(tableFns[4] == (photos::foreign ? photos::OtherReader : photos::ReadPhoto));
        CHECK(tableFns[389] == (occupied ? Yes : Control));
        CHECK(lootFns[2] == photos::Clone && lootFns[3] == photos::Render && lootFns[4] == photos::Save);
        CHECK(lootFns[5] == photos::ReadPhoto && lootFns[1] == originalReader);
        CHECK(FreeLibrary(module) && !driver.main);
        if (posters) CHECK(FreeLibrary(posters));
        if (prior) CHECK(FreeLibrary(prior));
        if (rhodes || RealFades()) CHECK(fades == reveals);
        VerifyLogging(work, trace || upgrade, upgrade);
        if (noIni) CHECK(!fs::exists(work / "TheBlackjackClub/config/TheBlackjackClub.ini"));
        if (upgrade) VerifyUpgrade(work);
        if (boundary.Active()) {
            CHECK(!dark && !registered && rate == 1.f && !Revealing() && !speaking);
            CHECK(!test.game[1478] && !test.game[1777] && money == 248000);
            CHECK(fades == boundary.ExpectedFades());
            if (trace) boundary.VerifyTrace(work);
            std::cout << "Boundary replay passed " << checks << " checks.\n";
            return 0;
        }
        if (reload) {
            CHECK(fades == 1 && !dark && !registered && money == 248000);
            return 0;
        }
        if (occupied) {
            CHECK(!fades && !dark && !registered && money == 248000 && npcCash == 1800);
            CHECK(tableImage.memory[0x2108] == 0xf5 && tableImage.memory[0x2109] == 0xaf);
            return 0;
        }
        if (RealFades()) {
            CHECK(fades == 2 && !dark && !registered && rate == 1.f && !Revealing());
            CHECK(!test.game[1478] && !test.game[1777] && money == 248000 && !speaking);
            if (trace) Handover::Verify(work, stand, fullTable);
            std::cout << "Handover replay passed " << checks << " checks.\n";
            return 0;
        }
        if (rhodes) {
            CHECK(fades == 6 && !dark && !registered && rate == 1.f);
            CHECK(test.game[1478] == 0 && test.game[1777] == 0 && money == 248000);
            if (trace) Rhodes::Verify(work);
            std::cout << "Rhodes replay passed " << checks << " checks.\n";
            return 0;
        }
        if (replay) {
            CHECK(fades == 9 && !dark && !registered && rate == 1.f && controls == 121);
            CHECK(money == 248000 && test.game[1777] == 0);
            std::cout << "Playtest trace replay passed " << checks << " checks.\n";
            return 0;
        }
        std::ifstream file(work / "TheBlackjackClub/logs/TheBlackjackClub.hands.log");
        std::string line;
        if (upgrade) { std::getline(file, line); CHECK(line == "prior hand"); }
        std::getline(file, line);
        CHECK(line.find("Rhodes day") != std::string::npos && line.find("net=50") != std::string::npos);
        std::cout << "Loaded shipping ASI. All " << checks << " integration checks passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
