#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>

#include <Windows.h>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "HookManager.hpp"
#include "Memory.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"

#include "CameraHook.hpp"

namespace nierfw::core::camera {
namespace {
namespace off = sdk::offsets::cCameraGame;

safetyhook::InlineHook* g_hook{};

std::mutex g_exp_mutex{};
Experiment g_exp{};

std::atomic<uint64_t> g_calls{0};
std::atomic<uint32_t> g_tid{0};
std::atomic<uintptr_t> g_self{0};
std::atomic<double> g_rate{0.0};

bool read_vec(uintptr_t address, sdk::Vector3f& out) {
    const auto v = mem::safe_read<sdk::Vector3f>(address);
    if (!v || !std::isfinite(v->x) || !std::isfinite(v->y) || !std::isfinite(v->z)) {
        return false;
    }
    out = *v;
    return true;
}

void write_vec(uintptr_t address, const sdk::Vector3f& v) {
    mem::safe_copy(reinterpret_cast<void*>(address), &v, sizeof(v));
}

// Rewrites one (position, target) pair of the camera after the game computed it.
void apply_pair(uintptr_t self, uint32_t pos_off, uint32_t tgt_off, const Experiment& e) {
    sdk::Vector3f pos{}, tgt{};
    if (!read_vec(self + pos_off, pos) || !read_vec(self + tgt_off, tgt)) {
        return;
    }

    // Horizontal right vector of the camera (Y is up). Sign not reversed yet: the shoulder slider
    // accepts negative values.
    const float fx = tgt.x - pos.x, fz = tgt.z - pos.z;
    const float len = std::sqrt(fx * fx + fz * fz);
    float rx = 0.0f, rz = 0.0f;
    if (len > 1e-4f) {
        rx = -fz / len;
        rz = fx / len;
    }

    const sdk::Vector3f shift{rx * e.shoulder, e.height, rz * e.shoulder};

    sdk::Vector3f new_pos{
        tgt.x + (pos.x - tgt.x) * e.distance_scale + shift.x,
        tgt.y + (pos.y - tgt.y) * e.distance_scale + shift.y,
        tgt.z + (pos.z - tgt.z) * e.distance_scale + shift.z,
    };
    write_vec(self + pos_off, new_pos);

    if (e.shift_target) {
        write_vec(self + tgt_off, sdk::Vector3f{tgt.x + shift.x, tgt.y + shift.y, tgt.z + shift.z});
    }
}

// void cCameraGame::update(this). Only rcx is used by the function; the other argument registers
// are forwarded untouched anyway.
uintptr_t camera_update_hook(uintptr_t self, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
    const auto result = g_hook->original<decltype(&camera_update_hook)>()(self, a2, a3, a4);

    ++g_calls;
    g_tid = GetCurrentThreadId();
    g_self = self;

    Experiment e{};
    {
        std::scoped_lock _{g_exp_mutex};
        e = g_exp;
    }

    if (e.enabled && self != 0) {
        if (e.copies & COPY_MAIN) {
            apply_pair(self, off::position, off::target, e);
        }
        if (e.copies & COPY_1) {
            apply_pair(self, off::position_copy1, off::target_copy1, e);
        }
        if (e.copies & COPY_2) {
            apply_pair(self, off::position_copy2, off::target_copy2, e);
        }
    }

    return result;
}
} // namespace

void install_hook() {
    if (addresses::camera_update == nullptr || !addresses::camera_update->ok()) {
        spdlog::warn("[Camera] CameraUpdate anchor unavailable: camera experiment disabled");
        return;
    }

    g_hook = HookManager::get().create_inline("CameraUpdate", reinterpret_cast<void*>(*addresses::camera_update->get()),
        reinterpret_cast<void*>(&camera_update_hook));
}

Experiment experiment() {
    std::scoped_lock _{g_exp_mutex};
    return g_exp;
}

void set_experiment(const Experiment& e) {
    std::scoped_lock _{g_exp_mutex};
    g_exp = e;
}

void on_present() {
    using Clock = std::chrono::steady_clock;
    static auto window_start = Clock::now();
    static uint64_t window_calls = 0;

    const auto now = Clock::now();
    const double secs = std::chrono::duration<double>(now - window_start).count();
    if (secs < 1.0) {
        return;
    }

    const uint64_t calls = g_calls;
    g_rate = static_cast<double>(calls - window_calls) / secs;
    window_calls = calls;
    window_start = now;
}

Stats stats() {
    Stats s{};
    s.installed = g_hook != nullptr;
    s.calls = g_calls;
    s.rate = g_rate;
    s.tid = g_tid;
    s.self = g_self;
    s.self_is_global = s.self != 0 && addresses::camera_game != nullptr && addresses::camera_game->ok() &&
                       s.self == *addresses::camera_game->get();
    return s;
}
} // namespace nierfw::core::camera
