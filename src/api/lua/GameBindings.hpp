#pragma once

#include <sol/sol.hpp>

namespace nierfw::lua {
// Registers nier.game (loading state, the game's flag words) and nier.script (catalog of the game's
// script functions). Reads work on any Lua thread; set_flag is game-thread only.
void bind_game(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
