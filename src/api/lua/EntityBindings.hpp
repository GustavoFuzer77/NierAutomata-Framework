#pragma once

#include <cstdint>

#include <sol/sol.hpp>

namespace nierfw::lua {
// Lua-side entity reference. Holds only the handle; every method looks the entity up again, so a
// destroyed entity makes getters return nil instead of touching freed memory.
struct LuaEntity {
    uint32_t handle{};
};

// Registers the Entity usertype and nier.get_entities / get_entity / get_player_entity / is_game_thread.
void bind_entities(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
