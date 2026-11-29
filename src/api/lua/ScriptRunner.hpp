#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace nierfw::lua {
// Owns the Lua state and every script in nierframework/autorun/*.lua.
//
// THREADING: every function here must be called on the render thread (inside the Present hook).
// The Lua state is never touched from any other thread. Requests from other threads (e.g. the UI
// "Reload" button, which also runs on the render thread anyway) only set a flag that is consumed here.
class ScriptRunner {
public:
    static ScriptRunner& get();

    // Called every frame from Present, before the ImGui frame is built. Loads scripts on the first
    // call, handles pending reloads, then runs nier.on_frame callbacks.
    void on_frame();

    // Called inside the ImGui frame (Scripts tab). Runs nier.on_draw_ui callbacks.
    void on_draw_ui();

    // Thread-safe: reload happens at the start of the next frame.
    void request_reload() { m_reload_requested = true; }

    struct ScriptInfo {
        std::string name;
        bool loaded{};
        std::string error; // load error or the error that disabled one of its callbacks
    };
    const std::vector<ScriptInfo>& scripts() const { return m_scripts; }
    size_t callback_count() const;

private:
    ScriptRunner() = default;
    void load_all();
    void unload_all();

    std::vector<ScriptInfo> m_scripts{};
    bool m_initialized{};
    std::atomic_bool m_reload_requested{false};
};
} // namespace nierfw::lua
