// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "Entity.hpp"
#include "Math.hpp"

namespace nierfw::sdk {
// The entity the player currently controls (2B / 9S / A2), whose behavior is a Pl0000.
class Player {
public:
    // Behavior (cModel) field offsets. FROM AutomataMP (não validado na build atual): sdk/regenny/Model.hpp
    // In-game on build 0x6AC89519 the values are plausible; still to confirm they track movement.
    static constexpr uintptr_t OFFSET_POSITION = 0x50; // Vector4f
    static constexpr uintptr_t OFFSET_FACING = 0x94;   // float, yaw angle (radians)

    // nullopt if any link of the chain is missing: anchors not resolved, no player spawned (menus,
    // loading), or the controlled entity's behavior is not a Pl0000 (vtable check).
    static std::optional<Player> get();

    const Entity& entity() const { return m_entity; }
    uintptr_t behavior() const { return m_behavior; }

    std::optional<Vector4f> position() const;
    std::optional<float> facing() const;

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
