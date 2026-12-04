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

    // Game thread only (callers check core::game_thread::is_game_thread()). Clamped to 0..hp_max. Writes the real hp
    // (Pl0000::health_real) and its per-frame copy (BehaviorAppBase::health).
    bool set_hp(int32_t hp) const;

    // Lock-on: whether a target is locked, and its entity handle (nullopt when not locked or the target is gone).
    bool locked_on() const;
    std::optional<uint32_t> target() const;

    // Invincibility: the game's own timer (frames, counts down; > 0 = no damage). Any thread to read.
    std::optional<float> invincible_frames() const;
    bool set_invincible_frames(float frames) const; // game thread only

    // Flashlight. Game thread only to change: calls the game's Pl0000.onFlashLight / offFlashLight.
    std::optional<bool> flashlight() const;
    bool set_flashlight(bool on) const;

    // Outfit (Pl0000::costume). Values by character, from the game's mesh update (+0x51BA40), each needing a mesh:
    // 2B 0 = normal (Body), 1 = DLC (DLC_Body), 2 = Armor_Body + Armor_Head, 3 = Armor_Body only;
    // 9S / A2 0 = normal (Body), 1 = DLC (DLC_Body). See costume_mesh().
    std::optional<int32_t> costume() const;
    // Calls the game's setter (PlayerSetCostume anchor), which also stores the choice for the next spawn / load.
    // animate = the menu's way (change effect + action 0xAB); false = switch at once. Game thread only. False if the
    // value is not valid for this character, its mesh is missing (DLC not installed), or the anchor failed.
    bool set_costume(int32_t costume, bool animate) const;

private:
    Player(Entity entity, uintptr_t behavior)
        : m_entity{entity}
        , m_behavior{behavior} {}

    Entity m_entity;
    uintptr_t m_behavior{};
};

// The AI partner the player can switch to: the Pl0000 whose control type is 1 (buddy). nullopt if there is none.
std::optional<uint32_t> partner_handle();
// Switches control to the partner (2B <-> 9S) with the game's own Pl0000.changePlayer, called on the partner, the way
// the game does it (validated live 2026-12-04: camera, combat and hacking followed). Game thread only. False without a
// partner or if the call failed.
bool swap_player();

// Mesh an outfit needs on that character (nullptr = not a valid outfit for it).
const char* costume_mesh(Character c, int32_t costume);

// Why Player::get() returned nullopt (for UI/diagnostics).
const char* player_unavailable_reason();

// Global player stats (PlayerMoney / PlayerExp anchors), shared by every character. nullopt if the anchor failed.
std::optional<int32_t> money();
std::optional<int32_t> experience();
// Game thread only. Negative values are clamped to 0.
bool set_money(int32_t value);

// Equipped weapons (PlayerWeapons anchor): item ids of [set][0 = light attack, 1 = heavy attack], -1 or 0 = empty.
// The game keeps a second table at +0x14 for 9S (model 0x10200 / 0x10203, see +0x9409D9); the current character's
// table is used.
struct EquippedWeapons {
    int32_t ids[2][2];
};
std::optional<EquippedWeapons> equipped_weapons();

// Program id equipped on each Pod (PlayerPodPrograms anchor): [0] = Pod A, [1] = Pod B, [2] = Pod C.
// Raw ids; names: text::pod_program_name (24 = "A170: Scanner", 1 = "R010: Laser").
struct PodPrograms {
    int32_t ids[3];
};
std::optional<PodPrograms> pod_programs();

// Upgrade level (1..4, the smith's Pod upgrades) of Pod A, B, C (PodLevels anchor). The table always has 3 entries,
// also for a Pod the player does not have yet. TODO(reversing): where the game marks a Pod as obtained.
struct PodLevels {
    int32_t levels[3];
};
std::optional<PodLevels> pod_levels();

// Pod skin of the current character as an item id (952 = Cardboard Pod...), -1 = default look; nullopt without
// player / anchor. Every Pod of a character shares it (PodSkins anchor, one entry per character; A2 validated live,
// TODO(reversing): 2B = entry 0 and 9S = entry 1 come from code only).
std::optional<int32_t> pod_skin();

// Writes (game thread only). Both were tested live on 2026-12-02 by writing the arrays directly:
// - a Pod program applies immediately (the game reads it when the program is used); 0 = no program, 1..24 = programs
//   (the owned-program list holds item ids 2001..2024; any id in that range works, owned or not);
// - a weapon change shows up after the next pause / menu close. Calling PlayerCreateWeapons directly from the game
//   thread crashed the game a moment later (2026-12-02): the game only calls it while paused, on menu close, between
//   other calls (+0x940906). TODO(reversing): reproduce that sequence to apply weapons immediately. Only ids from known_weapon_ids() or -1 (empty) are accepted: an unknown id could crash.
bool set_pod_program(int pod, int32_t program_id);              // pod: 0 = A, 1 = B, 2 = C
bool set_weapon(int set, int slot, int32_t weapon_id);          // set 0/1, slot 0 = light / 1 = heavy, -1 = empty
bool is_known_weapon(int32_t weapon_id);

// Sets the hp of any character behavior (BehaviorAppBase: enemies, NPCs, the player), clamped to 0..hp_max. For a
// Pl0000 it also writes the real value (Pl0000::health_real). Game thread only (false elsewhere or if not a character).
bool set_character_hp(uintptr_t behavior, int32_t hp);

// Invincibility timer (60 Hz frames, counts down; > 0 = hits ignored) of the player (Pl0000) or an enemy (EmBase);
// nullopt for other classes. Setting: game thread only. Pl0000 = direct write (the game's Pl0000.setEventMuteki only
// writes a fixed 300.0 to the same field); EmBase = the game's EmBase.setMutekiTimer.
std::optional<float> character_invincible_frames(uintptr_t behavior);
bool set_character_invincible(uintptr_t behavior, float frames);

// God mode: while on, the player's invincibility timer is kept topped up every game tick (tick_god_mode, called from
// the game thread by the framework). Any thread can toggle it; it survives character changes and loads.
void set_god_mode(bool on);
bool god_mode();
void tick_god_mode();
inline constexpr int32_t MAX_POD_PROGRAM = 24;
} // namespace nierfw::sdk
