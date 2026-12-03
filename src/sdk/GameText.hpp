// The game's own UI texts (item names, menus...), read from the tables the game already has in memory.
//
// NierFramework reversing (build 0x6AC89519, 2026-12-03): texts are key -> UTF-16 string tables
// ("CORE_ITEM_NAME_000" -> "Small Recovery"). The game looks one up with TextLookup(TextManager, hash, table), where
// hash = TextHash(key) and table is one of 0x26 tables (anchors in core/Addresses.cpp).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace nierfw::sdk::text {
inline constexpr int TABLE_COUNT = 0x26;

// Hash of a text key, computed by the game's own function. nullopt if the anchor failed.
std::optional<uint32_t> hash(std::string_view key);

// Text of `hash` in table `table` (UTF-8), nullopt if not there. Any thread (read-only lookup, SEH-guarded).
std::optional<std::string> get(uint32_t hash, int table);
// Text of a key, searching every table, then the "core" UI message set (sdk/UiText). nullopt if nowhere.
std::optional<std::string> get(std::string_view key);

// Name of an item / weapon / chip... by item id, through the game's own helpers (they pick the key for the item's
// category and the table). Cached per id. nullopt if unknown or the anchors failed.
std::optional<std::string> item_name(int32_t item_id);

// Validated live 2026-12-03: item_name covers every category (1003 "Faith", 2024 "A170: Scanner", 3001 "Weapon Attack
// Up", 951 "Grimoire Weiss"). Pod programs are items 2001..2024 = program ids 1..24 (CORE_ACT_SKILL_NAME_%02d).
std::optional<std::string> pod_program_name(int32_t program_id);
// Name of a place by location id (sdk::game::location), as the loading screen shows it (UI text, set "core").
std::optional<std::string> location_name(int32_t location_id);
// Text of a hash, searching every table.
std::optional<std::string> get_by_hash(uint32_t hash); // nullopt for 0 (no program)
std::optional<std::string> pod_name(int index);                  // 0..2 -> "Pod A".."Pod C" (CORE_POD_NAME_%02d)
} // namespace nierfw::sdk::text
