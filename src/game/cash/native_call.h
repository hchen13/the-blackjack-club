#pragma once

#include "../vm_layout.h"

#include <initializer_list>

namespace bj::cash {

// Invoke a scalar on the owning VM thread without overwriting the caller's native buffer.
inline std::uint64_t Invoke(void (*native)(void*), std::initializer_list<std::uint64_t> args) {
    std::uint64_t result{};
    struct alignas(16) {
        vm::NativeContext call;
        std::uint32_t vector_count{};
        std::array<void*, 4> vector_targets{};
        alignas(16) std::array<std::byte, 64> vectors{};
    } context{{&result, static_cast<unsigned int>(args.size()), args.begin()}};
    native(&context.call);
    return result;
}

} // namespace bj::cash
