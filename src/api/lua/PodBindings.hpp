#pragma once

#include <sol/sol.hpp>

namespace nierfw::lua {
// Registers nier.pod (get / get_entity / set_control / control / fire / firing / set_position / clear_position /
// position_overridden / status) and the controlled character's buttons nier.player.hold / release_all / held /
// block_buttons / buttons_blocked (call after nier.player exists). set_control is game-thread only, the rest any thread.
void bind_pod(sol::state& lua, sol::table nier);
} // namespace nierfw::lua
