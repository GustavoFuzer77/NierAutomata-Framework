#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace nierfw::core::mesh_override {
// Per-mesh visibility chosen by scripts / plugins, by entity handle and mesh name ("Eyemask", "Armor_Head"...).
// The player's meshes are rebuilt from the outfit every frame by the game (addresses::player_mesh_update, on worker
// threads): an inline hook on it writes the overrides right after the game's own pass, so the outfit logic still runs
// and only the chosen meshes change. Other entities (NPCs, enemies) are written once per game tick from tick().
// Overrides of a destroyed entity are dropped. Cleared on "Reload scripts".

// Any thread. False if the entity is gone, has no meshes or has no mesh with that name.
bool set(uint32_t handle, std::string_view mesh, bool visible);
// Any thread. Removes one override (the game's own value comes back on the next mesh update / outfit change), or every
// override of the entity when mesh is empty. A non-player entity keeps the last written value until the game changes it.
void clear(uint32_t handle, std::string_view mesh = {});
void clear_all();
// Any thread. The override set for this mesh, if any: 1 visible, 0 hidden, -1 none.
int get(uint32_t handle, std::string_view mesh);

struct Stats {
    bool hook{};
    uint32_t entities{}; // entities with at least one override
    uint64_t applied{};  // player mesh updates the overrides were written after
};
Stats stats();

// Game thread, once per tick (registered by install_hooks): drops destroyed entities, re-resolves models and writes the
// overrides of non-player entities.
void tick();

// Installs the hook (anchor must be resolved) and the tick. Logs and leaves the player part disabled on failure.
void install_hooks();
} // namespace nierfw::core::mesh_override
