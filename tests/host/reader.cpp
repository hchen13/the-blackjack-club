#include <cstdint>

// Test stand-in for a pre-existing, cooperative short_update consumer. Contains no Poker code.
extern "C" __declspec(dllexport) void ReadEvent(void* context) {
    auto* output = *static_cast<std::uint64_t**>(context);
    *output = 1;
}
