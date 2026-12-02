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
// Playable character, from cObj::model_index (sdk/Offsets.hpp).
enum class Character { Unknown, TwoB, NineS, A2 };
const char* to_string(Character c); // "2B", "9S", "A2", "unknown"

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

    // Raw field reads (any thread; SEH-checked). Same values the game's getHp/getHpMax return.
    std::optional<int32_t> hp() const;
    std::optional<int32_t> hp_max() const;
    std::optional<int32_t> level() const;
    std::optional<int32_t> max_level() const;
    std::optional<uint32_t> model_id() const;
    std::optional<int32_t> weapon_set() const; // active weapon set: 0 = set 1, 1 = set 2
    std::optional<int32_t> pod() const;        // active Pod: 0 = A, 1 = B, 2 = C
    Character character() const;

    // Game thread only (callers check core::game_thread::is_game_thread()). Clamped to 0..hp_max.
    bool set_hp(int32_t hp) const;

private:
    Player(Entity entity, uintptr_t behavior)
        : m_entity{entity}
        , m_behavior{behavior} {}

    Entity m_entity;
    uintptr_t m_behavior{};
};

// Why Player::get() returned nullopt (for UI/diagnostics).
const char* player_unavailable_reason();

// Global player stats (PlayerMoney / PlayerExp anchors), shared by every character. nullopt if the anchor failed.
std::optional<int32_t> money();
std::optional<int32_t> experience();
// Game thread only. Negative values are clamped to 0.
bool set_money(int32_t value);

// Equipped weapons (PlayerWeapons anchor): item ids of [set][0 = light attack, 1 = heavy attack], -1 = empty slot.
struct EquippedWeapons {
    int32_t ids[2][2];
};
std::optional<EquippedWeapons> equipped_weapons();

// Program id equipped on each Pod (PlayerPodPrograms anchor): [0] = Pod A, [1] = Pod B, [2] = Pod C.
// Raw ids; seen live: 24 = Scanner, 1 = Laser. TODO(reversing): names of the other ids.
struct PodPrograms {
    int32_t ids[3];
};
std::optional<PodPrograms> pod_programs();
} // namespace nierfw::sdk
