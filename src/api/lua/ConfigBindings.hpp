#pragma once

#include <sol/sol.hpp>

namespace nierfw::lua {
// Registers nier.config: load / save a script's settings table as nierframework/<name>.cfg ("key=value" lines, nested
// tables as dotted keys). Any thread.
void bind_config(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
