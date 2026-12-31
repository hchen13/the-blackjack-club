#pragma once
#include "check.h"
#include "game/bindings.h"

#include <bit>
#include <cstring>
#include <string>

namespace photos {
using namespace bj;
using namespace bj::vm;
using Word = std::uint64_t;
using Script = std::array<Handler, 456>;
using Camera = std::array<Handler, 6>;

inline Word player = 100;
inline std::array<Word, 28> manager{};
inline std::array<std::string, 16> hud{};
inline bool posters{}, disabled{}, foreign{}, companion{}, badName{}, stalled{};
inline int lastWrite = -1, lastRead = -1, clones{}, renders{}, removed{};
inline std::array<const char*, 7> textures{
    "head_PEDSHOT_LOCAL_INDEX_SPM_0", "head_PEDSHOT_LOCAL_INDEX_SPM_1", "head_PEDSHOT_LOCAL_INDEX_SPM_2",
    "head_PEDSHOT_LOCAL_INDEX_SPM_3", "", "", "head_PEDSHOT_LOCAL_INDEX_SPM_6"};

inline void Clone(void* p) {
    const auto& n = *static_cast<NativeContext*>(p);
    ++clones;
    *n.result = n.arguments[0] + 5000;
}
inline void Render(void* p) { ++renders; *static_cast<NativeContext*>(p)->result = 1; }
inline void Save(void* p) {
    const auto& n = *static_cast<NativeContext*>(p);
    lastWrite = static_cast<int>(n.arguments[1]);
    *n.result = 1;
}
inline void ReadPhoto(void* p) {
    const auto& n = *static_cast<NativeContext*>(p);
    lastRead = static_cast<int>(n.arguments[0]);
    *n.result = reinterpret_cast<Word>(textures.at(badName ? 0 : lastRead));
}
inline void OtherReader(void* p) { *static_cast<NativeContext*>(p)->result = 42; }
inline void Remove(void* p) {
    ++removed;
    *reinterpret_cast<Word*>(static_cast<NativeContext*>(p)->arguments[0]) = 0;
}
inline void Owns(void* p) {
    const auto& n = *static_cast<NativeContext*>(p);
    *n.result = n.arguments[0] > 5000;
}

// Mock only the physical cache and the string fields consumed by the native player rows.
inline Word Invoke(Word id, const Word* args) {
    switch (id) {
    case 0x1E7130793AAAAB8DULL: return args[0] > 0 && args[0] < hud.size();
    case 0x3D290B5FFA7C5151ULL: return reinterpret_cast<Word>(hud.at(args[0]).c_str());
    case 0xE1BD342F2872AEE9ULL: hud.at(args[0]) = reinterpret_cast<const char*>(args[1]); return 0;
    case 0xA0BC8FAED8CFEB3CULL: return args[0] > 0;
    case 0x356F9FB0698C1FEBULL:
        if (stalled && (args[0] == 0 || args[0] == 6)) return 0;
        return reinterpret_cast<Word>(textures.at(args[0]));
    case 0xE2C3CEC3C0903A00ULL: return args[0] && *reinterpret_cast<const char*>(args[0]);
    default: return 0;
    }
}

inline void Seat(layout::Cells g, int seat, int actor) {
    g.Set(2685 + seat * 46, actor);
    g.Set(3463 + seat * 2, 1);
    const int dict = 2 + seat * 2;
    g.Set(3275 + seat * 38, dict);
    g.Set(3276 + seat * 38, dict + 1);
    hud[dict] = "minigames_hud";
    hud[dict + 1] = "avatar_generic";
}

inline void Open(layout::Cells g, int human) {
    g.Set(14, 1);
    g.Set(23, human);
    g.Set(1352, human);
    g.Set(3238, 1);
    g.Set(3272, 4);
    g.Set(3462, 4);
    for (int i = 0; i < 4; ++i) {
        g.Set(3463 + i * 2, 0);
        g.Set(2685 + i * 46, 0);
    }
    hud = {};
    manager = {};
    manager[0] = 1;
    manager[14] = 6;
    manager[27] = 1;
    manager[10] = static_cast<unsigned>(-1);
    manager[11] = static_cast<unsigned>(g[3520]);
    manager[12] = static_cast<unsigned>(g[3521]);
    manager[13] = std::bit_cast<unsigned>(g.Real(3522) - 2.f);
    constexpr char label[] = "MINIGAME_PROFILE_PHOTO";
    std::memcpy(&manager[2], label, sizeof(label));
    Seat(g, human, 100);
    Seat(g, 3, 444);
}

inline bool Visible(int seat) {
    const auto* photo = textures[posters && seat == 0 ? 6 : seat];
    return hud.at(2 + seat * 2) == photo && hud.at(3 + seat * 2) == photo;
}

// The VM writes the native result back to argument zero. Exercise the real ASI callbacks in that ABI.
inline Word Native(Handler fn, std::initializer_list<Word> args) {
    Word values[8]{};
    std::copy(args.begin(), args.end(), values);
    NativeContext call{values, static_cast<unsigned>(args.size()), values};
    fn(&call);
    CHECK(call.arguments == values);
    return values[0];
}

struct Scenario {
    const Script& table;
    const Camera& camera;
    Word& current;
    Word tableThread, cameraThread;
    layout::Cells game;
    std::uint8_t& threadId;

