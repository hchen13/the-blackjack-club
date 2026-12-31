#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace bj::portraits {

// These numbers are components of a texture key, never queue indices or bit positions.
constexpr int kStoryPhotoCache = 1;
constexpr int kIsolatedPhotoIndex = 6;

// Keep the poster's key untouched only when both stock readers can follow the redirected write.
inline bool IsolatePhoto(bool bounties, bool verified, int seat, int cache_type) {
    return bounties && verified && seat == 0 && cache_type == kStoryPhotoCache;
}

// Keep both stock and mod reads pinned to the last accepted write, not the last attempted one.
inline int PhotoIndex(int seat, int cache_type, bool isolated) {
    return isolated && seat == 0 && cache_type == kStoryPhotoCache ? kIsolatedPhotoIndex : seat;
}

// A known slot name is insufficient if it refers to the bounty target or another seated player.
inline bool MatchesPhotoIndex(std::string_view name, int index) {
    return index != kIsolatedPhotoIndex || name.ends_with("_PEDSHOT_LOCAL_INDEX_SPM_6");
}

// The HUD has a 64-byte name field. Never search beyond it for a terminator.
inline bool IsIsolatedName(const char* name) {
    if (!name) return false;
    for (std::size_t n = 0; n < 64; ++n) {
        if (!name[n]) return MatchesPhotoIndex({name, n}, kIsolatedPhotoIndex);
    }
    return false;
}

// Only replace the native's argument pointer. The VM may use argument zero to receive the result.
template<std::size_t Count, std::size_t Index, class Context, class Handler>
void CallIsolatedPhoto(Context& call, Handler original) {
    static_assert(Index < Count);
    std::array<std::uint64_t, Count> copy;
    const auto* arguments = call.arguments;
    std::memcpy(copy.data(), arguments, sizeof(copy));
    copy[Index] = kIsolatedPhotoIndex;
    call.arguments = copy.data();
    original(&call);
    call.arguments = arguments;
}

} // namespace bj::portraits
