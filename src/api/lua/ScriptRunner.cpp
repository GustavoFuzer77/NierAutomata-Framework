#include <algorithm>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>

#include <imgui.h>
#include <spdlog/spdlog.h>

#include "Bindings.hpp"
#include "EntityBindings.hpp"
#include "core/CameraHook.hpp"
#include "core/MeshOverrides.hpp"
#include "sdk/Spawn.hpp"
#include "core/PodHooks.hpp"
#include "core/EventBus.hpp"
#include "core/GameThread.hpp"
#include "core/Paths.hpp"
#include "sdk/EntityList.hpp"

#include "ScriptRunner.hpp"

namespace nierfw::lua {
namespace {
// Everything sol-related lives here so the header stays light.
struct LuaRuntime {
    sol::state state{};
    CallbackLists callbacks{};
    std::string current_script{};
};

// THREADING: the Lua state is used from the render thread (on_frame / on_draw_ui) and the game thread
// (on_update + entity events). Every access holds this mutex (recursive: the game may Present from
// inside its own update, and callbacks may call back into us).
std::recursive_mutex g_lua_mutex{};
std::unique_ptr<LuaRuntime> g_rt{};

// Entity / input events captured on arbitrary threads, delivered to Lua later on a known thread.
struct EntityEvent {
    bool spawn;
    uint32_t handle;
};
std::mutex g_events_mutex{};
std::deque<EntityEvent> g_entity_events{};
std::deque<core::InputEvent> g_input_events{};
std::deque<core::DamageEvent> g_damage_events{};
constexpr size_t MAX_QUEUED_EVENTS = 4096;

// Runs every enabled callback; a callback that errors is disabled and its script is flagged.
template <typename... Args>
void run_callbacks(std::vector<Callback>& callbacks, std::vector<ScriptRunner::ScriptInfo>& scripts, const char* event, bool push_id,
    Args&&... args) {
    // Index-based with a size snapshot: a callback may register new callbacks (push_back), which
    // would invalidate iterators/references. New callbacks start running on the next event.
    const size_t count = callbacks.size();
    for (size_t i = 0; i < count; ++i) {
        if (callbacks[i].disabled) {
            continue;
        }

        const std::string script = callbacks[i].script;
        const sol::protected_function fn = callbacks[i].fn;

        g_rt->current_script = script;
        if (push_id) {
            ImGui::PushID(script.c_str());
        }

        const sol::protected_function_result result = fn(args...);

        if (push_id) {
            ImGui::PopID();
        }

        if (!result.valid()) {
            const sol::error err = result;
            callbacks[i].disabled = true;
            spdlog::error("[Lua:{}] error in {} callback (callback disabled): {}", script, event, err.what());

            for (auto& s : scripts) {
                if (s.name == script) {
                    s.error = std::string{event} + ": " + err.what();
                }
            }
        }
    }

    g_rt->current_script.clear();
}

template <typename T> void push_bounded(std::deque<T>& q, T value) {
    std::scoped_lock _{g_events_mutex};
    if (q.size() < MAX_QUEUED_EVENTS) {
        q.push_back(std::move(value));
    }
}

template <typename T> std::deque<T> take(std::deque<T>& q) {
    std::scoped_lock _{g_events_mutex};
    std::deque<T> out{};
    out.swap(q);
    return out;
}
} // namespace

ScriptRunner& ScriptRunner::get() {
    static ScriptRunner instance{};
    return instance;
}

void ScriptRunner::subscribe_events() {
    auto& bus = core::EventBus::get();
    bus.on_update([] { ScriptRunner::get().on_update(); });
    bus.on_entity_spawn([](uint32_t handle, uintptr_t) { push_bounded(g_entity_events, EntityEvent{true, handle}); });
    bus.on_entity_destroy([](uint32_t handle, uintptr_t) { push_bounded(g_entity_events, EntityEvent{false, handle}); });
    bus.on_input([](const core::InputEvent& e) { push_bounded(g_input_events, e); });
    bus.on_damage([](const core::DamageEvent& e) { push_bounded(g_damage_events, e); });
}

void ScriptRunner::unload_all() {
    core::camera::clear_script_offset(); // a reloaded script must set it again
    core::camera::clear_script_focus();
    core::camera::clear_script_subject();
    core::pod::release_all();
    core::pod::set_block_buttons(false);
    core::pod::set_block_movement(false);
    core::pod::clear_position();
    core::mesh_override::clear_all();
    sdk::spawn::clear_visual_overrides(sdk::spawn::Owner::Lua); // a native plugin's rules stay
    g_rt.reset(); // destroys callbacks before the state that owns them (member order)
    m_scripts.clear();
}

void ScriptRunner::load_all() {
    unload_all();
    g_rt = std::make_unique<LuaRuntime>();

    auto& lua = g_rt->state;
    // Mods are trusted like native plugins (same as REFramework): io/os/package are available.
    lua.open_libraries(sol::lib::base, sol::lib::package, sol::lib::coroutine, sol::lib::string, sol::lib::table, sol::lib::math,
        sol::lib::utf8, sol::lib::os, sol::lib::io);

    bind_nier(lua, BindingContext{&g_rt->callbacks, &g_rt->current_script});
    bind_imgui(lua);

    const auto dir = paths::framework_dir() / L"autorun";
    std::error_code ec{};
    std::filesystem::create_directories(dir, ec);

    std::vector<std::filesystem::path> files{};
    for (const auto& entry : std::filesystem::directory_iterator{dir, ec}) {
        if (entry.is_regular_file() && entry.path().extension() == L".lua") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end()); // deterministic load order

    // Let scripts require() siblings in autorun/.
    lua["package"]["path"] = paths::to_utf8(dir / L"?.lua") + ";" + lua["package"]["path"].get<std::string>();

    for (const auto& file : files) {
        ScriptInfo info{paths::to_utf8(file.filename())};
        g_rt->current_script = info.name;

        const auto result = lua.safe_script_file(paths::to_utf8(file), sol::script_pass_on_error);
        if (result.valid()) {
            info.loaded = true;
            spdlog::info("[Lua] Loaded {}", info.name);
        } else {
            const sol::error err = result;
            info.error = err.what();
            spdlog::error("[Lua] Failed to load {}: {}", info.name, info.error);
        }

        m_scripts.push_back(std::move(info));
    }

    g_rt->current_script.clear();
    spdlog::info("[Lua] {} script(s) loaded from {}", m_scripts.size(), paths::to_utf8(dir));
}

void ScriptRunner::deliver_entity_events() {
    for (const auto& e : take(g_entity_events)) {
        if (e.spawn) {
            run_callbacks(g_rt->callbacks.on_entity_spawn, m_scripts, "on_entity_spawn", false, LuaEntity{e.handle});
        } else {
            run_callbacks(g_rt->callbacks.on_entity_destroy, m_scripts, "on_entity_destroy", false, e.handle);
        }
    }
    for (const auto& e : take(g_damage_events)) {
        sol::object attacker = e.attacker != 0 && sdk::EntityList::get_by_handle(e.attacker)
                                   ? sol::make_object(g_rt->state, LuaEntity{e.attacker})
                                   : sol::make_object(g_rt->state, sol::lua_nil);
        run_callbacks(g_rt->callbacks.on_damage, m_scripts, "on_damage", false, LuaEntity{e.victim}, attacker, e.amount, e.hp);
    }
}

void ScriptRunner::on_frame() {
    std::scoped_lock _{g_lua_mutex};

    if (!m_initialized || m_reload_requested.exchange(false)) {
        if (!m_initialized) {
            subscribe_events();
        }
        m_initialized = true;
        try {
            load_all();
        } catch (const std::exception& e) {
            spdlog::error("[Lua] Script load failed: {}", e.what());
        }
    }

    if (!g_rt) {
        return;
    }

    // Without a game tick, entity events would never be delivered: deliver them here instead.
    if (core::game_thread::stats().source == core::game_thread::TickSource::None) {
        deliver_entity_events();
    }

    for (const auto& e : take(g_input_events)) {
        run_callbacks(g_rt->callbacks.on_input, m_scripts, "on_input", false, e.message, e.wparam, e.lparam);
    }

    run_callbacks(g_rt->callbacks.on_frame, m_scripts, "on_frame", false);
}

void ScriptRunner::on_update() {
    std::scoped_lock _{g_lua_mutex};
    if (!g_rt) {
        return;
    }

    deliver_entity_events();
    run_callbacks(g_rt->callbacks.on_update, m_scripts, "on_update", false);
}

void ScriptRunner::on_draw_ui() {
    std::scoped_lock _{g_lua_mutex};
    if (!g_rt) {
        return;
    }

    set_imgui_allowed(true);
    run_callbacks(g_rt->callbacks.on_draw_ui, m_scripts, "on_draw_ui", true);
    set_imgui_allowed(false);
}

std::vector<ScriptRunner::ScriptInfo> ScriptRunner::scripts() const {
    std::scoped_lock _{g_lua_mutex};
    return m_scripts;
}

size_t ScriptRunner::callback_count() const {
    std::scoped_lock _{g_lua_mutex};
    if (!g_rt) {
        return 0;
    }
    const auto& c = g_rt->callbacks;
    return c.on_frame.size() + c.on_draw_ui.size() + c.on_update.size() + c.on_entity_spawn.size() + c.on_entity_destroy.size() + c.on_damage.size() +
           c.on_input.size();
}
} // namespace nierfw::lua
