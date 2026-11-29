// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "Entity.hpp"

namespace nierfw::sdk {
// Global handle -> Entity table.
//
// Layout, validated on build 0x6AC89519 by disassembling the game code that uses it
// (initializer +0x7464E0, lookup matched by the primary anchor, removal at +0x745E63):
//   [global-0x10] uint32 capacity  (removal: cmp ecx, dword [EntityList-0x10]; initializer stores 0x4000)
//   [global-0x0C] uint32 count     (removal: dec dword [EntityList-0xC]; initializer zeroes it)
//   [global]      Entry* entries   (initializer: mov [EntityList], rax after allocating 0x40000 bytes)
//   Entry = { uint32 handle; pad; Entity* entity } = 16 bytes
//     (lookup: shl rcx,4 / mov eax,[rcx] / xor eax,edx / test eax,0xFFFFFF00 / mov rax,[rcx+8])
//   index of a handle = (uint16_t)(handle >> 8)  (removal: sar edi,8 / movzx ecx,di)
// NOTE: AutomataMP read capacity+count as one value at -0x10; they are two uint32 fields.
class EntityList {
public:
    struct Entry {
        uint32_t handle;
        uint32_t pad;
        uintptr_t entity;
    };
    static_assert(sizeof(Entry) == 0x10);

    // False until the EntityList anchor resolved and the game allocated the table.
    static bool available();

    static std::optional<uint32_t> capacity();
    // Number of live entities, as tracked by the game.
    static std::optional<uint32_t> count();

    // Same check the game does: the entry's handle must match in its upper 24 bits.
    static std::optional<Entity> get_by_handle(uint32_t handle);

    // Visits every non-empty entry. Stops early if fn returns false.
    static void for_each(const std::function<bool(const Entry&)>& fn);

    // Handle of the entity currently controlled by the player (CurrentPlayerHandle anchor).
    static std::optional<uint32_t> current_player_handle();

private:
    static std::optional<uintptr_t> entries();
};
} // namespace nierfw::sdk
