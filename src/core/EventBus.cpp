#include <algorithm>

#include <spdlog/spdlog.h>

#include "EventBus.hpp"

namespace nierfw::core {
EventBus& EventBus::get() {
    static EventBus instance{};
    return instance;
}

template <typename Fn> EventBus::Id EventBus::add(std::vector<Slot<Fn>>& list, Fn fn) {
    std::scoped_lock _{m_mutex};
    const auto id = m_next_id++;
    list.push_back(Slot<Fn>{id, std::move(fn)});
    return id;
}

template <typename Fn, typename... Args> void EventBus::dispatch(std::vector<Slot<Fn>>& list, const char* name, Args&&... args) {
    // Copy under the lock, call without it: callbacks may subscribe/unsubscribe.
    std::vector<Slot<Fn>> copy{};
    {
        std::scoped_lock _{m_mutex};
        if (list.empty()) {
            return;
        }
        copy = list;
    }

    for (auto& slot : copy) {
        try {
            slot.fn(args...);
        } catch (const std::exception& e) {
            spdlog::error("[EventBus] {} subscriber #{} threw: {}", name, slot.id, e.what());
        } catch (...) {
            spdlog::error("[EventBus] {} subscriber #{} threw an unknown exception", name, slot.id);
        }
    }
}

EventBus::Id EventBus::on_update(UpdateFn fn) {
    return add(m_update, std::move(fn));
}

EventBus::Id EventBus::on_entity_spawn(EntityFn fn) {
    return add(m_spawn, std::move(fn));
}

EventBus::Id EventBus::on_entity_destroy(EntityFn fn) {
    return add(m_destroy, std::move(fn));
}

EventBus::Id EventBus::on_input(InputFn fn) {
    return add(m_input, std::move(fn));
}

EventBus::Id EventBus::on_frame(UpdateFn fn) {
    return add(m_frame, std::move(fn));
}

EventBus::Id EventBus::on_draw_ui(UpdateFn fn) {
    return add(m_draw_ui, std::move(fn));
}

EventBus::Id EventBus::on_damage(DamageFn fn) {
    return add(m_damage, std::move(fn));
}

void EventBus::remove(Id id) {
    std::scoped_lock _{m_mutex};
    const auto erase = [id](auto& list) { std::erase_if(list, [id](const auto& s) { return s.id == id; }); };
    erase(m_update);
    erase(m_spawn);
    erase(m_destroy);
    erase(m_input);
    erase(m_frame);
    erase(m_draw_ui);
    erase(m_damage);
}

void EventBus::dispatch_update() {
    dispatch(m_update, "on_update");
}

void EventBus::dispatch_entity_spawn(uint32_t handle, uintptr_t entity) {
    dispatch(m_spawn, "on_entity_spawn", handle, entity);
}

void EventBus::dispatch_entity_destroy(uint32_t handle, uintptr_t entity) {
    dispatch(m_destroy, "on_entity_destroy", handle, entity);
}

void EventBus::dispatch_input(const InputEvent& e) {
    dispatch(m_input, "on_input", e);
}

void EventBus::dispatch_frame() {
    dispatch(m_frame, "on_frame");
}

void EventBus::dispatch_draw_ui() {
    dispatch(m_draw_ui, "on_draw_ui");
}

void EventBus::dispatch_damage(const DamageEvent& e) {
    dispatch(m_damage, "on_damage", e);
}
} // namespace nierfw::core
