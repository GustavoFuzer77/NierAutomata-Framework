#include <atomic>
#include <mutex>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "HookManager.hpp"
#include "Memory.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/Player.hpp"
#include "sdk/Pod.hpp"

#include "PodHooks.hpp"

namespace nierfw::core::pod {
namespace {
std::atomic<uint32_t> g_held{0};
uint32_t g_applied{0}; // virtual buttons applied last frame (controller hook only)

std::mutex g_pos_mutex;
bool g_pos_active{false};
sdk::Vector3f g_pos{};

safetyhook::InlineHook* g_controller_hook{};
safetyhook::InlineHook* g_pod_hook{};
std::atomic<uint64_t> g_pod_moves{0};
std::atomic<uint64_t> g_pod_overrides{0};

// void CharacterController::update(this). Only rcx is used; the rest is forwarded untouched.
uintptr_t controller_update_hook(uintptr_t self, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
    const auto result = g_controller_hook->original<decltype(&controller_update_hook)>()(self, a2, a3, a4);

    const uint32_t virt = g_held.load(std::memory_order_relaxed) & BUTTON_ALL;
    if (virt == 0 && g_applied == 0) {
        return result;
    }
    // Only the controlled character's controller (the same function runs for other characters).
    const auto player = sdk::Player::get();
    if (!player || self != player->behavior() + sdk::offsets::Pl0000::controller) {
        return result;
    }
    const auto pl = player->behavior();
    if (virt != 0) {
        const auto held = mem::safe_read<uint32_t>(pl + sdk::offsets::Pl0000::held_flags);
        const auto pressed = mem::safe_read<uint32_t>(pl + sdk::offsets::Pl0000::pressed_flags);
        if (held && pressed) {
            mem::safe_write<uint32_t>(pl + sdk::offsets::Pl0000::held_flags, *held | virt);
            mem::safe_write<uint32_t>(pl + sdk::offsets::Pl0000::pressed_flags, *pressed | (virt & ~g_applied));
        }
    }
    g_applied = virt;
    return result;
}

// void PodMove(BehaviorFunnel* pod).
uintptr_t pod_move_hook(uintptr_t self, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
    const auto result = g_pod_hook->original<decltype(&pod_move_hook)>()(self, a2, a3, a4);
    g_pod_moves.fetch_add(1, std::memory_order_relaxed);

    sdk::Vector3f pos{};
    {
        std::scoped_lock _{g_pos_mutex};
        if (!g_pos_active) {
            return result;
        }
        pos = g_pos;
    }
    const auto active = sdk::active_pod();
    if (!active || active->behavior != self) {
        return result;
    }
    const auto addr = self + sdk::offsets::cModel::position;
    if (mem::safe_write<float>(addr, pos.x) && mem::safe_write<float>(addr + 4, pos.y) && mem::safe_write<float>(addr + 8, pos.z)) {
        g_pod_overrides.fetch_add(1, std::memory_order_relaxed);
    }
    return result;
}

safetyhook::InlineHook* install(const char* name, core::Anchor* anchor, void* fn) {
    if (anchor == nullptr || !anchor->ok()) {
        spdlog::warn("[Pod] {} anchor unavailable: that feature is disabled", name);
        return nullptr;
    }
    return HookManager::get().create_inline(name, reinterpret_cast<void*>(*anchor->get()), fn);
}
} // namespace

void hold(uint32_t buttons, bool down) {
    buttons &= BUTTON_ALL;
    if (down) {
        g_held.fetch_or(buttons);
    } else {
        g_held.fetch_and(~buttons);
    }
}

void release_all() {
    g_held.store(0);
}

uint32_t held() {
    return g_held.load();
}

void set_position(float x, float y, float z) {
    std::scoped_lock _{g_pos_mutex};
    g_pos = {x, y, z};
    g_pos_active = true;
}

void clear_position() {
    std::scoped_lock _{g_pos_mutex};
    g_pos_active = false;
}

bool position_overridden() {
    std::scoped_lock _{g_pos_mutex};
    return g_pos_active;
}

Stats stats() {
    return Stats{g_controller_hook != nullptr, g_pod_hook != nullptr, g_pod_moves.load(), g_pod_overrides.load()};
}

void install_hooks() {
    g_controller_hook = install("ControllerUpdate", addresses::controller_update, reinterpret_cast<void*>(&controller_update_hook));
    g_pod_hook = install("PodMove", addresses::pod_move, reinterpret_cast<void*>(&pod_move_hook));
}
} // namespace nierfw::core::pod
