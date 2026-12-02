#include <algorithm>
#include <cctype>
#include <string>

#include <imgui.h>

#include "core/GameThread.hpp"
#include "sdk/GameState.hpp"
#include "sdk/ScriptCatalog.hpp"

#include "GamePanel.hpp"

namespace nierfw::ui {
namespace {
const ImVec4 OK{0.4f, 1.0f, 0.4f, 1.0f};
const ImVec4 WARN{1.0f, 0.8f, 0.3f, 1.0f};

std::string lower(std::string s) {
    std::ranges::transform(s, s.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    return s;
}
} // namespace

void draw_game_panel() {
    using namespace sdk::game;

    const auto loading = is_loading();
    if (!loading) {
        ImGui::TextColored(WARN, "Loading flag unavailable (LoadingFlag anchor)");
    } else {
        ImGui::TextColored(*loading ? WARN : OK, "Loading: %s", *loading ? "yes" : "no");
    }

    if (const auto paused = is_paused()) {
        ImGui::TextColored(*paused ? WARN : OK, "Pause menu: %s", *paused ? "open" : "closed");
    } else {
        ImGui::TextColored(WARN, "Pause state unavailable (PauseState anchor)");
    }

    ImGui::SeparatorText("Character speed");
    if (const auto current = speed()) {
        float value = *current;
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::SliderFloat("Character speed", &value, MIN_SPEED, MAX_SPEED, "%.2fx", ImGuiSliderFlags_AlwaysClamp)) {
            core::game_thread::run_on_game_thread([value] { set_speed(value); });
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset (1.0)")) {
            core::game_thread::run_on_game_thread([] { set_speed(1.0f); });
        }
        const auto eff = effective_speed(0);
        ImGui::TextDisabled("Character speed (speed category 0): player and enemies; camera/world unaffected. Effective this frame: %.3f. Lua: nier.game.get_speed / set_speed.",
            eff.value_or(0.0f));
    } else {
        ImGui::TextColored(WARN, "Character speed unavailable (SpeedManager anchor)");
    }

    ImGui::Spacing();
    if (!ImGui::CollapsingHeader("Advanced: game flag words")) {
        return;
    }
    ImGui::TextDisabled("What the game's MiscState.<GROUP>_CK script functions read. Lua: nier.game.flag / flags / set_flag.");
    ImGui::TextDisabled("Observed: STP %u = loading, GAME %u = talking to an NPC.", known::STP_LOADING, known::GAME_TALKING);

    for (const auto g : {FlagGroup::STA, FlagGroup::STP, FlagGroup::GAME, FlagGroup::DISP}) {
        const auto bits = set_flags(g);
        std::string s{};
        for (const auto b : bits) {
            s += std::to_string(b) + ' ';
        }
        ImGui::Text("%-4s (%3u bits):", group_name(g), group_bits(g));
        ImGui::SameLine();
        ImGui::TextUnformatted(s.empty() ? "-" : s.c_str());
    }
}

void draw_functions_panel() {
    static char filter[128]{};
    static bool callable_only = false;

    const auto cat = sdk::script::catalog();
    if (!cat) {
        ImGui::TextColored(WARN, "Script-function table not available yet (ScriptFunctions anchor / game still starting).");
        return;
    }

    const auto callable = std::ranges::count_if(*cat, [](const auto& f) { return f.callable() && f.on_entity; });
    ImGui::Text("%zu functions, %zu callable from Lua with entity:call(name, ...)", cat->size(), static_cast<size_t>(callable));
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##filter", "filter (e.g. Pl0000.set, MiscState)", filter, sizeof(filter));
    ImGui::SameLine();
    ImGui::Checkbox("Callable only", &callable_only);

    const auto f = lower(filter);
    std::vector<const sdk::script::Function*> rows{};
    for (const auto& fn : *cat) {
        if ((!callable_only || (fn.callable() && fn.on_entity)) && (f.empty() || lower(fn.name).find(f) != std::string::npos)) {
            rows.push_back(&fn);
        }
    }

    constexpr auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
    if (!ImGui::BeginTable("script_functions", 3, flags)) {
        return;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Signature", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Owner", ImGuiTableColumnFlags_WidthFixed, 160.0f);
    ImGui::TableSetupColumn("Lua", ImGuiTableColumnFlags_WidthFixed, 110.0f);
    ImGui::TableHeadersRow();

    ImGuiListClipper clipper{};
    clipper.Begin(static_cast<int>(rows.size()));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const auto& fn = *rows[static_cast<size_t>(i)];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(fn.display().c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(fn.parsed ? fn.sig.owner.c_str() : "?");
            ImGui::TableNextColumn();
            if (fn.callable() && fn.on_entity) {
                ImGui::TextColored(OK, "entity:call");
            } else if (!fn.on_entity && fn.parsed) {
                ImGui::TextDisabled("system (n/a)");
            } else {
                ImGui::TextDisabled("args n/a");
            }
        }
    }
    ImGui::EndTable();
}
} // namespace nierfw::ui
