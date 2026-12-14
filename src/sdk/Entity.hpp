// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace nierfw::sdk {
// Game entity container (what EntityList entries point to). It owns a "behavior" object (cObj-derived)
// that holds the actual transform. This is a non-owning handle: every read goes through
// mem::safe_read, so a stale/invalid address yields nullopt instead of crashing.
class Entity {
public:
    // Field offsets FROM AutomataMP (sdk/regenny/Entity.hpp). Validated in-game on build 0x6AC89519
    // (2026-11-29): names readable for all 675 live entities, handle matches the EntityList key,
    // and the player's behavior has the exact Pl0000 vtable.
    static constexpr uintptr_t OFFSET_NAME = 0x8;      // char[32]
    static constexpr uintptr_t OFFSET_HANDLE = 0x30;   // uint32_t
    static constexpr uintptr_t OFFSET_BEHAVIOR = 0x48; // Behavior* (cObj-derived)
    static constexpr uintptr_t OFFSET_CAMERA_SUBJECT = 0x60; // what the camera's subject getter +0x385F10 returns
                                                              // (NierFramework reversing 2026-12-11; == behavior live)
    static constexpr size_t NAME_SIZE = 32;

    explicit Entity(uintptr_t address)
        : m_address{address} {}

    uintptr_t address() const { return m_address; }

    std::optional<std::string> name() const;
    std::optional<uint32_t> handle() const;
    std::optional<uintptr_t> behavior() const;

    // Address of the vtable of the behavior object (identifies its class, e.g. Pl0000).
    std::optional<uintptr_t> behavior_vtable() const;

private:
    uintptr_t m_address{};
};
} // namespace nierfw::sdk
