#include <string>
#include <vector>

#include <imgui.h>

#include "sdk/EntityList.hpp"
#include "sdk/Rtti.hpp"

#include "EntityDetails.hpp"
#include "EntityExplorer.hpp"

namespace nierfw::ui {
namespace {
enum class Category { All, WithBehavior, Characters, Players, Enemies, Npcs, Animals, Other, NoBehavior };

constexpr const char* CATEGORY_NAMES[] = {
    "All",
    "With behavior",
    "Characters (BehaviorAppBase)",
    "Players (Pl0000)",
    "Enemies (EmBase)",
    "NPCs (NPC)",
    "Animals (BaAnimal)",
    "Other classes",
    "No behavior",
};

struct Row {
    uint32_t handle;
    uintptr_t entity;
    std::string name;
    std::string class_name;
};

int g_category = static_cast<int>(Category::Characters);
ImGuiTextFilter g_filter{};
std::optional<uint32_t> g_selected{};

bool matches(Category cat, const sdk::rtti::ClassInfo* info) {
    using sdk::rtti::derives_from;
    switch (cat) {
    case Category::All:
        return true;
    case Category::WithBehavior:
        return info != nullptr;
    case Category::Characters:
        return info != nullptr && derives_from(*info, "BehaviorAppBase");
    case Category::Players:
        return info != nullptr && derives_from(*info, "Pl0000");
    case Category::Enemies:
        return info != nullptr && derives_from(*info, "EmBase");
    case Category::Npcs:
        return info != nullptr && derives_from(*info, "NPC");
    case Category::Animals:
        return info != nullptr && derives_from(*info, "BaAnimal");
    case Category::Other:
        return info != nullptr && !derives_from(*info, "BehaviorAppBase");
    case Category::NoBehavior:
        return info == nullptr;
    }
    return true;
}
} // namespace

std::optional<uint32_t> selected_entity_handle() {
    return g_selected;
}

void draw_entity_explorer() {
    if (!sdk::EntityList::capacity()) {
        ImGui::TextColored(ImVec4{1.0f, 0.4f, 0.4f, 1.0f}, "EntityList unavailable (anchor failed or not allocated yet)");
        return;
    }

    ImGui::SetNextItemWidth(220.0f);
    ImGui::Combo("Category", &g_category, CATEGORY_NAMES, IM_ARRAYSIZE(CATEGORY_NAMES));
    ImGui::SameLine();
    g_filter.Draw("Filter (name or class)", 200.0f);

    // Collect the filtered rows once per frame, then draw with a clipper.
    std::vector<Row> rows{};
    size_t total = 0;
    sdk::EntityList::for_each([&](const sdk::EntityList::Entry& e) {
        ++total;
        const sdk::Entity ent{e.entity};
        const auto behavior = ent.behavior();
        const auto info = behavior ? sdk::rtti::from_object(*behavior) : nullptr;

        if (!matches(static_cast<Category>(g_category), info.get())) {
            return true;
        }

        Row row{e.handle, e.entity, ent.name().value_or("<invalid>"), info ? info->name : (behavior ? "<no RTTI>" : "-")};
        if (!g_filter.PassFilter(row.name.c_str()) && !g_filter.PassFilter(row.class_name.c_str())) {
            return true;
        }

        rows.push_back(std::move(row));
        return true;
    });

    ImGui::Text("%zu shown / %zu entities (game counter: %u)", rows.size(), total, sdk::EntityList::count().value_or(0));

    const float details_height = g_selected ? 260.0f : 0.0f;
    constexpr auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;

    if (ImGui::BeginTable("entity_table", 3, flags, ImVec2{0, -details_height})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Handle", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Class");
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper{};
        clipper.Begin(static_cast<int>(rows.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const auto& r = rows[static_cast<size_t>(i)];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();

                char label[32]{};
                std::snprintf(label, sizeof(label), "%08X", r.handle);
                const bool selected = g_selected && *g_selected == r.handle;
                if (ImGui::Selectable(label, selected, ImGuiSelectableFlags_SpanAllColumns)) {
                    g_selected = selected ? std::nullopt : std::optional{r.handle};
                }

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(r.name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(r.class_name.c_str());
            }
        }

        ImGui::EndTable();
    }

    if (g_selected) {
        ImGui::BeginChild("entity_details", ImVec2{0, 0}, ImGuiChildFlags_Borders);
        if (!draw_entity_details(*g_selected)) {
            g_selected.reset(); // entity is gone
        }
        ImGui::EndChild();
    }
}
} // namespace nierfw::ui
