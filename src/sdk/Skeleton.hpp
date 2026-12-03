// Bones of a cModel (every character, enemy, NPC...).
//
// NierFramework reversing (build 0x6AC89519, 2026-12-03). The game looks a bone up by id with the same inlined code in
// many places (e.g. +0x13BC1A, +0x166CF7, +0x1E2970, +0x21AEA2):
//   map = [model+0x558] (u16 table)
//   l1 = map[(id >> 8) & 0xF];        0xFFFF = no bone
//   l2 = map[l1 + ((id >> 4) & 0xF)]; 0xFFFF = no bone
//   i  = map[l2 + (id & 0xF)];        0xFFF  = no bone
//   bone = [model+0x560] + i * 0xB0  (only if i < [model+0x568]); no bone -> the game falls back to model+0x10
// Skeleton update: +0x41CB40 calls +0x193290(model+0x550, model+0x10, model+0xC0), which turns each bone's local Euler
// rotation (+0x80) into a quaternion (+0x50, via +0x264C70) and rebuilds its world matrix (+0x00). Live (A2): 144 bones,
// world matrices in world space (the hips sit ~1 m above cModel::position), ids 0x000..0xFFF in sparse groups.
// The exe has no bone names: ids are what the game uses. Live dump (A2, 2026-12-03, standing): 0x000 hips, 0x001..0x004
// waist/spine, 0x005 neck, 0xB00 head, 0xB01/0xB02 eyes, 0x006..0x009 and 0x00A..0x00D arms (shoulder..hand), fingers
// 0x100.. / 0x200.., 0x00E pelvis, 0x00F..0x012 and 0x013..0x016 legs (thigh..toes), 0xC00.. hair, 0xCA0../0xCD0..
// cloth, 0xA00.. limb helpers, 0xFFE model origin, 0xFFF body root. Left/right not confirmed. Table in docs/lua-api.html.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "Math.hpp"

namespace nierfw::sdk::skeleton {
inline constexpr uint16_t MAP_NONE = 0xFFFF;    // empty level-1 / level-2 entry
inline constexpr uint16_t INDEX_NONE = 0x0FFF;  // empty level-3 entry
inline constexpr uint32_t MAX_ID = 0x0FFF;      // ids are 3 nibbles

// Bone index for `id`, or nullopt. `read(i)` returns map entry i (nullopt = unreadable). Same steps as the game.
template <typename Read> std::optional<uint32_t> lookup(Read&& read, uint32_t id, uint32_t count) {
    if (id > MAX_ID) {
        return std::nullopt;
    }
    const auto l1 = read((id >> 8) & 0xF);
    if (!l1 || *l1 == MAP_NONE) {
        return std::nullopt;
    }
    const auto l2 = read(*l1 + ((id >> 4) & 0xF));
    if (!l2 || *l2 == MAP_NONE) {
        return std::nullopt;
    }
    const auto index = read(*l2 + (id & 0xF));
    if (!index || *index == INDEX_NONE || *index >= count) {
        return std::nullopt;
    }
    return *index;
}

// Every (id, index) pair in the map, sorted by id. Walks only the non-empty branches.
struct IdIndex {
    uint32_t id;
    uint32_t index;
};
template <typename Read> std::vector<IdIndex> walk(Read&& read, uint32_t count) {
    std::vector<IdIndex> out{};
    for (uint32_t a = 0; a < 16; ++a) {
        const auto l1 = read(a);
        if (!l1 || *l1 == MAP_NONE) {
            continue;
        }
        for (uint32_t b = 0; b < 16; ++b) {
            const auto l2 = read(*l1 + b);
            if (!l2 || *l2 == MAP_NONE) {
                continue;
            }
            for (uint32_t c = 0; c < 16; ++c) {
                const auto index = read(*l2 + c);
                if (index && *index != INDEX_NONE && *index < count) {
                    out.push_back({(a << 8) | (b << 4) | c, *index});
                }
            }
        }
    }
    return out;
}

struct Bone {
    uint32_t id{};
    uint32_t index{};
    std::optional<uint32_t> parent_id{}; // nullopt = attached to the model root
    std::array<Vector4f, 4> world{};     // rows: x axis, y axis, z axis, position (world space)
    Vector4f local_position{};           // relative to the parent
    Vector4f rotation{};                 // local rotation, Euler angles in radians (what the animation writes)
    Vector4f scale{};
};

// All functions take a cModel-derived object (sdk::Model::address()) and only read memory (any thread). A bone read
// while the game updates the skeleton can mix two frames; values are still finite floats.
std::optional<uint32_t> bone_count(uintptr_t model);
std::vector<uint32_t> bone_ids(uintptr_t model);
std::optional<uintptr_t> bone_address(uintptr_t model, uint32_t id);
std::optional<Vector3f> bone_position(uintptr_t model, uint32_t id);
std::optional<Bone> get_bone(uintptr_t model, uint32_t id);
} // namespace nierfw::sdk::skeleton
