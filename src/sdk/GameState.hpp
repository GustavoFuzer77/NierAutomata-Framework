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

// true while the pause menu is open (also when the game auto-pauses on focus loss). nullopt if unavailable.
std::optional<bool> is_paused();

// Bits whose meaning was observed live (one recording each, build 0x6AC89519). Not exhaustive.
namespace known {
inline constexpr uint32_t STP_LOADING = 176; // STP: set during a fast-travel load (with is_loading)
inline constexpr uint32_t GAME_TALKING = 24; // GAME: set while talking to an NPC
} // namespace known
} // namespace nierfw::sdk::game
