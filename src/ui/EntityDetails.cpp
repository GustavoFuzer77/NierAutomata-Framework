#include <string>

#include <imgui.h>

#include "sdk/EntityList.hpp"
#include "sdk/Rtti.hpp"

#include "EntityDetails.hpp"

namespace nierfw::ui {
bool draw_entity_details(uint32_t handle) {
    const auto ent = sdk::EntityList::get_by_handle(handle);
    if (!ent) {
        return false;
    }

    ImGui::Text("%s  (handle %08X)", ent->name().value_or("<invalid>").c_str(), handle);
    ImGui::Text("Entity: %llX", static_cast<unsigned long long>(ent->address()));

    const auto behavior = ent->behavior();
    if (!behavior) {
        ImGui::TextDisabled("No behavior object");
        return true;
    }

    ImGui::SameLine();
    ImGui::Text("  Behavior: %llX", static_cast<unsigned long long>(*behavior));

    const auto info = sdk::rtti::from_object(*behavior);
    if (info == nullptr) {
        ImGui::TextDisabled("Behavior has no readable RTTI");
        return true;
    }

    std::string chain{};
    for (const auto& b : info->bases) {
        chain += (chain.empty() ? "" : " : ") + b;
    }
    ImGui::TextWrapped("Class: %s", chain.c_str());
    return true;
}
} // namespace nierfw::ui
