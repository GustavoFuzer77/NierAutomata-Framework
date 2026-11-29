#include <numbers>

#include <imgui.h>

#include "core/Addresses.hpp"
#include "sdk/EntityList.hpp"
#include "sdk/Player.hpp"

#include "PlayerPanel.hpp"

namespace nierfw::ui {
namespace {
void draw_entity_list() {
    if (!ImGui::CollapsingHeader("Entity list (debug)")) {
        return;
    }

    const auto cap = sdk::EntityList::capacity();
    if (!cap) {
        ImGui::TextColored(ImVec4{1.0f, 0.4f, 0.4f, 1.0f}, "EntityList unavailable");
        return;
    }
    ImGui::Text("Capacity: %u  Live (game counter): %u", *cap, sdk::EntityList::count().value_or(0));

    constexpr auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
    if (!ImGui::BeginTable("entities", 4, flags, ImVec2{0, 260})) {
        return;
    }

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Handle", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Name");
    ImGui::TableSetupColumn("Pl0000", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Entity", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();

    const auto pl_vtable = addresses::vtable_pl0000 != nullptr ? addresses::vtable_pl0000->get() : std::nullopt;
    size_t count = 0;

    sdk::EntityList::for_each([&](const sdk::EntityList::Entry& e) {
        const sdk::Entity ent{e.entity};
        ++count;

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("%08X", e.handle);
        ImGui::TableNextColumn();
        const auto name = ent.name();
        if (name) {
            ImGui::TextUnformatted(name->c_str());
        } else {
            ImGui::TextDisabled("<invalid>");
        }
        ImGui::TableNextColumn();
        const auto vt = ent.behavior_vtable();
        ImGui::TextUnformatted(vt && pl_vtable && *vt == *pl_vtable ? "yes" : "");
        ImGui::TableNextColumn();
        ImGui::Text("%llX", static_cast<unsigned long long>(e.entity));
        return true;
    });

    ImGui::EndTable();
    ImGui::Text("%zu entities", count);
}
} // namespace

void draw_player_panel() {
    const auto player = sdk::Player::get();

    if (!player) {
        ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "Player unavailable: %s", sdk::player_unavailable_reason());
        ImGui::Separator();
        draw_entity_list();
        return;
    }

    const auto& ent = player->entity();
    ImGui::Text("Name: %s", ent.name().value_or("<invalid>").c_str());
    ImGui::Text("Handle: %08X", ent.handle().value_or(0));
    ImGui::Text("Entity: %llX  Behavior (Pl0000): %llX", static_cast<unsigned long long>(ent.address()),
        static_cast<unsigned long long>(player->behavior()));
    ImGui::Separator();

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
    draw_entity_list();
}
} // namespace nierfw::ui
