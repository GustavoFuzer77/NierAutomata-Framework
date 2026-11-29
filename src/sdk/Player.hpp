// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "Entity.hpp"
#include "Math.hpp"
#include "Objects.hpp"

namespace nierfw::sdk {
// The entity the player currently controls (2B / 9S / A2), whose behavior is a Pl0000.
class Player {
public:
    // Transform fields live in cModel (sdk/Offsets.hpp).

    // nullopt if any link of the chain is missing: anchors not resolved, no player spawned (menus,
    // loading), or the controlled entity's behavior is not a Pl0000 (vtable check).
    static std::optional<Player> get();

    const Entity& entity() const { return m_entity; }
    uintptr_t behavior() const { return m_behavior; }

    std::optional<Vector4f> position() const;
    std::optional<float> facing() const;
    Pl0000 pl() const { return Pl0000{m_behavior}; }

private:
    Player(Entity entity, uintptr_t behavior)
        : m_entity{entity}
        , m_behavior{behavior} {}

    Entity m_entity;
    uintptr_t m_behavior{};
};

// Why Player::get() returned nullopt (for UI/diagnostics).
const char* player_unavailable_reason();
} // namespace nierfw::sdk
