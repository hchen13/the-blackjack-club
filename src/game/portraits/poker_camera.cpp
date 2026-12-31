#include "../bindings.h"

#include <windows.h>
#include <bcrypt.h>
#include <memory>

namespace bj {
namespace {
// Poker 0.12.1 observes bjack_sp only until the join message. Newer releases can
// have different rules. Recognize the published file once, outside any VM callback.
bool PublishedCamera(HMODULE module) {
    constexpr DWORD bytes = 563200;
    constexpr std::array<UCHAR, 32> release{
        0x93, 0x79, 0xb1, 0xb1, 0x35, 0x22, 0x04, 0x37, 0x10, 0xfb, 0xca, 0xc8, 0x8a, 0x17, 0xa8, 0xd3,
        0x8a, 0x91, 0x0c, 0x12, 0x3c, 0x6a, 0xde, 0x8b, 0xa7, 0x65, 0xc8, 0x12, 0xf9, 0x9b, 0xf4, 0x96};
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    const auto file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    DWORD count{};
    std::unique_ptr<UCHAR[]> data(new (std::nothrow) UCHAR[bytes]);
    const bool read = data && GetFileSizeEx(file, &size) && size.QuadPart == bytes &&
        ReadFile(file, data.get(), bytes, &count, nullptr) && count == bytes;
    CloseHandle(file);
    std::array<UCHAR, 32> digest{};
    return read && BCRYPT_SUCCESS(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, data.get(), bytes,
                                             digest.data(), static_cast<ULONG>(digest.size()))) &&
           digest == release;
}
} // namespace

bool Bindings::IdentifyPokerCamera() {
    const auto module = GetModuleHandleW(L"ThePokerClub.asi");
    pokerCamera_ = module && PublishedCamera(module) ? reinterpret_cast<std::uintptr_t>(module) : 0;
    return pokerCamera_ != 0;
}

// Match the callbacks actually registered in the two script tables by our published
// 0.12.1 build. These relative identities are comparisons only. No code, data or
// function addresses are fetched from the companion. Retain each real predecessor.
Slot Bindings::PhotoSlot(const vm::ScriptProgram& program, PhotoRoute role,
                         Handler stock, Handler callback) const {
    if (!stock || !callback) return {};
    constexpr std::array<std::uintptr_t, 5> identities{
        0x17650, 0x17550, 0x17220, 0x170c0, 0x170c0};
    const auto index = static_cast<std::size_t>(role);
    const bool reader = role == PhotoRoute::CameraRead || role == PhotoRoute::TableRead;
    Slot result;
    for (unsigned i = 0; i < program.native_count; ++i) {
        auto* cell = reinterpret_cast<Handler*>(program.natives + i);
        const auto registered = reinterpret_cast<std::uintptr_t>(*cell);
        const bool companion = pokerCamera_ && registered - pokerCamera_ == identities[index];
        if (*cell != stock && !companion) continue;
        // Poker attaches the three camera stages together. Its two readers can still
        // be stock before the first successful isolated save for the respective table.
        if (result.cell || (pokerCamera_ && !reader && !companion)) return {};
        result = {cell, *cell, callback};
    }
    return result;
}

} // namespace bj
