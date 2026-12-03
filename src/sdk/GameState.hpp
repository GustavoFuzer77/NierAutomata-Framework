// Global game state: the game's own flag words (what MiscState.STA_CK / STP_CK / GAME_CK / DISP_CK read)
// and the loading flag. NierFramework reversing (build 0x6AC89519, 2026-12-02); see core/Addresses.cpp.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace nierfw::sdk::game {
enum class FlagGroup { STA, STP, GAME, DISP };

// "STA" / "STP" / "GAME" / "DISP" (case-insensitive) -> group.
std::optional<FlagGroup> parse_group(std::string_view name);
const char* group_name(FlagGroup g);
uint32_t group_bits(FlagGroup g);

// nullopt: anchor unavailable or bit out of range. Any thread (plain read).
std::optional<bool> flag(FlagGroup g, uint32_t bit);
// Indices of every set bit (empty if unavailable).
std::vector<uint32_t> set_flags(FlagGroup g);
// Same effect as the game's MiscState.<GROUP>_ON / _OFF. Game thread only (returns false elsewhere,
// or if the anchor is unavailable / bit out of range).
bool set_flag(FlagGroup g, uint32_t bit, bool on);

// true while a level/area is loading (fast travel, load game...). nullopt if the anchor failed.
std::optional<bool> is_loading();

// Id of the place the player is in (CurrentLocation anchor; the id the loading screen names): Resistance Camp 160,
// Forest Castle 85 (seen live). Saved with the game, kept during loads. nullopt if the anchor failed.
std::optional<int32_t> location();

// true while the pause menu is open (also when the game auto-pauses on focus loss). nullopt if unavailable.
std::optional<bool> is_paused();

// Character speed: speed category 0 of the speed manager (1.0 = normal). Build 0x6AC89519, observed live: slows/speeds
// the player and the enemies; camera and world did not change (they ignore the manager). NOT a global game speed.
// nullopt if the SpeedManager anchor failed.
inline constexpr float MIN_SPEED = 0.05f;
inline constexpr float MAX_SPEED = 4.0f;
std::optional<float> speed();
// Effective speed of a category this frame (includes the frame-time factor, so ~1.0 at a stable 60 fps).
std::optional<float> effective_speed(uint32_t category);
// Game thread only; `value` must be within [MIN_SPEED, MAX_SPEED]. false otherwise / anchor unavailable.
// The game keeps the value (it only writes category 0 through a rarely used setter); reset with 1.0.
bool set_speed(float value);

// Bits whose meaning was observed live (one recording each, build 0x6AC89519). Not exhaustive.
namespace known {
inline constexpr uint32_t STP_LOADING = 176; // STP: set during a fast-travel load (with is_loading)
inline constexpr uint32_t GAME_TALKING = 24; // GAME: set while talking to an NPC
} // namespace known
} // namespace nierfw::sdk::game
