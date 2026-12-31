#pragma once
#include "check.h"
#include "game/vm_program.h"
#include <algorithm>
#include <vector>

namespace bj::tests {
// Independent synthetic page image with the 1491.50 registration and function
// boundaries. This fixture contains no copied game code or models.
struct SkipImage {
    static constexpr int phases[] = {0, 0x4e7d, 0x4f55, 0x5467, 0x5833, 0x5d12, 0x6106,
        0x6483, 0x7464, 0x78b0, 0x7966};
    std::array<const std::byte*, 13> pages{};
    std::vector<unsigned char> memory = std::vector<unsigned char>(0x32400, 0xc1);

    void Place(int offset, std::initializer_list<int> data) {
        for (auto value : data) memory[offset++] = static_cast<unsigned char>(value);
    }
    void Setup(vm::ScriptProgram& p, Cells g) {
        p.hash = vm::kBlackjack;
        p.code_size = static_cast<unsigned>(memory.size());
        p.static_count = 3658;
        for (int i = 0; i < 13; ++i)
            pages[i] = reinterpret_cast<const std::byte*>(memory.data() + i * 0x4000);
        p.code_pages = pages.data();
        constexpr int helpers[][2]{{0x173c,1}, {0x2a6f,2}, {0x3562,2}, {0xc429,1},
            {0xd549,3}, {0xda4e,3}, {0x1b02f,2}, {0x1b969,1}, {0x1b9d6,1},
            {0x20a76,5}, {0x20b4a,2}, {0x21c85,2}, {0x21ee6,2}, {0x13535,2}, {0x18ee3,2},
            {0x222b0,1},{0x743,0},{0xaff5,2},{0xb152,2}};
        for (const auto& fn : helpers) Place(fn[0], {0x22, fn[1], fn[1] + 2, 0, 0});
        Place(0x752,{0x42,0x37,0x2c,0x84,0x22,0xe4,0x03,0x08,0x01,0x85});
        Place(0x7c8,{0x89,14,0x39,0xfc,0x20,0,0x2f,0x50,0,1});
        Place(0x20fc,{0x22,1,3,0,0,0x66,0,0x18,0xbc,6,0x09,0x39,0xf5,0xaf,0,
                      0x66,0,0x18,0x92,12,0x39,0x13,0xb0,0,0x50,1,0});
        g.Set(1478,0);
        g.Set(1477, 11);
        for (int i = 1; i <= 10; ++i) {
            g.Set(1478 + i, phases[i]);
            Place(phases[i], {0x22, 5, 7, 0, 0});
        }
        const int extra[]{0x7b58,0x7e0d,0x7fa9,0x8039};
        constexpr int small[]{0x2f,0x09,0x11,0x1d,0x42,0x62,0x4d,0x0d};
        constexpr int slots[]{1,2,3,4,5,6,7,8,9,10,1,2,2,3};
        int pc = 0x18bb;
        for (int i = 0; i < 14; ++i) {
            const int fn = i < 10 ? phases[i+1] : extra[i-10];
            const int setup = i < 10 ? 0x4f42 : i < 12 ? 0x7dfa : 0x8026;
            Place(pc, {0x66, 0}); pc += 2;
            if (slots[i] > 7) { Place(pc, {0x6d, slots[i]}); pc += 2; }
            else { Place(pc, {small[slots[i]]}); ++pc; }
            Place(pc, {0x21, fn, fn >> 8, 0, 0x39, setup, setup >> 8, 0}); pc += 8;
        }
        CHECK(pc == 0x1958);
        Place(0x1958, {0x50,1,0});
        g.Set(1499, 4);
        g.Set(2870, 19);
        g.Set(3031, 16);
        constexpr int tasks[]{0xf21d,0xf225,0xf22d,0xf264,0xf321,0xf3c1,0xf48d,0xf6cf,
            0xf818,0xf8d1,0xfa4e,0xfc84,0x100f9,0x10782,0x1087a,0x10908};
        for (int i = 0; i < 16; ++i) {
            g.Set(3032 + i, tasks[i]);
            Place(tasks[i], {0x22,2,4,0,0});
        }
        g.Set(2979, 4);
        g.Set(2983, 1);
        g.Set(3005, -1);
        g.Set(3006, -1);
        for (int i = 0; i < 4; ++i) {
            g.Set(2685 + i * 46 + 1, 1);
            g.Set(2685 + i * 46 + 6, 1);
        }
    }
};
} // namespace bj::tests
