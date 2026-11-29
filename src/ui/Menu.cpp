#include <imgui.h>

#include "AnchorsPanel.hpp"
#include "EntityExplorer.hpp"
#include "LogConsole.hpp"
#include "PlayerPanel.hpp"
#include "ScriptsPanel.hpp"
#include "core/Config.hpp"
#include "core/Framework.hpp"
#include "core/GameThread.hpp"
#include "core/HookManager.hpp"
#include "core/Version.hpp"

#include "Menu.hpp"

namespace nierfw::ui {
namespace {
void draw_general_tab() {
    ImGui::Text("NierFramework %s", NIERFW_VERSION_STRING);
    ImGui::TextDisabled("Insert: toggle menu");
    ImGui::Separator();

    if (g_framework != nullptr) {
        const auto& game = g_framework->game_info();
        ImGui::Text("Executable: %s", game.exe_name.c_str());
        ImGui::Text("Base: 0x%llX  Size: 0x%X", static_cast<unsigned long long>(game.base), game.size_of_image);
        ImGui::Text("PE timestamp: 0x%08X", game.timestamp);
    }

    ImGui::Separator();
    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

    // Game-thread diagnostics: which thread runs game logic and where on_update comes from.
    ImGui::Separator();
    const auto gt = core::game_thread::stats();
    ImGui::Text("Tick source: %s   (game thread id: %u)", core::game_thread::to_string(gt.source), gt.game_tid);
    ImGui::Text("GameUpdate: %.1f/s  tid %u%s  (total %llu)", gt.update_rate, gt.update_tid, gt.update_tid_stable ? "" : " [varies]",
        static_cast<unsigned long long>(gt.updates));
    ImGui::Text("Present:    %.1f/s  tid %u", gt.present_rate, gt.present_tid);
    ImGui::Text("Spawns:     %llu    last tid %u", static_cast<unsigned long long>(gt.spawns), gt.spawn_tid);
}

void draw_hooks_tab() {
    const auto hooks = core::HookManager::get().list();

    if (ImGui::BeginTable("hooks", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Type");
        ImGui::TableSetupColumn("Address");
        ImGui::TableHeadersRow();

        for (const auto& h : hooks) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(h.name.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(h.mid ? "mid" : "inline");
            ImGui::TableNextColumn();
            ImGui::Text("%p", h.target);
        }

        ImGui::EndTable();
    }
}
} // namespace

void draw(bool menu_open) {
    if (config::get().ui_self_test) {
        // Smoke-test mode: every panel, every frame, each in its own window.
        const std::pair<const char*, void (*)()> panels[] = {
            {"selftest: General", &draw_general_tab},
            {"selftest: Player", &draw_player_panel},
            {"selftest: Entities", &draw_entity_explorer},
            {"selftest: Scripts", &draw_scripts_panel},
            {"selftest: Log", &draw_log_console},
            {"selftest: Anchors", &draw_anchors_panel},
            {"selftest: Hooks", &draw_hooks_tab},
        };
        for (const auto& [title, fn] : panels) {
            if (ImGui::Begin(title)) {
                fn();
            }
            ImGui::End();
        }
        return;
    }

    if (!menu_open) {
        return;
    }

    ImGui::SetNextWindowSize(ImVec2{720.0f, 560.0f}, ImGuiCond_FirstUseEver);

    if (ImGui::Begin("NierFramework")) {
        if (ImGui::BeginTabBar("tabs")) {
            if (ImGui::BeginTabItem("General")) {
                draw_general_tab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Player")) {
                draw_player_panel();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Entities")) {
                draw_entity_explorer();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Scripts")) {
                draw_scripts_panel();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Log")) {
                draw_log_console();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Anchors")) {
                draw_anchors_panel();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Hooks")) {
                draw_hooks_tab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}
} // namespace nierfw::ui
