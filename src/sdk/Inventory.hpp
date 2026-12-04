// The player's item list (recovery items, materials, key items...), shared by every character.
//
// NierFramework reversing (build 0x6AC89519, 2026-12-03): 456 slots {int32 id (-1 = empty), uint32 flags,
// int32 count} reached through the game's InventorySlot function (anchor). Validated live against the item menu.
// Weapons and Pod programs are kept elsewhere (sdk/Player.hpp).
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace nierfw::sdk::inventory {
inline constexpr int SLOT_COUNT = 456;

struct Slot {
    int index{};   // 0..455
    int32_t id{};  // item id
    int32_t count{};
};

// Every used slot, in the game's order. Empty if the anchor failed. Any thread.
std::vector<Slot> list();
// Total count of an item (0 if none), nullopt if the anchor failed. Any thread.
std::optional<int32_t> count(int32_t item_id);

// Weapons, Pod programs and plug-in chips owned: tables in the save data block (SaveData anchor), read-only.
// NierFramework reversing (build 0x6AC89519, 2026-12-04), from the game's own loops + live reads:
// - weapons: +0x1804, 80 x 0x14 {id, level, ...}; isAnyLvWeapon scans the level (+4). Live: ids 1040..1640, levels 1..5
//   (Virtuous Contract 5 = Lv5 in the menu).
// - Pod programs: +0x1E48, 32 x 8 {id, ...}; the add-program function (+0x7C9850) indexes it by the position of the id
//   in the game's program list (+0x13C96D0). Live: 2001, 2019, 2024 (A2's).
// - chips: +0x1F54, 300 x 0x30 {id, type, level, size, 6 x preset slot (-1 = not in it), 0, serial}; MiscState.addItem
//   loops over them (+0x7CA250). Live: ids 3001..3400, -1 = empty entry; level = the "+N" of
//   the chip's name (checked against names), size = memory cost (TODO(reversing): confirm in the menu).
// Adding through MiscState.addItem: weapons and programs checked live; a chip did not appear on a save with 200 chips.
struct Weapon {
    int32_t id{};
    int32_t level{};
};
struct Chip {
    int index{}; // entry 0..299
    int32_t id{};
    int32_t type{};
    int32_t level{};
    int32_t size{};
    bool equipped{}; // in at least one preset
};
std::vector<Weapon> weapons();
std::vector<int32_t> pod_programs();
std::vector<Chip> chips();

// Adds (or with a negative amount removes) items through the game's own MiscState.addItem: it clamps to the
// item's maximum and frees the slot at 0. Game thread only. Returns false if the call is unavailable.
bool add(int32_t item_id, int32_t amount);
} // namespace nierfw::sdk::inventory
