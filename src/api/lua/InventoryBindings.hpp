#pragma once

#include <sol/sol.hpp>

namespace nierfw::lua {
// Registers nier.inventory (list / count / add / name) and nier.text(key). add is game-thread only, the rest any thread.
void bind_inventory(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
