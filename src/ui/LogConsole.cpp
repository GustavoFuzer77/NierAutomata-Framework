#include <imgui.h>

#include "core/Log.hpp"

#include "LogConsole.hpp"

namespace nierfw::ui {
namespace {
ImVec4 level_color(spdlog::level::level_enum level) {
    switch (level) {
    case spdlog::level::trace:
    case spdlog::level::debug:
        return ImVec4{0.6f, 0.6f, 0.6f, 1.0f};
    case spdlog::level::warn:
        return ImVec4{1.0f, 0.8f, 0.3f, 1.0f};
    case spdlog::level::err:
    case spdlog::level::critical:
        return ImVec4{1.0f, 0.4f, 0.4f, 1.0f};
    default:
        return ImVec4{0.9f, 0.9f, 0.9f, 1.0f};
    }
}

ImGuiTextFilter g_filter{};
bool g_autoscroll{true};
} // namespace

void draw_log_console() {
    if (ImGui::Button("Limpar")) {
        log::clear_lines();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &g_autoscroll);
    ImGui::SameLine();
    g_filter.Draw("Filtro", 200.0f);

    ImGui::BeginChild("log_lines", ImVec2{0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);

    // NOTE: never log from inside this visitor (it holds the log buffer lock).
    log::for_each_line([](const log::Line& line) {
        if (!g_filter.PassFilter(line.text.c_str())) {
            return;
        }
        ImGui::PushStyleColor(ImGuiCol_Text, level_color(line.level));
        ImGui::TextUnformatted(line.text.c_str());
        ImGui::PopStyleColor();
    });

    if (g_autoscroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }

    ImGui::EndChild();
}
} // namespace nierfw::ui
