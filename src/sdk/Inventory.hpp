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

// Adds (or with a negative amount removes) items through the game's own MiscState.addItem: it clamps to the
// item's maximum and frees the slot at 0. Game thread only. Returns false if the call is unavailable.
bool add(int32_t item_id, int32_t amount);
} // namespace nierfw::sdk::inventory
