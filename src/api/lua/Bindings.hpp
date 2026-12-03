#pragma once

#include <functional>
#include <string>
#include <vector>

#include <sol/sol.hpp>

namespace nierfw::lua {
// Callback registered by a script (nier.on_*).
struct Callback {
    sol::protected_function fn;
    std::string script;   // owning script, for error messages
    bool disabled{false}; // set after the first error so a broken callback doesn't spam the log
};

struct CallbackLists {
    std::vector<Callback> on_frame{};          // render thread
    std::vector<Callback> on_draw_ui{};        // render thread, inside the Scripts tab
    std::vector<Callback> on_update{};         // game thread
    std::vector<Callback> on_entity_spawn{};   // game thread (queued), fn(entity)
    std::vector<Callback> on_entity_destroy{}; // game thread (queued), fn(handle)
    std::vector<Callback> on_input{};          // render thread (queued), fn(message, wparam, lparam)
    std::vector<Callback> on_damage{};         // game thread (queued), fn(victim, attacker|nil, amount, hp)
};

struct BindingContext {
    CallbackLists* callbacks{};
    const std::string* current_script{}; // script being loaded/run right now (owner of new callbacks)
};

// The `nier` table: on_* registration, log, get_player, entities (EntityBindings).
void bind_nier(sol::state& lua, BindingContext ctx);

// Name of the script whose code is running right now (loading or inside a callback), "?" outside scripts.
std::string current_script_name();

// Minimal `imgui` table. Functions error out unless called from inside nier.on_draw_ui.
void bind_imgui(sol::state& lua);
void set_imgui_allowed(bool allowed);
} // namespace nierfw::lua
