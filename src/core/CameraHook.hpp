#pragma once

#include <cstdint>

namespace nierfw::core::camera {
// Experimental hook on cCameraGame's per-frame update (addresses::camera_update). After the game
// computes the camera, the experiment can pull the camera toward its target and offset it sideways /
// up, on any combination of the position copies, to find out which one the renderer uses.

// Which (position, target) pairs of cCameraGame the experiment rewrites (bitmask).
enum CopyMask : uint32_t {
    COPY_MAIN = 1 << 0,  // +0xF0 / +0x100
    COPY_1 = 1 << 1,     // +0x140 / +0x150
    COPY_2 = 1 << 2,     // +0x310 / +0x320
};

struct Experiment {
    bool enabled{false};
    uint32_t copies{COPY_1}; // +140/+150: the pair the renderer reads (validated in-game)
    float distance_scale{1.0f}; // 1 = game distance, 0.5 = half way to the target
    float shoulder{0.0f};       // meters along the camera's horizontal right vector
    float height{0.0f};         // meters up
    bool shift_target{true};    // apply shoulder/height to the target too (camera stays parallel)
};

struct Stats {
    bool installed{};
    uint64_t calls{};
    double rate{};       // calls per second (last measurement window)
    uint32_t tid{};      // thread of the last call
    uintptr_t self{};    // `this` of the last call
    bool self_is_global{}; // `this` == addresses::camera_game
    const char* skip_reason{}; // why the enabled rewrite was skipped on the last call (nullptr = applied)
};

// Installs the hook (anchors must be resolved). Logs and stays disabled on failure.
void install_hook();

Experiment experiment();
void set_experiment(const Experiment& e);

// Call from the render thread once per frame (updates the call rate).
void on_present();

Stats stats();
} // namespace nierfw::core::camera
