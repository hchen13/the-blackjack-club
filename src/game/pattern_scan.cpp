#include "pattern_scan.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <charconv>
#include <cstring>
#include <stdexcept>
#include <string>

namespace bj {

// Decode a signature and its wildcard bytes once during startup.
std::vector<PatternByte> ParsePattern(std::string_view text) {
    std::vector<PatternByte> result;
    std::size_t cursor = 0;
    while (cursor < text.size()) {
        while (cursor < text.size() && text[cursor] == ' ') {
            ++cursor;
        }
        if (cursor >= text.size()) {
            break;
        }
        const auto end = text.find(' ', cursor);
        const auto token = text.substr(
            cursor, end == std::string_view::npos ? text.size() - cursor
                                                  : end - cursor);
        if (token == "?" || token == "??") {
            result.push_back({0, true});
        } else {
            if (token.size() != 2) {
                throw std::invalid_argument("invalid pattern token");
            }
            unsigned int value = 0;
            const auto parse = std::from_chars(token.data(), token.data() + 2,
                                               value, 16);
            if (parse.ec != std::errc{}) {
                throw std::invalid_argument("invalid hex pattern token");
            }
            result.push_back({static_cast<std::uint8_t>(value), false});
        }
        cursor = end == std::string_view::npos ? text.size() : end + 1;
    }
    if (result.empty()) {
        throw std::invalid_argument("empty pattern");
    }
    return result;
}

// Search only executable sections for a bounded number of signature matches.
std::vector<std::uintptr_t> FindPatternInMainModule(
    const std::vector<PatternByte>& pattern, std::size_t maximum_matches) {
    const auto anchor = std::ranges::find_if(pattern, [](const auto& byte) {
        return !byte.wildcard;
    });
    if (anchor == pattern.end() || maximum_matches == 0) return {};
    const auto anchor_offset = static_cast<std::size_t>(anchor - pattern.begin());
    MODULEINFO info{};
    if (!GetModuleInformation(GetCurrentProcess(), GetModuleHandleW(nullptr),
                              &info, sizeof(info))) {
        return {};
    }
    const auto* base = static_cast<const std::uint8_t*>(info.lpBaseOfDll);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return {};
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
        base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return {};
    }

    std::vector<std::uintptr_t> matches;
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned int section_index = 0;
         section_index < nt->FileHeader.NumberOfSections; ++section_index) {
        const auto& current = section[section_index];
        if ((current.Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) {
            continue;
        }
        const auto* section_base = base + current.VirtualAddress;
        const auto section_size = static_cast<std::size_t>(current.Misc.VirtualSize);
        if (section_size < pattern.size()) {
            continue;
        }
        const auto last_offset = section_size - pattern.size();
        for (std::size_t offset = 0; offset <= last_offset; ++offset) {
            const auto* found = static_cast<const std::uint8_t*>(std::memchr(
                section_base + offset + anchor_offset, anchor->value,
                last_offset - offset + 1));
            if (found == nullptr) break;
            offset = static_cast<std::size_t>(found - section_base) - anchor_offset;
            bool matched = true;
            for (std::size_t index = 0; index < pattern.size(); ++index) {
                if (!pattern[index].wildcard &&
                    section_base[offset + index] != pattern[index].value) {
                    matched = false;
                    break;
                }
            }
            if (matched) {
                matches.push_back(
                    reinterpret_cast<std::uintptr_t>(section_base + offset));
                if (matches.size() >= maximum_matches) {
                    return matches;
                }
            }
        }
    }
    return matches;
}

}  // namespace bj
