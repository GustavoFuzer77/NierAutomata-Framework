#include <numbers>

#include <imgui.h>

#include "core/Addresses.hpp"
#include "core/CameraHook.hpp"
#include "core/Framework.hpp"
#include "core/Memory.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"

#include "CameraPanel.hpp"

namespace nierfw::ui {
namespace {
namespace off = sdk::offsets::cCameraGame;

constexpr float RAD_TO_DEG = 180.0f / std::numbers::pi_v<float>;

void vec_row(const char* label, uintptr_t address) {
    if (const auto v = mem::safe_read<sdk::Vector3f>(address); v) {
        ImGui::Text("%-16s %9.3f %9.3f %9.3f", label, v->x, v->y, v->z);
    } else {
        ImGui::TextDisabled("%-16s unreadable", label);
    }
}

void float_row(const char* label, uintptr_t address, bool angle = false) {
    if (const auto v = mem::safe_read<float>(address); v) {
        if (angle) {
            ImGui::Text("%-16s %9.3f rad (%.1f deg)", label, *v, *v * RAD_TO_DEG);
        } else {
            ImGui::Text("%-16s %9.3f", label, *v);
        }
    } else {
        ImGui::TextDisabled("%-16s unreadable", label);
    }
}

void draw_live_values(uintptr_t cam) {
    const uintptr_t base = g_framework != nullptr ? g_framework->game_info().base : 0;
    ImGui::Text("cCameraGame: %p  (exe+0x%llX)", reinterpret_cast<void*>(cam), static_cast<unsigned long long>(cam - base));

    if (const auto mode = mem::safe_read<int32_t>(cam + off::mode); mode) {
        ImGui::Text("%-16s %9d", "Mode (+390)", *mode);
    }
    vec_row("Position (+F0)", cam + off::position);
    vec_row("Target (+100)", cam + off::target);
    vec_row("Position (+140)", cam + off::position_copy1);
    vec_row("Target (+150)", cam + off::target_copy1);
    vec_row("Position (+310)", cam + off::position_copy2);
    vec_row("Target (+320)", cam + off::target_copy2);
    float_row("Distance (+134)", cam + off::distance);
    float_row("Desired (+3B0)", cam + off::desired_distance);
    float_row("Wall push (+550)", cam + off::collision_push);
    float_row("Pitch (+3F0)", cam + off::pitch, true);
    float_row("Yaw (+3F4)", cam + off::yaw, true);
}

void draw_experiment() {
    const auto s = core::camera::stats();

    if (!s.installed) {
        ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "CameraUpdate hook not installed (see the Anchors tab / log).");
        return;
    }

    ImGui::Text("CameraUpdate: %.1f calls/s  tid %u  (total %llu)", s.rate, s.tid, static_cast<unsigned long long>(s.calls));
    ImGui::Text("this = %p  %s", reinterpret_cast<void*>(s.self), s.self_is_global ? "(== global cCameraGame)" : "(NOT the global object)");

    if (s.source != core::camera::Source::None) {
        if (s.skip_reason != nullptr) {
            ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "Rewrite by %s: paused (%s)", core::camera::to_string(s.source), s.skip_reason);
        } else {
            ImGui::TextColored(ImVec4{0.4f, 1.0f, 0.4f, 1.0f}, "Rewrite by %s: active", core::camera::to_string(s.source));
        }
    } else {
        ImGui::TextDisabled("No rewrite requested (experiment off, no script offset).");
    }
    ImGui::Separator();

    auto e = core::camera::experiment();
    bool changed = false;

    changed |= ImGui::Checkbox("Enable experiment (overrides scripts)", &e.enabled);
    ImGui::TextDisabled("Rewrite these copies after the game's update:");
    bool main = (e.copies & core::camera::COPY_MAIN) != 0;
    bool c1 = (e.copies & core::camera::COPY_1) != 0;
    bool c2 = (e.copies & core::camera::COPY_2) != 0;
    changed |= ImGui::Checkbox("+F0/+100", &main);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("+140/+150", &c1);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("+310/+320", &c2);
    e.copies = (main ? core::camera::COPY_MAIN : 0) | (c1 ? core::camera::COPY_1 : 0) | (c2 ? core::camera::COPY_2 : 0);

    changed |= ImGui::SliderFloat("Distance scale", &e.offset.distance_scale, 0.1f, 2.0f, "%.2f");
    changed |= ImGui::SliderFloat("Shoulder (m)", &e.offset.shoulder, -2.0f, 2.0f, "%.2f");
    changed |= ImGui::SliderFloat("Height (m)", &e.offset.height, -1.5f, 1.5f, "%.2f");
    changed |= ImGui::SliderFloat("Pitch (deg)", &e.offset.pitch, -80.0f, 80.0f, "%.1f");
    changed |= ImGui::SliderFloat("Yaw (deg)", &e.offset.yaw, -180.0f, 180.0f, "%.1f");
    changed |= ImGui::Checkbox("Shift target too", &e.offset.shift_target);

    if (ImGui::Button("Reset")) {
        e = core::camera::Experiment{};
        changed = true;
    }

    if (changed) {
        core::camera::set_experiment(e);
    }

    ImGui::TextDisabled("The game's own values are restored before each update, so the rewrite only affects");
    ImGui::TextDisabled("rendering and does not compound. +140/+150 is the copy the renderer uses.");
    ImGui::TextDisabled("Paused automatically outside gameplay (camera mode != 0, no player, camera cuts).");
}
} // namespace

void draw_camera_panel() {
    if (addresses::camera_game == nullptr || !addresses::camera_game->ok()) {
        ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "CameraGame anchor unavailable.");
        return;
    }

    const auto cam = *addresses::camera_game->get();

    if (ImGui::CollapsingHeader("Live values", ImGuiTreeNodeFlags_DefaultOpen)) {
        draw_live_values(cam);
    }
    if (ImGui::CollapsingHeader("Experiment (camera rewrite)", ImGuiTreeNodeFlags_DefaultOpen)) {
        draw_experiment();
    }
}
} // namespace nierfw::ui
