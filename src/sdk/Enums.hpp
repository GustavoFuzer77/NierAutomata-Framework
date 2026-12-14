#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// Named game values exposed to mods (Lua nier.enums.*, C API NIERFW_ACTION_* / NIERFW_LADDER_* / NIERFW_CAMERA_MODE_*).
// ONLY values observed in game (or read from the code that sets them, noted per entry) go here; add new ones as they are
// found. The C header repeats the numbers and a unit test checks that both agree.
namespace nierfw::sdk::enums {
struct Named {
    std::string_view name;
    int32_t value;
};

// Action of a playable character (Behavior +0x670 = get_player().action_state, entity:get_action()). Player
// characters only: enemies use their own numbering. NierFramework reversing, build 0x6AC89519.
inline constexpr Named action[] = {
    {"IDLE", 0},          // live 2026-12-01
    {"MOVE", 2},          // live (walking)
    {"RUN", 3},           // live
    {"JUMP", 5},          // live
    {"FALL", 11},         // live
    {"LIGHT_ATTACK", 16}, // live
    {"EVADE", 18},        // live
    {"HEAVY_ATTACK", 20}, // live
    {"LADDER", 59},       // live 2026-12-11 (A2): on a ladder, substates in `ladder`
    {"HACKING", 66},      // live 2026-12-11 (A2 in a story hack): hacking minigame; handler +0x4BBFF0 (same for every model)
    {"FLIGHT_UNIT", 132}, // live 2026-12-04: riding the Flight Unit (substate 3)
    {"POD_MOVE", 0xC5},   // from code: Pl0000.startPodMoveMode (+0x4F9120) sets it (player steering the Pod)
};

// action_substate while action == LADDER (live 2026-12-11, A2). 5..8 = getting on from the top and 5/6 also the first
// steps of getting off at the top, so they are left out; jumping off leaves the ladder action.
inline constexpr Named ladder[] = {
    {"GRAB", 0},          // grabbing the ladder from below
    {"HANG", 3},          // holding still
    {"CLIMB", 4},         // climbing up or down
    {"LAST_STEP_TOP", 10}, // last step when getting off at the top
};

// nier.camera.get().mode (cCameraGame +0x390). The framework's camera offset / focus only apply in NORMAL.
inline constexpr Named camera_mode[] = {
    {"NORMAL", 0},    // live: exploration and combat
    {"SIDE_VIEW", 3}, // live 2026-12-11: Pascal's village side-view area camera
};

// Game flags (nier.game.flag): group + bit. Same values as sdk::game::known.
struct Flag {
    std::string_view name;
    std::string_view group; // "STA", "STP", "GAME" or "DISP"
    uint32_t bit;
};
inline constexpr Flag flag[] = {
    {"LOADING", "STP", 176}, // live: set during a fast-travel load (with is_loading)
    {"TALKING", "GAME", 24}, // live: set while talking to an NPC
};

// Name of `value` in a table (nullopt if unknown).
inline std::optional<std::string_view> name_of(std::span<const Named> table, int32_t value) {
    for (const auto& n : table) {
        if (n.value == value) {
            return n.name;
        }
    }
    return std::nullopt;
}
} // namespace nierfw::sdk::enums
