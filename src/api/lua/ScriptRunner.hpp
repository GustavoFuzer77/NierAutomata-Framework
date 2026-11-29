#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace nierfw::lua {
// Owns the Lua state and every script in nierframework/autorun/*.lua.
//
// THREADING: Lua runs on two threads, always under one (recursive) mutex:
//   render thread: on_frame, on_draw_ui, on_input (queued from the window thread)
//   game thread:   on_update, on_entity_spawn / on_entity_destroy (queued from the hooks)
// Entity/input events are never delivered on the thread that raised them.
class ScriptRunner {
public:
    static ScriptRunner& get();

    // Called every frame from Present, before the ImGui frame is built. Loads scripts on the first
    // call, handles pending reloads, then runs nier.on_frame callbacks.
    void on_frame();

    // Called inside the ImGui frame (Scripts tab). Runs nier.on_draw_ui callbacks.
    void on_draw_ui();

    // Called on every game tick (EventBus on_update, game thread).
    void on_update();

    // Thread-safe: reload happens at the start of the next frame.
    void request_reload() { m_reload_requested = true; }

    struct ScriptInfo {
        std::string name;
        bool loaded{};
        std::string error; // load error or the error that disabled one of its callbacks
    };
    std::vector<ScriptInfo> scripts() const; // copy, thread-safe
    size_t callback_count() const;

private:
    ScriptRunner() = default;
    void load_all();
    void unload_all();
    void subscribe_events();
    void deliver_entity_events();

    std::vector<ScriptInfo> m_scripts{};
    bool m_initialized{};
    std::atomic_bool m_reload_requested{false};
};
} // namespace nierfw::lua