    void Shoot(int seat, unsigned actor, bool queued = true) const {
        const auto bit = 1u << seat;
        if (queued) {
            CHECK((manager[22] & bit) && !(manager[23] & bit));
            CHECK(manager[15 + seat] == actor);
        }
        current = cameraThread;
        manager[10] = seat;
        manager[15 + seat] = actor;
        manager[22] |= bit;
        manager[0] = 2;
        const auto clone = Native(camera[2], {actor, 0, 1, 1});
        CHECK(clone == 5000 + actor);
        manager[21] = clone;
        manager[0] = 3;
        const auto label = reinterpret_cast<Word>(&manager[2]);
        CHECK(Native(camera[3], {label, clone, 0}));
        manager[0] = 4;
        CHECK(Native(camera[4], {label, static_cast<Word>(seat), 1, 1}));
        const int expected = posters && seat == 0 ? 6 : seat;
        CHECK(lastWrite == expected && manager[10] == static_cast<Word>(seat));
        manager[0] = 6;
        manager[21] = 0;
        manager[26] = 1;
        const auto index = static_cast<Word>(seat);
        CHECK(Native(camera[5], {index, 1}) && lastRead == expected);
        manager[23] |= bit;
        manager[0] = 1;
        manager[10] = static_cast<unsigned>(-1);
        current = tableThread;
        CHECK(Native(table[4], {index, 1}) && lastRead == expected);
        if (expected == 6) {
            badName = true;
            CHECK(!Native(table[4], {0, 1}));
            badName = false;
            CHECK(Native(table[4], {0, 3}) && lastRead == 0);
            current = 0;
            CHECK(Native(camera[5], {0, 1}) && lastRead == 0);
            current = tableThread;
        }
    }

    // Recreate the Rhodes session. First the hero occupies two with an NPC at four,
    // then one joins. The thread address is recycled for a return at seat three.
    bool Advance(int step) const {
        switch (step) {
        case 0:
            if (companion || foreign || disabled) {
                CHECK(camera[2] == Clone && camera[3] == Render && camera[4] == Save && camera[5] == ReadPhoto);
                CHECK(table[4] == (foreign ? OtherReader : ReadPhoto));
                return false;
            }
            CHECK(camera[2] != Clone && camera[3] != Render && camera[4] != Save && camera[5] != ReadPhoto);
            CHECK(table[4] != ReadPhoto);
            threadId = 79;
            Open(game, 1);
            Shoot(1, 100, false);
            Shoot(3, 444, false);
            break;
        case 1:
            CHECK(Visible(1) && Visible(3) && !Visible(0));
            Seat(game, 0, 333);
            break;
        case 2:
            Shoot(0, 333);
            break;
        case 3:
            CHECK(Visible(0) && Visible(1) && Visible(3));
            threadId = 86;
            Open(game, 2);
            Seat(game, 0, 333);
            CHECK(!Visible(0) && !Visible(2) && !Visible(3));
            break;
        case 4:
            Shoot(2, 100);
            break;
        case 5:
            CHECK(Visible(2));
            Shoot(3, 444);
            break;
        case 6:
            CHECK(Visible(2) && Visible(3));
            Shoot(0, 333);
            break;
        case 7:
            CHECK(Visible(0) && Visible(2) && Visible(3) && !Visible(1));
            Seat(game, 0, 555);
            break;
        case 8:
            CHECK(!Visible(0));
            Shoot(0, 555);
            break;
        case 9:
            CHECK(Visible(0) && Visible(2) && Visible(3));
            CHECK(clones == 7 && renders == 7 && !removed);
            Seat(game, 3, 444);
            Sleep(800);
            break;
        case 10:
            CHECK(Visible(3) && clones == 7);
            manager[11] = 0;
            Seat(game, 1, 666);
            break;
        case 11:
            CHECK(!Visible(1) && !(manager[22] & 2));
            // Reproduce a successful write that stalls in the native cache. No HUD row is ready.
            threadId = 91;
            Open(game, 2);
            Seat(game, 0, 333);
            Shoot(0, 333, false);
            manager[0] = 6;
            manager[10] = manager[23] = 0;
            manager[17] = 100;
            manager[18] = 444;
            manager[22] = 13;
            stalled = true;
            break;
        case 12:
            CHECK(manager[0] == 6 && !Visible(0));
            Sleep(800);
            break;
        case 13:
            CHECK(manager[0] == 1 && manager[22] == 12 && !Visible(0));
            Shoot(2, 100);
            break;
        case 14:
            CHECK(Visible(2) && !Visible(0));
            Shoot(3, 444);
            break;
        case 15:
            CHECK(Visible(2) && Visible(3) && !Visible(0));
            CHECK(manager[22] == 12 && manager[23] == 12);
            stalled = false;
            Sleep(350);
            break;
        case 16:
            CHECK(Visible(2) && Visible(3) && Visible(0));
            CHECK(manager[22] == 13 && manager[23] == 13);
            CHECK(clones == 10 && renders == 10);
            return false;
        default: throw std::runtime_error("portrait test loop overrun");
        }
        Sleep(175);
        return true;
    }
};
} // namespace photos
