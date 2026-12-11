#include <algorithm>
#include <utility>

#include <imgui.h>

#include "AnchorsPanel.hpp"
#include "CameraPanel.hpp"
#include "EntityExplorer.hpp"
#include "GamePanel.hpp"
#include "LogConsole.hpp"
#include "PlayerPanel.hpp"
#include "PluginsPanel.hpp"
#include "ScriptsPanel.hpp"
#include "api/lua/ScriptRunner.hpp"
#include "api/plugin/PluginLoader.hpp"
#include "core/AnchorResolver.hpp"
#include "core/Config.hpp"
#include "core/Framework.hpp"
#include "core/GameThread.hpp"
#include "core/ScriptFunctionTable.hpp"
#include "core/HookManager.hpp"
#include "core/MemoryPools.hpp"
#include "core/Version.hpp"

#include "Menu.hpp"

namespace nierfw::ui {
namespace {
// Supported game builds (PE timestamp), see "Known game builds" in CLAUDE.md.
bool is_known_build(uint32_t timestamp) {
    return timestamp == 0x6AC89519;
}

const ImVec4 GREEN{0.4f, 1.0f, 0.4f, 1.0f};
const ImVec4 YELLOW{1.0f, 0.8f, 0.3f, 1.0f};
const ImVec4 RED{1.0f, 0.4f, 0.4f, 1.0f};

bool g_developer_tabs = false;

void draw_diagnostics() {
    if (g_framework != nullptr) {
        const auto& game = g_framework->game_info();
        ImGui::Text("Base: 0x%llX  Size: 0x%X  PE timestamp: 0x%08X", static_cast<unsigned long long>(game.base), game.size_of_image,
            game.timestamp);
    }

    // Game-thread diagnostics: which thread runs game logic and where on_update comes from.
    const auto gt = core::game_thread::stats();
    ImGui::Text("Tick source: %s   (game thread id: %u)", core::game_thread::to_string(gt.source), gt.game_tid);
    ImGui::Text("GameUpdate: %.1f/s  tid %u%s  (total %llu)", gt.update_rate, gt.update_tid, gt.update_tid_stable ? "" : " [varies]",
        static_cast<unsigned long long>(gt.updates));
    ImGui::Text("Present:    %.1f/s  tid %u", gt.present_rate, gt.present_tid);
    ImGui::Text("Spawns:     %llu    last tid %u", static_cast<unsigned long long>(gt.spawns), gt.spawn_tid);

    // Script-function table (walked at most every 5 s).
    static core::script_table::Summary summary{};
    static double last = -10.0;
    if (ImGui::GetTime() - last > 5.0) {
        summary = core::script_table::summarize();
        last = ImGui::GetTime();
    }
    if (!summary.available) {
        ImGui::TextDisabled("Script functions: table unavailable");
    } else {
        ImGui::Text("Script functions: %zu nodes, %zu point into code, list %s", summary.nodes, summary.functions_in_code,
            summary.cycle_closed ? "closed (circular)" : "NOT closed");
    }

    // Memory pool sizes ([Memory] in config.ini, applied at startup).
    const auto& mem = core::memory_pools::status();
    if (!mem.failure.empty()) {
        ImGui::TextColored(RED, "Memory pools: not changed (%s)", mem.failure.c_str());
    } else if (mem.applied) {
        ImGui::Text("Memory pools: %zu sizes changed by [Memory] in config.ini", mem.patches.size());
    } else {
        ImGui::Text("Memory pools: game sizes");
    }
    if (ImGui::TreeNode("Memory pool sizes")) {
        static std::vector<sdk::memory_pools::Pool> pools{}; // fixed after startup: parsed once the anchor is resolved
        if (pools.empty()) {
            pools = core::memory_pools::pools();
        }
        if (pools.empty()) {
            ImGui::TextDisabled("Unavailable (MemoryPoolSetup anchor not found)");
        }
        for (const auto& p : pools) {
            ImGui::Text("%s%-22s %9.2f MB", p.root ? "" : "  ", p.name.c_str(), p.size / 1048576.0);
        }
        ImGui::TreePop();
    }
}

void draw_general_tab() {
    ImGui::Text("NierFramework %s", NIERFW_VERSION_STRING);
    ImGui::SameLine();
    ImGui::TextDisabled("  Insert: open / close this menu");
    ImGui::Separator();

    // Game build.
    if (g_framework != nullptr) {
        const auto& game = g_framework->game_info();
        if (is_known_build(game.timestamp)) {
            ImGui::TextColored(GREEN, "Game: %s (supported build)", game.exe_name.c_str());
        } else {
            ImGui::TextColored(YELLOW, "Game: %s (unknown build 0x%08X: some features may be disabled)", game.exe_name.c_str(),
                game.timestamp);
        }
    }

    // Game addresses found at startup.
    size_t ok = 0;
    size_t failed = 0;
    size_t total = 0;
    for (const auto& a : core::AnchorResolver::get().anchors()) {
        ++total;
        ok += a.status() == core::AnchorStatus::Ok ? 1 : 0;
        failed += a.status() == core::AnchorStatus::Failed ? 1 : 0;
    }
    if (ok + failed < total) {
        ImGui::TextDisabled("Features: finding game addresses...");
    } else if (failed == 0) {
        ImGui::TextColored(GREEN, "Features: all available (%zu/%zu game addresses found)", ok, total);
    } else {
        ImGui::TextColored(YELLOW, "Features: %zu/%zu game addresses found, features that need the others are disabled", ok, total);
    }

    // Mods.
    const auto scripts = lua::ScriptRunner::get().scripts();
    const auto script_errors = std::count_if(scripts.begin(), scripts.end(), [](const auto& s) { return !s.loaded || !s.error.empty(); });
    const auto plugins = plugin::plugins();
    const auto plugin_errors = std::count_if(plugins.begin(), plugins.end(), [](const auto& p) { return !p.initialized; });
    ImGui::Text("Scripts: %zu", scripts.size());
    if (script_errors > 0) {
        ImGui::SameLine();
        ImGui::TextColored(RED, "(%lld with errors, see Scripts)", static_cast<long long>(script_errors));
    }
    ImGui::SameLine();
    ImGui::Text("   Plugins: %zu", plugins.size());
    if (plugin_errors > 0) {
        ImGui::SameLine();
        ImGui::TextColored(RED, "(%lld failed, see Plugins)", static_cast<long long>(plugin_errors));
    }

    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Diagnostics")) {
        draw_diagnostics();
        ImGui::Checkbox("Show developer tabs (Anchors, Hooks, Entities, Camera)", &g_developer_tabs);
        ImGui::TextDisabled("Set DeveloperMode=1 under [Debug] in nierframework/config.ini to show them at startup.");
    }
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
    static bool initialized = false;
    if (!initialized) {
        g_developer_tabs = config::get().developer_mode;
        initialized = true;
    }

