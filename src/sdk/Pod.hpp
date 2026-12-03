#pragma once

#include <cstdint>
#include <optional>

#include "Math.hpp"

namespace nierfw::sdk {
// The Pods (support units) of the controlled character. Each Pod is an entity whose behavior is a BehaviorFunnel;
// Pl0000 keeps the handles of Pod A, B and C (offsets::Pl0000::pod_handles) and the index of the active one.
struct PodInfo {
    int index{};         // 0 = A, 1 = B, 2 = C
    uint32_t handle{};   // entity handle
    uintptr_t behavior{}; // BehaviorFunnel*
    Vector4f position{};
    bool firing{};       // fire button held (BehaviorFunnel::fire_state == 4)
};

// Pod by index (0..2) of the current player, nullopt if there is no player or that Pod entity is gone. Any thread.
std::optional<PodInfo> pod(int index);
// The Pod on screen (Pl0000::pod_index).
std::optional<PodInfo> active_pod();

// The game's "Pod move mode": the player steers the active Pod (movement keys / stick, fire works) and the character is
// hidden. on = Pl0000.startPodMoveMode; off = Pl0000.endPodMoveMode + Behavior.onTrans (the end function does not show
// the character again). Game thread only; false if there is no player or a call failed.
bool set_pod_control(bool on);
// Pl0000::pod_move_mode of the current player. Any thread.
std::optional<bool> pod_control();
} // namespace nierfw::sdk
