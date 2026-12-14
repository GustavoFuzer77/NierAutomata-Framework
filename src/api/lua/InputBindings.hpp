#pragma once

#include <sol/sol.hpp>

namespace nierfw::lua {
// nier.keys (key names), nier.input (key_down, msg names), nier.gamepad (controller + button names), nier.is_menu_open.
// Any thread.
void bind_input(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
