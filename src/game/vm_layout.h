#pragma once

#include <cstdint>

#include <array>
#include <cstring>
#include <string_view>

namespace bj::vm {

constexpr std::uint32_t Joaat(std::string_view text) {
    std::uint32_t hash = 0;
    for (const unsigned char byte : text) {
        hash += byte;
        hash += hash << 10U;
        hash ^= hash >> 6U;
    }
    hash += hash << 3U;
    hash ^= hash >> 11U;
    return hash + (hash << 15U);
}

constexpr auto kBlackjack = Joaat("bjack_sp");
constexpr std::uintptr_t kThreadId = 0x08;
constexpr std::uintptr_t kThreadHash = 0x0c;
constexpr std::uintptr_t kThreadState = 0x10;
constexpr std::uintptr_t kThreadStack = 0x6b8;
struct NativeContext {
    std::uint64_t* result;
    unsigned int argument_count;
    const std::uint64_t* arguments;
};
static_assert(offsetof(NativeContext, arguments) == 0x10);

struct MemoryRegion {
    std::uintptr_t begin{};
    std::uintptr_t end{};
    bool readable{};
    bool writable{};

    // Use a half-open interval so a neighboring page never borrows these permissions.
    [[nodiscard]] bool Contains(std::uintptr_t address) const {
        return address >= begin && address < end;
    }

    // Reject reads or writes that would cross the verified region boundary.
    [[nodiscard]] bool Allows(std::uintptr_t address, std::size_t bytes, bool write = false) const {
        return bytes != 0 && Contains(address) && bytes <= end - address &&
            (write ? writable : readable);
    }
};

// Describe a contiguous memory region, including inaccessible regions.
[[nodiscard]] MemoryRegion QueryMemoryRegion(std::uintptr_t address);
// Validate one contiguous VM memory range before touching it.
[[nodiscard]] bool RegionHasAccess(const void* address, std::size_t bytes, bool write = false);

// Read a VM value without alignment or aliasing assumptions.
template<typename T>
T Read(std::uintptr_t address) {
    T result;
    std::memcpy(&result, reinterpret_cast<const void*>(address), sizeof(T));
    return result;
}

// Read the integer portion of a VM cell.
inline int Local(std::uintptr_t stack, int index) { return Read<int>(stack + 8ULL * index); }

// Camera bitfields share an eight-byte VM slot. Keep its high half unchanged.
inline void SetLocal(std::uintptr_t stack, int index, int value) {
    std::memcpy(reinterpret_cast<void*>(stack + 8ULL * index), &value, sizeof(value));
}

} // namespace bj::vm
