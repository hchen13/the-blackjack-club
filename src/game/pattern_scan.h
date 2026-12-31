#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace bj {

struct PatternByte {
    std::uint8_t value{};
    bool wildcard{};
};

[[nodiscard]] std::vector<PatternByte> ParsePattern(std::string_view text);
[[nodiscard]] std::vector<std::uintptr_t> FindPatternInMainModule(
    const std::vector<PatternByte>& pattern, std::size_t maximum_matches = 2);

}  // namespace bj
