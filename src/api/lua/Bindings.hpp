#pragma once

#include <functional>
#include <string>

#include <sol/sol.hpp>

namespace nierfw::lua {
// Callback registered by a script (nier.on_frame / nier.on_draw_ui).
struct Callback {
    sol::protected_function fn;
    std::string script;   // owning script, for error messages
    bool disabled{false}; // set after the first error so a broken callback doesn't spam the log
};

struct BindingContext {
    std::vector<Callback>* on_frame{};
    std::vector<Callback>* on_draw_ui{};
    const std::string* current_script{}; // script being loaded right now (owner of new callbacks)
};

// The `nier` table: on_frame, on_draw_ui, log, get_player.
void bind_nier(sol::state& lua, BindingContext ctx);

// Minimal `imgui` table. Functions error out unless called from inside nier.on_draw_ui.
void bind_imgui(sol::state& lua);
void set_imgui_allowed(bool allowed);
} // namespace nierfw::lua
