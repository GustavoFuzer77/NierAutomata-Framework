#include <algorithm>
#include <filesystem>
#include <memory>

#include <imgui.h>
#include <spdlog/spdlog.h>

#include "Bindings.hpp"
#include "core/Paths.hpp"

#include "ScriptRunner.hpp"

namespace nierfw::lua {
namespace {
// Everything sol-related lives here so the header stays light.
struct LuaRuntime {
    sol::state state{};
    std::vector<Callback> on_frame{};
    std::vector<Callback> on_draw_ui{};
    std::string current_script{};
};

std::unique_ptr<LuaRuntime> g_rt{};

// Runs every enabled callback; a callback that errors is disabled and its script is flagged.
void run_callbacks(std::vector<Callback>& callbacks, std::vector<ScriptRunner::ScriptInfo>& scripts, const char* event, bool push_id) {
    // Index-based with a size snapshot: a callback may register new callbacks (push_back), which
    // would invalidate iterators/references. New callbacks start running next frame.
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

        const sol::protected_function_result result = fn();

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
} // namespace

ScriptRunner& ScriptRunner::get() {
    static ScriptRunner instance{};
    return instance;
}

void ScriptRunner::unload_all() {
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

    bind_nier(lua, BindingContext{&g_rt->on_frame, &g_rt->on_draw_ui, &g_rt->current_script});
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

void ScriptRunner::on_frame() {
    if (!m_initialized || m_reload_requested.exchange(false)) {
        m_initialized = true;
        try {
            load_all();
        } catch (const std::exception& e) {
            spdlog::error("[Lua] Script load failed: {}", e.what());
        }
    }

    if (g_rt) {
        run_callbacks(g_rt->on_frame, m_scripts, "on_frame", false);
    }
}

void ScriptRunner::on_draw_ui() {
    if (!g_rt) {
        return;
    }

    set_imgui_allowed(true);
    run_callbacks(g_rt->on_draw_ui, m_scripts, "on_draw_ui", true);
    set_imgui_allowed(false);
}

size_t ScriptRunner::callback_count() const {
    return g_rt ? g_rt->on_frame.size() + g_rt->on_draw_ui.size() : 0;
}
} // namespace nierfw::lua
