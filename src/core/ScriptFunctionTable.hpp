// The game's script-function registry: a circular list of nodes keyed by CRC32 of "Class.function".
// Ported from AutomataMP (https://github.com/praydog/AutomataMP), sdk/ScriptFunctions.*
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace nierfw::core::script_table {
// Node layout. FROM AutomataMP (não validado na build atual): sdk/ScriptFunctions.hpp
struct NodeLayout {
    static constexpr uintptr_t crc = 0x8;       // uint32
    static constexpr uintptr_t next = 0x10;     // node*
    static constexpr uintptr_t function = 0x20; // native function pointer
};

uint32_t crc32(std::string_view s);

// Native function registered under `name` (e.g. "BehaviorAppBase.getHp"); nullopt if not found
// or the table is unavailable. Safe to call from any thread (read-only walk, SEH-checked).
std::optional<uintptr_t> find(std::string_view name);

struct Summary {
    bool available{};
    size_t nodes{};
    size_t functions_in_code{}; // nodes whose function pointer lands in an executable section
    bool cycle_closed{};        // walk returned to the head (expected for a circular list)
};
// Walks the whole list once (diagnostics / layout validation).
Summary summarize();
} // namespace nierfw::core::script_table
