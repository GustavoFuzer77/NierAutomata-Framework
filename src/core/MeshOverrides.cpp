#include <atomic>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "EventBus.hpp"
#include "GameThread.hpp"
#include "HookManager.hpp"
#include "sdk/Mesh.hpp"
#include "sdk/Objects.hpp"

#include "MeshOverrides.hpp"

namespace nierfw::core::mesh_override {
namespace {
struct Item {
    std::string name;
    uint32_t index{};
    bool visible{};
};

struct Entry {
    uintptr_t model{};
    std::vector<Item> items;
};

std::mutex g_mutex;
std::unordered_map<uint32_t, Entry> g_entries; // by entity handle

safetyhook::InlineHook* g_hook{};
std::atomic<uint64_t> g_applied{0};

std::optional<uintptr_t> model_of(uint32_t handle) {
    const auto m = sdk::behavior_as<sdk::Model>(handle);
    return m ? std::optional<uintptr_t>{m->address()} : std::nullopt;
}

void write_all(const Entry& e) {
    for (const auto& it : e.items) {
        sdk::mesh::set_visible(e.model, it.index, it.visible);
    }
}

// void PlayerMeshUpdate(Pl0000* this). Runs on worker threads; only the entry with this model is touched.
uintptr_t mesh_update_hook(uintptr_t self, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
    const auto result = g_hook->original<decltype(&mesh_update_hook)>()(self, a2, a3, a4);
    std::scoped_lock _{g_mutex};
    for (const auto& [handle, e] : g_entries) {
        if (e.model == self) {
            write_all(e);
            g_applied.fetch_add(1, std::memory_order_relaxed);
            break;
        }
    }
    return result;
}
} // namespace

bool set(uint32_t handle, std::string_view mesh, bool visible) {
    const auto model = model_of(handle);
    const auto index = model ? sdk::mesh::find(*model, mesh) : std::nullopt;
    if (!index) {
        return false;
    }
    std::scoped_lock _{g_mutex};
    auto& e = g_entries[handle];
    if (e.model != *model) { // new entry, or the entity's model changed since: indices are stale
        e.model = *model;
        e.items.clear();
    }
    bool found = false;
    for (auto& it : e.items) {
        if (it.name == mesh) {
            it.index = *index;
            it.visible = visible;
            found = true;
        }
    }
    if (!found) {
        e.items.push_back({std::string{mesh}, *index, visible});
    }
    sdk::mesh::set_visible(e.model, *index, visible); // immediate for non-player models; the hook keeps the player's
    return true;
}

void clear(uint32_t handle, std::string_view mesh) {
    std::scoped_lock _{g_mutex};
    const auto it = g_entries.find(handle);
    if (it == g_entries.end()) {
        return;
    }
    if (!mesh.empty()) {
        std::erase_if(it->second.items, [&](const Item& i) { return i.name == mesh; });
    }
    if (mesh.empty() || it->second.items.empty()) {
        g_entries.erase(it);
    }
}

void clear_all() {
    std::scoped_lock _{g_mutex};
    g_entries.clear();
}

int get(uint32_t handle, std::string_view mesh) {
    std::scoped_lock _{g_mutex};
    const auto it = g_entries.find(handle);
    if (it != g_entries.end()) {
        for (const auto& i : it->second.items) {
            if (i.name == mesh) {
                return i.visible ? 1 : 0;
            }
        }
    }
    return -1;
}

Stats stats() {
    std::scoped_lock _{g_mutex};
    return {g_hook != nullptr, static_cast<uint32_t>(g_entries.size()), g_applied.load(std::memory_order_relaxed)};
}

void tick() {
    if (!game_thread::is_game_thread()) {
        return;
    }
    std::scoped_lock _{g_mutex};
    for (auto it = g_entries.begin(); it != g_entries.end();) {
        auto& e = it->second;
        const auto model = model_of(it->first);
        if (!model) {
            it = g_entries.erase(it); // destroyed
            continue;
        }
        if (*model != e.model) { // model rebuilt: find the meshes again by name
            e.model = *model;
            std::erase_if(e.items, [&](Item& i) {
                const auto idx = sdk::mesh::find(e.model, i.name);
                i.index = idx.value_or(0);
                return !idx.has_value();
            });
        }
        write_all(e);
        ++it;
    }
}

void install_hooks() {
    EventBus::get().on_update([] { tick(); });
    const auto* anchor = addresses::player_mesh_update;
    if (anchor == nullptr || !anchor->ok()) {
        spdlog::warn("[Mesh] PlayerMeshUpdate anchor unavailable: mesh overrides on players are disabled");
        return;
    }
    g_hook = HookManager::get().create_inline("PlayerMeshUpdate", reinterpret_cast<void*>(*anchor->get()),
                                              reinterpret_cast<void*>(&mesh_update_hook));
}
} // namespace nierfw::core::mesh_override
