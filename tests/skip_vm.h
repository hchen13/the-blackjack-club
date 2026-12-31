#pragma once

#include "skip_image.h"
#include <utility>

namespace bj::tests {

// Small interpreter for the exact continuation instructions used by the ASI.
// Read the destination from the scene call site. Both rejected and accepted
// updates must run the original handler with its original argument order.
struct SkipVM {
    Cells g;
    bool models{true}, forwarded{}, ended{}, rebuilt{}, removed{}, updated{}, discarded{};
    int resets{}, cards{}, posted{}, facing{-1};
    int Run(const SkipImage& image) {
        const int phase = g[1472];
        const int args[] = {1738, 1};
        CHECK(g[1478 + phase] == image.phases[phase] && !g[1478]);
        int pc = 0x2107;
        const auto read = [&](int n) {
            int v{};
            for (int i = 0; i < n; ++i) v |= image.memory.at(pc++) << (8 * i);
            return v;
        };
        CHECK(read(1) == 0x39);
        pc = read(3);
        CHECK(pc == 0x18bb);
        CHECK(read(1) == 0x22 && read(1) == 2);
        const int slots = read(2);
        CHECK((slots == 4 || slots == 5) && read(1) == 0);
        int local = -1;
        std::vector<int> stack;
        auto pop = [&] {
            CHECK(!stack.empty());
            const int value = stack.back();
            stack.pop_back();
            return value;
        };
        auto popScene = [&] { CHECK(pop() == 1738); };
        for (int n = 0; n < 256; ++n) {
            switch (read(1)) {
            case 0x21: stack.push_back(read(3)); break;
            case 0x2f: stack.push_back(0); break;
            case 0x09: stack.push_back(1); break;
            case 0x11: stack.push_back(2); break;
            case 0x1d: stack.push_back(3); break;
            case 0x42: stack.push_back(4); break;
            case 0x62: stack.push_back(5); break;
            case 0x4d: stack.push_back(6); break;
            case 0x0d: stack.push_back(7); break;
            case 0x6d: stack.push_back(read(1)); break;
            case 0x41: (void)pop(); break;
            case 0x05: { int a = pop(); stack.push_back(!a); break; }
            case 0x43: { int a = pop(); int b = pop(); stack.push_back(a + b); break; }
            case 0x0b: { int a = pop(); int b = pop(); stack.push_back(a == b); break; }
            case 0x89: CHECK(read(1) == 14); stack.push_back(14); break;
            case 0x6a: CHECK(!stack.empty()); stack.push_back(stack.back()); break;
            case 0x80: { const int ptr = pop(); stack.push_back(ptr + read(1)); break; }
            case 0x5f: CHECK(read(2) == 1478); g.Set(1478, pop()); break;
            case 0x67: CHECK(slots == 5 && read(1) == 4); local = pop(); break;
            case 0x66: {
                const auto i = read(1); CHECK(i < 2 || (i == 4 && slots == 5));
                stack.push_back(i == 4 ? local : args[i]);
                break;
            }
            case 0x8b: {
                const auto delta = static_cast<short>(read(2));
                if (!pop()) pc += delta;
                break;
            }
            case 0x8c: {
                const int slot = pop() + read(2), value = pop();
                CHECK(slot == 3030);
                g.Set(slot, value);
                break;
            }
            case 0x6c: {
                const int slot = pop() + read(1);
                CHECK(slot == 1777);
                g.Set(slot, pop());
                break;
            }
            case 0x39: {
                const int target = read(3);
                if (target == 0xaff5) {
                    CHECK(g[1478 + phase] == image.phases[phase] && !g[1777] && !forwarded);
                    CHECK(pop() == 1); popScene();
                    forwarded = true;
                    break;
                }
                switch (target) {
                case 0x13535: {
                    const auto cmd = pop(); popScene();
                    stack.push_back(cmd == g[2983]); break;
                }
                case 0x18ee3: {
                    const int bit = pop(); popScene();
                    stack.push_back(g[3000] && (g[3001] & (1 << bit))); break;
                }
                case 0xb152:
                    popScene(); CHECK(pop() == 14); stack.push_back(models); break;
                case 0xc429:
                    popScene(); ended = true;
                    g.Set(3005, -1); g.Set(3006, -1); break;
                case 0x222b0: popScene(); CHECK(rebuilt); discarded = true; break;
                case 0x2a6f:
                    CHECK(pop() == 1); popScene(); removed = true; break;
                case 0x3562:
                    CHECK(pop() == 31 && pop() == 14 && removed);
                    rebuilt = true; break;
                case 0x20a76:
                    CHECK(!removed && ended && pop() == 1 && pop() == 0 && pop() == 0);
                    CHECK(pop() == cards); ++cards; popScene();
                    stack.push_back(1); break;
                case 0x20b4a: CHECK(pop() == 1); popScene(); break;
                case 0x21c85: g.Set(2984, pop()); popScene(); break;
                case 0x21ee6: {
                    const auto bit = 1 << pop(); popScene();
                    CHECK(g[3003] == 1 && g[3000] == g[2983]);
                    g.Set(2994, g[2994] | bit); g.Set(3001, g[3001] | bit); posted |= bit;
                    break;
                }
                case 0x1b02f:
                    CHECK(g[1777] == 1 && pop() == 0); popScene();
                    updated = true; g.Set(2983, 1); g.Set(2984, 0);
                    g.Set(3006, -1); g.Set(3003, 0); break;
                case 0xda4e:
                    CHECK(g[1777] == 0 && pop() == 0);
                    facing = pop(); CHECK(facing >= 0 && facing <= 4); popScene();
                    g.Set(2983, 2); break;
                case 0xd549: {
                    CHECK(!g[1777] && pop() == 0);
                    const int i = pop(); CHECK(i >= 0 && i < 4); popScene();
                    resets |= 1 << i;
                    g.Set(2685 + i * 46 + 6, 2); break;
                }
                default: throw std::runtime_error("unrecognized original helper");
                }
                break;
            }
            case 0x50: {
                CHECK(read(1) == 2 && read(1) == 0 && stack.empty() && !g[1777] && forwarded);
                return g[1478];
            }
            default: throw std::runtime_error("unrecognized continuation instruction");
            }
        }
        throw std::runtime_error("continuation did not yield");
    }
};

} // namespace bj::tests
