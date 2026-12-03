// Small helpers shared by the Lua bindings.
#pragma once

#include <format>
#include <string_view>

#include <sol/sol.hpp>

#include "core/GameThread.hpp"
#include "sdk/Math.hpp"

namespace nierfw::lua {
// Raises a Lua error unless running on the game thread. `what` = the Lua name, e.g. "nier.player.set_hp".
inline void require_game_thread(std::string_view what) {
    if (!core::game_thread::is_game_thread()) {
        throw sol::error{std::format("{} must be called on the game thread (inside nier.on_update / entity events)", what)};
    }
}

// Raises a Lua error if a coordinate is NaN / infinity.
inline void require_finite(std::string_view what, float x, float y, float z) {
    if (!sdk::is_finite(sdk::Vector3f{x, y, z})) {
        throw sol::error{std::format("{}: coordinates must be finite numbers", what)};
    }
}

// {x = .., y = .., z = ..}
inline sol::table vec3_table(sol::state_view lua, float x, float y, float z) {
    return lua.create_table_with("x", x, "y", y, "z", z);
}
inline sol::table vec3_table(sol::state_view lua, const sdk::Vector3f& v) {
    return vec3_table(lua, v.x, v.y, v.z);
}
inline sol::table vec3_table(sol::state_view lua, const sdk::Vector4f& v) {
    return vec3_table(lua, v.x, v.y, v.z);
}
} // namespace nierfw::lua
