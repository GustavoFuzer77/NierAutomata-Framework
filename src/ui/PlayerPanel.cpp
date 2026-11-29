#include <numbers>

#include <imgui.h>

#include "sdk/Player.hpp"

#include "EntityDetails.hpp"
#include "PlayerPanel.hpp"

namespace nierfw::ui {
void draw_player_panel() {
    const auto player = sdk::Player::get();

    if (!player) {
        ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "Player unavailable: %s", sdk::player_unavailable_reason());
        return;
    }

    if (const auto pos = player->position(); pos) {
        ImGui::Text("Position: X %.3f  Y %.3f  Z %.3f", pos->x, pos->y, pos->z);
    } else {
        ImGui::TextDisabled("Position: unreadable");
    }

    if (const auto facing = player->facing(); facing) {
        ImGui::Text("Facing (yaw): %.3f rad  (%.1f deg)", *facing, *facing * 180.0f / std::numbers::pi_v<float>);
    } else {
        ImGui::TextDisabled("Facing: unreadable");
    }

    ImGui::Separator();
    if (const auto handle = player->entity().handle(); handle) {
        draw_entity_details(*handle);
    }
    ImGui::Separator();
    ImGui::TextDisabled("All entities: see the Entities tab.");
}
} // namespace nierfw::ui
