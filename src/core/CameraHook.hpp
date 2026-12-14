#pragma once

#include <cstdint>

namespace nierfw::core::camera {
// Hook on cCameraGame's per-frame update (addresses::camera_update). After the game computes the
// camera, an offset can pull the camera toward its target and move it sideways / up. The game's own
// values are restored before its next update, so the rewrite only affects rendering.
//
// Two sources, in priority order:
//   1. the Experiment (Camera tab), when enabled: any combination of the position copies;
//   2. the script offset (Lua nier.camera.set_offset): always on the renderer pair (+140/+150).

// Which (position, target) pairs of cCameraGame are rewritten (bitmask).
enum CopyMask : uint32_t {
    COPY_MAIN = 1 << 0, // +0xF0 / +0x100 (fed back into the next update)
    COPY_1 = 1 << 1,    // +0x140 / +0x150 (read by the renderer, validated in-game)
    COPY_2 = 1 << 2,    // +0x310 / +0x320
};

struct Offset {
    float distance_scale{1.0f}; // 1 = game distance, 0.5 = half way to the target
    float shoulder{0.0f};       // meters along the camera's horizontal right vector
    float height{0.0f};         // meters up
    float pitch{0.0f};          // degrees added to the camera's vertical angle around the target (+ = higher, looking
                                // down; - = lower, looking up); the result is kept within +-85 degrees
    float yaw{0.0f};            // degrees the camera orbits around the target horizontally (+ = the camera moves to the
                                // right around it, validated in game)
    bool shift_target{true};    // apply shoulder/height to the target too (camera stays parallel)
};

struct Experiment {
    bool enabled{false};
    uint32_t copies{COPY_1};
    Offset offset{};
};

enum class Source { None, Experiment, Script };

struct Stats {
    bool installed{};
    uint64_t calls{};
    double rate{};             // calls per second (last measurement window)
    uint32_t tid{};            // thread of the last call
    uintptr_t self{};          // `this` of the last call
    bool self_is_global{};     // `this` == addresses::camera_game
    Source source{};           // which source wanted a rewrite on the last call
    const char* skip_reason{}; // why that rewrite was skipped on the last call (nullptr = applied)
};

// Installs the hook (anchors must be resolved). Logs and stays disabled on failure.
void install_hook();

Experiment experiment();
void set_experiment(const Experiment& e);

// Script offset (any thread). Cleared when scripts are reloaded.
void set_script_offset(const Offset& o);
void clear_script_offset();

// Script focus (any thread): the camera orbits this world point instead of what the game follows (the game's rotation
// and distance are kept; the script offset still applies on top). Renderer pair only. Cleared when scripts are reloaded.
void set_script_focus(float x, float y, float z);
void clear_script_focus();

// Script subject (any thread): the entity the game's camera follows instead of the player (cCameraGame+0xD0, the same
// field the game sets when Pascal becomes playable). Applied right before each camera update; the subject the game
// had is put back on clear, when the entity is destroyed, or while loading. 0 = none. Cleared when scripts are reloaded.
void set_script_subject(uint32_t entity_handle);
void clear_script_subject();
uint32_t script_subject(); // the requested handle (0 = none)

// Call from the render thread once per frame (updates the call rate).
void on_present();

Stats stats();
const char* to_string(Source s);
} // namespace nierfw::core::camera
