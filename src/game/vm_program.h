#pragma once

#include "vm_layout.h"

namespace bj::vm {

struct ScriptProgram {
    std::byte base[0x10];
    const std::byte* const* code_pages;
    std::uint32_t global_version;
    std::uint32_t code_size;
    std::uint32_t argument_count;
    std::uint32_t static_count;
    std::uint32_t global_count;
    std::uint32_t native_count;
    void* statics;
    void* globals;
    void** natives;
    std::uint32_t procedure_count;
    std::uint32_t padding;
    const void* procedures;
    std::uint32_t hash;
    std::uint32_t references;
};
static_assert(offsetof(ScriptProgram, natives) == 0x40);
static_assert(offsetof(ScriptProgram, hash) == 0x58);

} // namespace bj::vm
