#include <atomic>
#include <chrono>
#include <mutex>
#include <vector>

#include <Windows.h>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "Config.hpp"
#include "EventBus.hpp"
#include "HookManager.hpp"
#include "Memory.hpp"
#include "sdk/Entity.hpp"
#include "sdk/Spawn.hpp"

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
safetyhook::InlineHook* g_index_hook{};
safetyhook::InlineHook* g_data_hook{};
safetyhook::InlineHook* g_size_hook{};

std::mutex g_tasks_mutex{};
std::vector<std::function<void()>> g_tasks{};
constexpr size_t MAX_PENDING_TASKS = 4096;

// One game tick: queued tasks first, then on_update subscribers. Runs on the game thread.
void game_tick() {
    std::vector<std::function<void()>> tasks{};
    {
        std::scoped_lock _{g_tasks_mutex};
        tasks.swap(g_tasks);
    }
    for (auto& t : tasks) {
        try {
            t();
        } catch (const std::exception& e) {
            spdlog::error("[GameThread] queued task threw: {}", e.what());
        } catch (...) {
            spdlog::error("[GameThread] queued task threw an unknown exception");
        }
    }

    EventBus::get().dispatch_update();
}

void on_game_update(safetyhook::Context&) {
    const auto tid = GetCurrentThreadId();
    const auto prev = g_update_tid.exchange(tid);
    if (prev != 0 && prev != tid) {
        g_update_tid_stable = false;
    }
    ++g_updates;

    if (g_source.load(std::memory_order_relaxed) == TickSource::GameUpdate) {
        game_tick();
    }
}

// int ResourceIndex(ResourceSet*, const char* name), -1 = missing: model swap file aliases on a miss (sdk::spawn).
// Any thread.
int32_t resource_index_hook(uintptr_t set, const char* name) {
    const auto find = g_index_hook->original<decltype(&resource_index_hook)>();
    const auto r = find(set, name);
    if (r != -1 || !sdk::spawn::has_file_aliases()) {
        sdk::spawn::trace_lookup(set, name, r, r);
        return r;
    }
    const auto out = sdk::spawn::find_with_aliases(name, find, set);
    sdk::spawn::trace_lookup(set, name, r, out);
    return out;
}

// void* ResourceData(ResourceSet*, const char*) / uint32 ResourceSize(...): a file the visual lacks entirely comes from
// the behavior's own models (sdk::spawn::find_in_behavior_models). Any thread.
uint64_t resource_data_hook(uintptr_t set, const char* name) {
    const auto get = g_data_hook->original<decltype(&resource_data_hook)>();
    const auto r = get(set, name);
    return r != 0 || !sdk::spawn::has_file_aliases() ? r : sdk::spawn::find_in_behavior_models(name, get);
}

uint64_t resource_size_hook(uintptr_t set, const char* name) {
    const auto get = g_size_hook->original<decltype(&resource_size_hook)>();
    const auto r = static_cast<uint32_t>(get(set, name));
    return r != 0 || !sdk::spawn::has_file_aliases() ? r : static_cast<uint32_t>(sdk::spawn::find_in_behavior_models(name, get));
}

// Entity* spawn(void* this, const EntitySpawnParams* params) -- FROM AutomataMP (signature)
uintptr_t entity_spawn_hook(uintptr_t self, uintptr_t params) {
    const auto pending = sdk::spawn::before_spawn(params); // visual model overrides (model swap) + spawn log
    const auto entity = g_spawn_hook->original<decltype(&entity_spawn_hook)>()(self, params);
    sdk::spawn::after_spawn(pending, entity);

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

    if (addresses::entity_terminate != nullptr && addresses::entity_terminate->ok()) {
        // FROM AutomataMP: rcx = Entity* being terminated.
        hooks.create_mid("EntityTerminate", reinterpret_cast<void*>(*addresses::entity_terminate->get()), [](safetyhook::Context& ctx) {
            const auto entity = static_cast<uintptr_t>(ctx.rcx);
            const auto handle = sdk::Entity{entity}.handle().value_or(0);
            EventBus::get().dispatch_entity_destroy(handle, entity);
            sdk::spawn::on_entity_destroyed(handle);
        });
    } else {
        spdlog::warn("[GameThread] EntityTerminate anchor unavailable: on_entity_destroy disabled");
    }

    if (addresses::resource_index != nullptr && addresses::resource_index->ok()) {
        g_index_hook = hooks.create_inline("ResourceIndex", reinterpret_cast<void*>(*addresses::resource_index->get()),
            reinterpret_cast<void*>(&resource_index_hook));
    } else {
        spdlog::warn("[GameThread] ResourceIndex anchor unavailable: model swap file aliases disabled");
    }
    if (addresses::resource_data != nullptr && addresses::resource_data->ok() && addresses::resource_size != nullptr &&
        addresses::resource_size->ok()) {
        g_data_hook = hooks.create_inline("ResourceData", reinterpret_cast<void*>(*addresses::resource_data->get()),
            reinterpret_cast<void*>(&resource_data_hook));
        g_size_hook = hooks.create_inline("ResourceSize", reinterpret_cast<void*>(*addresses::resource_size->get()),
            reinterpret_cast<void*>(&resource_size_hook));
    } else {
        spdlog::warn("[GameThread] ResourceData/ResourceSize anchors unavailable: model swap can't borrow the behavior's files");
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
        game_tick();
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

void run_on_game_thread(std::function<void()> fn) {
    std::scoped_lock _{g_tasks_mutex};
    if (g_tasks.size() >= MAX_PENDING_TASKS) {
        return; // no tick source: don't grow forever
    }
    g_tasks.push_back(std::move(fn));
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
