#include <string>

#include <imgui.h>

#include "sdk/EntityList.hpp"
#include "core/GameThread.hpp"
#include "sdk/Fields.hpp"
#include "sdk/ScriptFunctions.hpp"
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

    // HP through the game's own script functions (executed on the game thread, sampled here).
    if (sdk::rtti::derives_from(*info, "BehaviorAppBase")) {
        sdk::script::request_hp(handle);
        if (const auto hp = sdk::script::last_hp(handle); hp) {
            ImGui::Text("getHp() / getHpMax(): %d / %d", hp->hp, hp->hp_max);
        } else {
            ImGui::TextDisabled("getHp(): waiting for the game thread (tick source: %s)",
                core::game_thread::to_string(core::game_thread::stats().source));
        }
    }

    // Known fields of every class in the hierarchy, base classes first.
    constexpr auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit;
    if (!ImGui::BeginTable("fields", 6, flags)) {
        return true;
    }

    ImGui::TableSetupColumn("Class");
    ImGui::TableSetupColumn("Field");
    ImGui::TableSetupColumn("Offset");
    ImGui::TableSetupColumn("Type");
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Status");
    ImGui::TableHeadersRow();

    for (auto it = info->bases.rbegin(); it != info->bases.rend(); ++it) {
        for (const auto* f : sdk::fields::for_class(*it)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(f->owner);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(f->name);
            ImGui::TableNextColumn();
            ImGui::Text("+0x%X", f->offset);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(sdk::fields::to_string(f->type));
            ImGui::TableNextColumn();
            const auto value = sdk::fields::read_formatted(*f, *behavior);
            if (value) {
                ImGui::TextUnformatted(value->c_str());
            } else {
                ImGui::TextDisabled("unreadable");
            }

            ImGui::TableNextColumn();
            const auto check = f->check != nullptr ? f->check(ent->address(), *behavior) : std::nullopt;
            if (check.has_value()) {
                ImGui::TextColored(*check ? ImVec4{0.4f, 1.0f, 0.4f, 1.0f} : ImVec4{1.0f, 0.4f, 0.4f, 1.0f},
                    *check ? "self-check OK" : "self-check FAIL");
            } else if (f->status == sdk::fields::Status::Validated) {
                ImGui::TextColored(ImVec4{0.4f, 1.0f, 0.4f, 1.0f}, "validated");
            } else {
                ImGui::TextColored(ImVec4{1.0f, 0.8f, 0.3f, 1.0f}, "unverified");
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", f->note);
            }
        }
    }

    ImGui::EndTable();
    return true;
}
} // namespace nierfw::ui
