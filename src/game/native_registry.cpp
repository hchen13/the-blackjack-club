#include "native_registry.h"
#include "vm_layout.h"

#include <bit>
#include <iterator>
#include <map>
#include <vector>

namespace bj::vm {
namespace {

using Buckets = std::array<const NativeRegistration*, kNativeBucketCount>;
constexpr int kMaxChainLinks = 64;

// Share permissions only during this synchronous scan, never across game ticks.
class StartupRegions {
public:
    // Reuse an earlier query only if it covers the address and all requested bytes.
    bool CanRead(std::uintptr_t address, std::size_t bytes) {
        if (address == 0) return false;
        const auto after = regions_.upper_bound(address);
        if (after != regions_.begin()) {
            const auto& region = std::prev(after)->second;
            if (region.Contains(address)) return region.Allows(address, bytes);
        }
        ++queries;
        const auto region = QueryMemoryRegion(address);
        if (!region.Contains(address)) return false;
        regions_.emplace(region.begin, region); // Remember unreadable ranges as well.
        return region.Allows(address, bytes);
    }

    std::size_t queries{};

private:
    std::map<std::uintptr_t, MemoryRegion> regions_;
};

struct PendingBinding {
    std::uint64_t key;
    NativeHandler* destination;
};

// Precompute exactly the same encoded keys that the old lookup used.
std::vector<PendingBinding> MakePending(std::uint64_t seed,
                                       std::span<const NativeBinding> bindings) {
    const auto mixed = std::rotl(seed, 27);
    const auto rotation = static_cast<int>(mixed & 31) + 1;
    std::vector<PendingBinding> pending;
    pending.reserve(bindings.size());
    for (const auto& binding : bindings) {
        const auto key = mixed ^ std::rotr(std::rotl(~binding.hash, 32), rotation);
        pending.push_back({key, &binding.handler});
    }
    return pending;
}

// Consume each key on its first occurrence, including a null handler.
void MatchNode(const NativeRegistration& node, std::span<PendingBinding> pending,
               NativeLookupStats& stats, std::size_t& remaining) {
    for (std::size_t i = 0; i < node.count; ++i) {
        for (auto& binding : pending) {
            if (!binding.destination || binding.key != node.keys[i]) continue;
            *binding.destination = node.handlers[i];
            binding.destination = nullptr;
            stats.resolved += node.handlers[i] != nullptr;
            --remaining;
        }
    }
}

}  // namespace

// Walk the registry once while keeping the original bounds and traversal priority.
NativeLookupStats ResolveNativeBatch(std::uintptr_t seed_address, std::uintptr_t bucket_address,
                                     std::span<const NativeBinding> bindings) {
    NativeLookupStats stats;
    for (const auto& binding : bindings) binding.handler = nullptr;
    if (bindings.empty()) return stats;
    StartupRegions memory;
    if (memory.CanRead(seed_address, sizeof(std::uint64_t)) &&
        memory.CanRead(bucket_address, sizeof(Buckets))) {
        auto pending = MakePending(Read<std::uint64_t>(seed_address), bindings);
        const auto buckets = Read<Buckets>(bucket_address);
        auto remaining = pending.size();
        for (auto* node : buckets) {
            if (remaining == 0) break;
            ++stats.buckets;
            for (int link = 0; node && link < kMaxChainLinks && remaining != 0; ++link) {
                ++stats.nodes;
                const auto address = reinterpret_cast<std::uintptr_t>(node);
                if (!memory.CanRead(address, sizeof(NativeRegistration))) break;
                const auto entry = Read<NativeRegistration>(address);
                if (entry.count > entry.keys.size()) break;
                MatchNode(entry, pending, stats, remaining);
                node = entry.next;
            }
        }
    }
    stats.virtual_queries = memory.queries;
    return stats;
}

}  // namespace bj::vm
