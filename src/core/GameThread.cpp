#include <atomic>
#include <chrono>
#include <mutex>

#include <Windows.h>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "Config.hpp"
#include "EventBus.hpp"
#include "HookManager.hpp"
#include "Memory.hpp"
#include "sdk/Entity.hpp"

#include "GameThread.hpp"

namespace nierfw::core::game_thread {
namespace {
using Clock = std::chrono::steady_clock;

constexpr double MIN_UPDATE_RATE = 10.0; // ticks/s for GameUpdate to qualify as the game tick
constexpr auto WINDOW = std::chrono::seconds{1};

std::atomic<uint64_t> g_updates{0}, g_presents{0}, g_spawns{0};
std::atomic<uint32_t> g_update_tid{0}, g_spawn_tid{0}, g_present_tid{0};
std::atomic_bool g_update_tid_stable{true};
std::atomic<TickSource> g_source{TickSource::None};
std::atomic<uint32_t> g_game_tid{0};

std::mutex g_stats_mutex{};
double g_update_rate{}, g_present_rate{};

safetyhook::InlineHook* g_spawn_hook{};

void on_game_update(safetyhook::Context&) {
    const auto tid = GetCurrentThreadId();
    const auto prev = g_update_tid.exchange(tid);
    if (prev != 0 && prev != tid) {
        g_update_tid_stable = false;
    }
    ++g_updates;

    if (g_source.load(std::memory_order_relaxed) == TickSource::GameUpdate) {
        EventBus::get().dispatch_update();
    }
}

// Entity* spawn(void* this, const EntitySpawnParams* params) -- FROM AutomataMP (signature)
uintptr_t entity_spawn_hook(uintptr_t self, uintptr_t params) {
    const auto entity = g_spawn_hook->original<decltype(&entity_spawn_hook)>()(self, params);

    g_spawn_tid = GetCurrentThreadId();
    ++g_spawns;

    if (entity != 0) {
        const auto handle = sdk::Entity{entity}.handle().value_or(0);
        EventBus::get().dispatch_entity_spawn(handle, entity);
    }

    return entity;
}

void decide_source() {
    const auto update_rate = [] {
        std::scoped_lock _{g_stats_mutex};
        return g_update_rate;
    }();

    TickSource source = TickSource::None;
    uint32_t game_tid = 0;

    if (update_rate >= MIN_UPDATE_RATE && g_update_tid_stable) {
        source = TickSource::GameUpdate;
        game_tid = g_update_tid;
    } else if (g_spawn_tid != 0 && g_spawn_tid == g_present_tid) {
        source = TickSource::Present;
        game_tid = g_present_tid;
    } else if (config::get().force_present_tick) {
        source = TickSource::Present; // smoke tests only (no game logic exists in the test process)
        game_tid = g_present_tid;
    }

    const auto old = g_source.exchange(source);
    g_game_tid = game_tid;

    if (old != source) {
        spdlog::info("[GameThread] tick source: {} -> {} (game tid {}; GameUpdate {:.1f}/s on tid {}{}, Present tid {}, spawn tid {})",
            to_string(old), to_string(source), game_tid, update_rate, g_update_tid.load(), g_update_tid_stable ? "" : " (varies)",
            g_present_tid.load(), g_spawn_tid.load());
    }
}
} // namespace

const char* to_string(TickSource s) {
    switch (s) {
    case TickSource::GameUpdate:
        return "GameUpdate";
    case TickSource::Present:
        return "Present";
    default:
        return "None";
    }
}

void install_hooks() {
    auto& hooks = HookManager::get();

    if (addresses::game_update != nullptr && addresses::game_update->ok()) {
        hooks.create_mid("GameUpdate", reinterpret_cast<void*>(*addresses::game_update->get()), &on_game_update);
    } else {
        spdlog::warn("[GameThread] GameUpdate anchor unavailable: on_update will rely on the Present fallback");
    }

    if (addresses::entity_spawn != nullptr && addresses::entity_spawn->ok()) {
        g_spawn_hook = hooks.create_inline("EntitySpawn", reinterpret_cast<void*>(*addresses::entity_spawn->get()),
            reinterpret_cast<void*>(&entity_spawn_hook));
    } else {
        spdlog::warn("[GameThread] EntitySpawn anchor unavailable: on_entity_spawn disabled");
    }
}

void on_present() {
    static auto window_start = Clock::now();
    static uint64_t window_updates = 0, window_presents = 0;

    g_present_tid = GetCurrentThreadId();
    ++g_presents;

    if (g_source.load(std::memory_order_relaxed) == TickSource::Present) {
        EventBus::get().dispatch_update();
    }

    const auto now = Clock::now();
    if (now - window_start < WINDOW) {
        return;
    }

    const double secs = std::chrono::duration<double>(now - window_start).count();
    {
        std::scoped_lock _{g_stats_mutex};
        g_update_rate = static_cast<double>(g_updates - window_updates) / secs;
        g_present_rate = static_cast<double>(g_presents - window_presents) / secs;
    }
    window_updates = g_updates;
    window_presents = g_presents;
    window_start = now;

    decide_source();
}

bool is_game_thread() {
    const auto tid = g_game_tid.load(std::memory_order_relaxed);
    return tid != 0 && tid == GetCurrentThreadId();
}

Stats stats() {
    Stats s{};
    s.updates = g_updates;
    s.presents = g_presents;
    s.spawns = g_spawns;
    {
        std::scoped_lock _{g_stats_mutex};
        s.update_rate = g_update_rate;
        s.present_rate = g_present_rate;
    }
    s.update_tid = g_update_tid;
    s.present_tid = g_present_tid;
    s.spawn_tid = g_spawn_tid;
    s.update_tid_stable = g_update_tid_stable;
    s.source = g_source;
    s.game_tid = g_game_tid;
    return s;
}
} // namespace nierfw::core::game_thread
