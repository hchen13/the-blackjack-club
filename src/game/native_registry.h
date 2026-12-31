#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace bj::vm {

using NativeHandler = void (*)(void*);
inline constexpr std::size_t kNativeBucketCount = 256;

struct NativeRegistration {
    const NativeRegistration* next{};
    std::array<NativeHandler, 7> handlers{};
    unsigned int count{};
    std::array<std::uint64_t, 7> keys{};
};
static_assert(offsetof(NativeRegistration, handlers) == 0x08);
static_assert(offsetof(NativeRegistration, count) == 0x40);
static_assert(offsetof(NativeRegistration, keys) == 0x48);

struct NativeBinding {
    std::uint64_t hash;
    NativeHandler& handler;
};

struct NativeLookupStats {
    std::size_t buckets{};
    std::size_t nodes{};
    std::size_t virtual_queries{};
    std::size_t resolved{};
};

// Find each requested handler in first-match order, preserving null results for missing bindings.
[[nodiscard]] NativeLookupStats ResolveNativeBatch(
    std::uintptr_t seed_address, std::uintptr_t bucket_address,
    std::span<const NativeBinding> bindings);

}  // namespace bj::vm
