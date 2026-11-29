#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <vector>

namespace nierfw::core {
// Input event (WndProc keyboard/mouse messages). Delivered on the thread that pumps the game window.
struct InputEvent {
    uint32_t message; // WM_KEYDOWN, WM_KEYUP, WM_SYSKEYDOWN, WM_SYSKEYUP, WM_CHAR, WM_MOUSEWHEEL...
    uint64_t wparam;
    int64_t lparam;
};

// Process-wide event hub. Subscribing/unsubscribing is thread-safe; callbacks run on the thread that
// dispatches the event (documented per event) and must not block.
//
//   on_update        game thread, once per game tick (see core/GameThread.hpp for the tick source)
//   on_entity_spawn  thread that spawned the entity (usually the game thread), right after creation
//   on_entity_destroy thread that terminated the entity, right before it goes away
//   on_input         window thread, for every keyboard/mouse message reaching the game window
//   on_frame         render thread, once per frame of the game's swapchain, before the UI is built
//   on_draw_ui       render thread, inside the menu's "Plugins" tab (ImGui calls allowed)
class EventBus {
public:
    using Id = uint64_t;
    using UpdateFn = std::function<void()>;
    using EntityFn = std::function<void(uint32_t handle, uintptr_t entity)>;
    using InputFn = std::function<void(const InputEvent&)>;

    static EventBus& get();

    Id on_update(UpdateFn fn);
    Id on_entity_spawn(EntityFn fn);
    Id on_entity_destroy(EntityFn fn);
    Id on_input(InputFn fn);
    Id on_frame(UpdateFn fn);
    Id on_draw_ui(UpdateFn fn);
    void remove(Id id);

    // Called by the hooks.
    void dispatch_update();
    void dispatch_entity_spawn(uint32_t handle, uintptr_t entity);
    void dispatch_entity_destroy(uint32_t handle, uintptr_t entity);
    void dispatch_input(const InputEvent& e);
    void dispatch_frame();
    void dispatch_draw_ui();

private:
    template <typename Fn> struct Slot {
        Id id;
        Fn fn;
    };

    template <typename Fn> Id add(std::vector<Slot<Fn>>& list, Fn fn);
    template <typename Fn, typename... Args> void dispatch(std::vector<Slot<Fn>>& list, const char* name, Args&&... args);

    std::mutex m_mutex{};
    Id m_next_id{1};
    std::vector<Slot<UpdateFn>> m_update{};
    std::vector<Slot<EntityFn>> m_spawn{};
    std::vector<Slot<EntityFn>> m_destroy{};
    std::vector<Slot<InputFn>> m_input{};
    std::vector<Slot<UpdateFn>> m_frame{};
    std::vector<Slot<UpdateFn>> m_draw_ui{};
};
} // namespace nierfw::core
