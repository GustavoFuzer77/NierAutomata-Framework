#pragma once

#include <sol/sol.hpp>

namespace nierfw::lua {
// Registers nier.camera (get / set_offset / clear_offset / status). Callable from any Lua thread.
void bind_camera(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