    if (config::get().ui_self_test) {
        // Smoke-test mode: every panel, every frame, each in its own window.
        const std::pair<const char*, void (*)()> panels[] = {
            {"selftest: General", &draw_general_tab},
            {"selftest: Diagnostics", &draw_diagnostics},
            {"selftest: Player", &draw_player_panel},
            {"selftest: Camera", &draw_camera_panel},
            {"selftest: Game", &draw_game_panel},
            {"selftest: Functions", &draw_functions_panel},
            {"selftest: Entities", &draw_entity_explorer},
            {"selftest: Scripts", &draw_scripts_panel},
            {"selftest: Plugins", &draw_plugins_panel},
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
            const std::pair<const char*, void (*)()> tabs[] = {
                {"General", &draw_general_tab},
                {"Player", &draw_player_panel},
                {"Game", &draw_game_panel},
                {"Functions", &draw_functions_panel},
                {"Scripts", &draw_scripts_panel},
                {"Plugins", &draw_plugins_panel},
                {"Log", &draw_log_console},
            };
            for (const auto& [name, fn] : tabs) {
                if (ImGui::BeginTabItem(name)) {
                    fn();
                    ImGui::EndTabItem();
                }
            }

            // Developer tabs: SDK / reversing tools, hidden from players.
            if (g_developer_tabs) {
                const std::pair<const char*, void (*)()> dev_tabs[] = {
                    {"Entities", &draw_entity_explorer},
                    {"Camera", &draw_camera_panel},
                    {"Anchors", &draw_anchors_panel},
                    {"Hooks", &draw_hooks_tab},
                };
                for (const auto& [name, fn] : dev_tabs) {
                    if (ImGui::BeginTabItem(name)) {
                        fn();
                        ImGui::EndTabItem();
                    }
                }
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}
} // namespace nierfw::ui
