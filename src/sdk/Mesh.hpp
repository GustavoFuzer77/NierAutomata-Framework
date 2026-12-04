// Meshes of a cModel (every character, enemy, NPC...): names and visibility.
//
// NierFramework reversing (build 0x6AC89519, 2026-12-04): the game finds a mesh by name with +0x1911A0 and shows / hides
// it through the per-mesh state array (offsets::cModel::mesh_*). The player's meshes are rewritten every frame by the
// Pl0000 mesh update (PlayerMeshUpdate anchor, +0x51BA40) from the outfit (Pl0000::costume): a plain write is undone at
// once (live, A2's Hair). Lasting per-mesh choices go through core::mesh_override (hook right after that update).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nierfw::sdk::mesh {
struct Mesh {
    std::string name; // the game's mesh name, e.g. "Body", "DLC_Cloth", "facial_normal"
    bool visible{};
};

// Every mesh of the model, in the game's order. Any thread.
std::vector<Mesh> list(uintptr_t model);
// Index of the mesh named `name` (same lookup as the game's +0x1911A0), or nullopt.
std::optional<uint32_t> find(uintptr_t model, std::string_view name);
// Writes one mesh's visibility flag (bounds-checked). Any thread. On a player the game rewrites it every frame: use
// core::mesh_override, which reapplies it right after the game's mesh update.
bool set_visible(uintptr_t model, uint32_t index, bool visible);
} // namespace nierfw::sdk::mesh
