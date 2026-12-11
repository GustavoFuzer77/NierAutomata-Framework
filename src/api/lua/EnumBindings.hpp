#pragma once

#include <sol/sol.hpp>

namespace nierfw::lua {
// Registers nier.enums: named game values (action, ladder, camera_mode, flag) + nier.enums.name(kind, value).
// Values come from sdk/Enums.hpp. Any thread.
void bind_enums(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
