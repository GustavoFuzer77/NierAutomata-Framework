#include <imgui.h>

#include "api/lua/ScriptRunner.hpp"

#include "ScriptsPanel.hpp"

namespace nierfw::ui {
void draw_scripts_panel() {
    auto& runner = lua::ScriptRunner::get();

    if (ImGui::Button("Reload scripts")) {
        runner.request_reload();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%zu script(s), %zu callback(s) - folder: nierframework/autorun", runner.scripts().size(), runner.callback_count());

    for (const auto& s : runner.scripts()) {
        if (!s.loaded) {
            ImGui::TextColored(ImVec4{1.0f, 0.4f, 0.4f, 1.0f}, "[load error] %s", s.name.c_str());
        } else if (!s.error.empty()) {
            ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "[callback disabled] %s", s.name.c_str());
        } else {
            ImGui::TextColored(ImVec4{0.4f, 1.0f, 0.4f, 1.0f}, "[ok] %s", s.name.c_str());
        }

        if (!s.error.empty()) {
            ImGui::Indent();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(s.error.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Unindent();
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Script UI (nier.on_draw_ui)");
    runner.on_draw_ui();
}
} // namespace nierfw::ui
