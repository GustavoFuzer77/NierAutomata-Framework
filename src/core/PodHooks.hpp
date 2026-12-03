#pragma once

#include <cstdint>

namespace nierfw::core::pod {
// Virtual buttons and Pod position override, applied from two inline hooks:
//  - addresses::controller_update: after the game rebuilds the player's button words from the pad, the virtual buttons
//    are OR-ed in (held every frame while on, "pressed" only on the first frame), so the game acts as if they were held;
//  - addresses::pod_move: after the game moves the active Pod, its position is replaced by the override (the Pod update
//    rebuilds the transform right after, so the model follows without jitter).
// Both are kept until changed; scripts' state is cleared on "Reload scripts" (release_all / clear_position).

// Bits of offsets::Pl0000::held_flags (validated live, see sdk/Offsets.hpp). Only BUTTON_POD_FIRE works as a virtual
// button: the attacks / jump / evade also read the buffered press times (controller +0x770..), so held bits alone did
// nothing in game (2026-12-03). TODO(reversing): the press buffer.
enum Button : uint32_t {
    BUTTON_LIGHT = 0x1,
    BUTTON_HEAVY = 0x2,
    BUTTON_JUMP = 0x4,
    BUTTON_POD_PROGRAM = 0x10,
    BUTTON_POD_FIRE = 0x40,
    BUTTON_EVADE = 0x80,
};
inline constexpr uint32_t BUTTON_ALL = BUTTON_LIGHT | BUTTON_HEAVY | BUTTON_JUMP | BUTTON_POD_PROGRAM | BUTTON_POD_FIRE | BUTTON_EVADE;

// Any thread.
void hold(uint32_t buttons, bool down);
void release_all();
uint32_t held();

// Any thread. World position of the active Pod while set.
void set_position(float x, float y, float z);
void clear_position();
bool position_overridden();

struct Stats {
    bool controller_hook{};
    bool pod_hook{};
    uint64_t pod_moves{};      // calls of the Pod movement function
    uint64_t pod_overrides{};  // times the override was written
};
Stats stats();

// Installs both hooks (anchors must be resolved). Each one logs and stays disabled on failure.
void install_hooks();
} // namespace nierfw::core::pod
