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
std::atomic<bool> g_block{false};
std::atomic<bool> g_block_move{false};
std::atomic<uint32_t> g_real{0};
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

    namespace off = sdk::offsets::Pl0000;
    const uint32_t virt = g_held.load(std::memory_order_relaxed) & BUTTON_ALL;
    const bool block = g_block.load(std::memory_order_relaxed);
    const bool block_move = g_block_move.load(std::memory_order_relaxed);
    // Only the controlled character's controller (the same function runs for other characters).
    const auto player = sdk::Player::get();
    if (!player || self != player->behavior() + off::controller) {
        return result;
    }
    const auto pl = player->behavior();
    g_real.store(mem::safe_read<uint32_t>(pl + off::held_flags).value_or(0) & BUTTON_ALL, std::memory_order_relaxed);

    if (block) {
        // Held + pressed bits and the press buffer (the words between them are left alone: unknown, they may carry
        // what AI movement such as setRunTarget feeds the controller).
        static constexpr uint8_t zeros[off::buffer_frames - off::press_buffer]{};
        mem::safe_write<uint32_t>(pl + off::held_flags, 0);
        mem::safe_write<uint32_t>(pl + off::pressed_flags, 0);
        mem::safe_copy(reinterpret_cast<void*>(pl + off::press_buffer), zeros, sizeof(zeros));
    }

    if (block_move) {
        mem::safe_write<uint64_t>(pl + off::speed, 0); // speed + the next float, as the game's input-ignore does
    }

    if (virt != 0) {
        const auto held = mem::safe_read<uint32_t>(pl + off::held_flags);
        const auto pressed = mem::safe_read<uint32_t>(pl + off::pressed_flags);
        const int32_t frames = mem::safe_read<int32_t>(pl + off::buffer_frames).value_or(20);
        if (held && pressed) {
            const uint32_t rising = virt & ~g_applied;
            mem::safe_write<uint32_t>(pl + off::held_flags, *held | virt);
            mem::safe_write<uint32_t>(pl + off::pressed_flags, *pressed | rising);
            for (uint32_t i = 0; i < 8; ++i) {
                if (rising & (1u << i)) {
                    mem::safe_write<int32_t>(pl + off::press_buffer + i * 4, frames > 0 ? frames : 20);
                }
            }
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

void set_block_buttons(bool on) {
    g_block.store(on);
}

bool block_buttons() {
    return g_block.load();
}

void set_block_movement(bool on) {
    g_block_move.store(on);
}

bool block_movement() {
    return g_block_move.load();
}

uint32_t real_buttons() {
    return g_real.load();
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
