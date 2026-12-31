#include "vm_layout.h"

#include <windows.h>

namespace bj::vm {

// Capture exact bounds even when a region is not readable, so startup can deduplicate it.
MemoryRegion QueryMemoryRegion(std::uintptr_t address) {
    MEMORY_BASIC_INFORMATION info{};
    if (address == 0 || VirtualQuery(reinterpret_cast<const void*>(address), &info,
                                    sizeof(info)) != sizeof(info)) return {};
    const auto begin = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
    const auto end = begin + info.RegionSize;
    const bool accessible = info.State == MEM_COMMIT && (info.Protect & PAGE_GUARD) == 0;
    constexpr DWORD write_bits = PAGE_READWRITE | PAGE_WRITECOPY |
                                 PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    constexpr DWORD read_bits = write_bits | PAGE_READONLY | PAGE_EXECUTE_READ;
    return {begin, end, accessible && (info.Protect & read_bits) != 0,
                        accessible && (info.Protect & write_bits) != 0};
}

// Validate live VM memory without extending the startup permission cache to gameplay.
bool RegionHasAccess(const void* address, std::size_t bytes, bool write) {
    if (bytes == 0) return false;
    const auto start = reinterpret_cast<std::uintptr_t>(address);
    return QueryMemoryRegion(start).Allows(start, bytes, write);
}

} // namespace bj::vm
