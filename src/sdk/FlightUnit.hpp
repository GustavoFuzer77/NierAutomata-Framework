// Flight unit (the YoRHa ship): getting on / off and moving it, for any Pl0000 (player or partner).
//
// NierFramework reversing (build 0x6AC89519, 2026-12-04), live in the prologue and at the Resistance Camp:
// - The ship is its own entity (BehaviorFlightUnit, model 0x10010 = pl0010); the pilot stays a Pl0000 (action 112 or
//   132 while flying). Pl0000+0x15B64 = handle of the ship it rides (matched the BehaviorFlightUnit entity live).
// - Getting on / off: the game's script functions Pl0000.startPhaseEventFlightUnit (+0x4F8F30: +0x16C64 = 1, then the
//   get-on function +0x4F8400 that spawns the ship) and Pl0000.endPhaseEventFlightUnit (+0x4891D0: +0x16C64 = 0, then
//   the get-off function +0x488B40). Both worked live on the player and on the partner, outside the prologue too.
// - Getting off does NOT reset the shooting camera mode Pl0000+0x16A58 (1 quarter, 2 top, 3 side, 4 behind, 0 on foot):
//   left non-zero, the normal camera is broken (seen live twice). set_flying(false) writes 0 back.
// - Moving: the game keeps the ship on its shooting plane and puts the pilot back on the ship. Writing the ship's
//   cModel position alone moved it (the pilot jumped to it later); writing ship + pilot by the same delta every tick
//   moved both smoothly (CE test, 2026-12-04).
#pragma once

#include <cstdint>
#include <optional>

#include "Math.hpp"

namespace nierfw::sdk::flight {
// Handle of the ship this Pl0000 rides, or nullopt (on foot, not a Pl0000, ship gone). Any thread.
std::optional<uint32_t> ship_of(uintptr_t pilot);

// Get on (spawns a ship) / off through the game's own script functions. Off also resets the shooting camera mode.
// Game thread only. False if not a Pl0000 or the call failed.
bool set_flying(uintptr_t pilot, bool on);

// Moves ship and pilot together so that the pilot ends at `pos`. Game thread only. False when not flying.
// sdk::set_model_position (entity:set_position) uses it for a flying Pl0000.
bool set_position(uintptr_t pilot, const Vector3f& pos);
} // namespace nierfw::sdk::flight
