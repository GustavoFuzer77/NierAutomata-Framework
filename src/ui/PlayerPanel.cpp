#include <format>
#include <numbers>
#include <string>

#include <imgui.h>

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "sdk/GameText.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/Player.hpp"

#include "EntityDetails.hpp"
#include "PlayerPanel.hpp"

namespace nierfw::ui {
namespace {
// What the player is doing, from Pl0000::action_state (values mapped live, see sdk/Offsets.hpp).
const char* action_name(uint32_t s) {
    switch (s) {
    case 0:
    case 1: return "idle";
    case 2: return "moving";
    case 3: return "running";
    case 5: return "jumping";
    case 11: return "falling";
    case 16: return "light attack";
    case 18: return "evading";
    case 20: return "heavy attack";
    default: return nullptr;
    }
}

void row(const char* label) {
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(110.0f);
}
} // namespace

void draw_player_panel() {
    const auto player = sdk::Player::get();

    if (!player) {
        ImGui::TextDisabled("No player right now (menu, loading or cutscene).");
        if (ImGui::CollapsingHeader("Why?")) {
            ImGui::TextUnformatted(sdk::player_unavailable_reason());
        }
        return;
    }

    row("Character");
    ImGui::TextUnformatted(sdk::to_string(player->character()));

    row("Level");
    const auto level = player->level();
    const auto max_level = player->max_level();
    if (level && max_level) {
        ImGui::Text("%d / %d", *level, *max_level);
    } else {
        ImGui::TextDisabled("-");
    }

    row("HP");
    const auto hp = player->hp();
    const auto hp_max = player->hp_max();
    if (hp && hp_max && *hp_max > 0) {
        char overlay[64];
        snprintf(overlay, sizeof(overlay), "%d / %d", *hp, *hp_max);
        ImGui::ProgressBar(static_cast<float>(*hp) / static_cast<float>(*hp_max), ImVec2{260.0f, 0.0f}, overlay);
    } else {
        ImGui::TextDisabled("-");
    }

    row("Experience");
    if (const auto exp = sdk::experience()) {
        ImGui::Text("%d", *exp);
    } else {
        ImGui::TextDisabled("-");
    }

    row("Money");
    if (const auto money = sdk::money()) {
        ImGui::Text("%d G", *money);
    } else {
        ImGui::TextDisabled("-");
    }

    row("Weapons");
    const auto set = player->weapon_set();
    if (const auto w = sdk::equipped_weapons()) {
        for (int s = 0; s < 2; ++s) {
            if (s == 1) {
                row("");
            }
            const bool active = set && *set == s;
            const auto id = [](int32_t v) {
                return v > 0 ? std::format("{} ({})", sdk::text::item_name(v).value_or("?"), v) : std::string{"empty"};
            };
            const auto text = std::format("Set {}: light {}, heavy {}{}", s + 1, id(w->ids[s][0]), id(w->ids[s][1]), active ? "  (active)" : "");
            if (active) {
                ImGui::TextUnformatted(text.c_str());
            } else {
                ImGui::TextDisabled("%s", text.c_str());
            }
        }
    } else {
        ImGui::TextDisabled("-");
    }

    row("Pods");
    if (const auto p = sdk::pod_programs()) {
        const auto active = player->pod();
        const auto levels = sdk::pod_levels();
        for (int i = 0; i < 3; ++i) {
            if (i > 0) {
                row("");
            }
            const auto program = p->ids[i] > 0 ? std::format("{} ({})", sdk::text::pod_program_name(p->ids[i]).value_or("?"), p->ids[i])
                                               : std::string{"no program"};
            const auto pod_level = levels ? std::format(" Lv{}", levels->levels[i]) : std::string{};
            const auto text = std::format("{}{}: {}", sdk::text::pod_name(i).value_or(std::format("Pod {}", "ABC"[i])), pod_level, program);
            if (active && *active == i) {
                ImGui::Text("%s  (active)", text.c_str());
            } else {
                ImGui::TextDisabled("%s", text.c_str());
            }
        }
        row("");
        if (const auto skin = sdk::pod_skin(); skin && *skin >= 0) {
            ImGui::TextDisabled("Skin: %s (%d)", sdk::text::item_name(*skin).value_or("?").c_str(), *skin);
        } else {
            ImGui::TextDisabled("Skin: default");
        }
    } else {
        ImGui::TextDisabled("-");
    }

    row("Cheats");
    bool god = sdk::god_mode();
    if (ImGui::Checkbox("God mode", &god)) {
        sdk::set_god_mode(god);
    }

    row("Flashlight");
    const auto light = player->flashlight();
    bool light_on = light.value_or(false);
    ImGui::BeginDisabled(!light.has_value());
    if (ImGui::Checkbox("On##flashlight", &light_on)) {
        core::game_thread::run_on_game_thread([light_on] {
            if (const auto p = sdk::Player::get()) {
                p->set_flashlight(light_on);
            }
        });
    }
    ImGui::EndDisabled();

    row("Position");
    if (const auto pos = player->position()) {
        ImGui::Text("%.2f, %.2f, %.2f", pos->x, pos->y, pos->z);
    } else {
        ImGui::TextDisabled("-");
    }

    row("Facing");
    if (const auto facing = player->facing()) {
        ImGui::Text("%.1f deg", *facing * 180.0f / std::numbers::pi_v<float>);
    } else {
        ImGui::TextDisabled("-");
    }

    row("Doing");
    if (const auto s = mem::safe_read<uint32_t>(player->behavior() + sdk::offsets::Pl0000::action_state)) {
        if (const auto* name = action_name(*s)) {
            ImGui::TextUnformatted(name);
        } else {
            ImGui::TextDisabled("state %u", *s);
        }
    } else {
        ImGui::TextDisabled("-");
    }

    ImGui::Spacing();
    ImGui::TextDisabled("Lua: nier.get_player(), nier.player.*. C: get_player_info, player_*.");

    if (ImGui::CollapsingHeader("Advanced: raw fields")) {
        if (const auto handle = player->entity().handle(); handle) {
            draw_entity_details(*handle);
        }
    }
}
} // namespace nierfw::ui
