// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <array>
#include <cmath>

#include <spdlog/spdlog.h>

#include "core/Addresses.hpp"
#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "Entity.hpp"
#include "EntityList.hpp"
#include "Offsets.hpp"
#include "SehCall.hpp"

#include "Spawn.hpp"

namespace nierfw::sdk::spawn {
namespace {
// FROM AutomataMP (não validado na build atual): EntitySpawnParams::PositionalData.
struct alignas(16) Placement {
    Vector4f forward{1.0f, 0.0f, 0.0f, 0.0f};
    Vector4f up{0.0f, 1.0f, 0.0f, 0.0f};
    Vector4f right{0.0f, 0.0f, 1.0f, 0.0f};
    Vector4f w{0.0f, 0.0f, 0.0f, 1.0f};
    Vector4f position{0.0f, 0.0f, 0.0f, 1.0f};
    Vector4f unknown{0.0f, 0.0f, 0.0f, 0.0f}; // AutomataMP copies the player's cModel+0x90 here
    Vector4f unknown2{1.0f, 1.0f, 1.0f, 0.0f};
    std::array<uint32_t, 8> tail{0, 0, 0, 0, 0, 0, 1, 0};
};
static_assert(sizeof(Placement) == 0x90);

// FROM AutomataMP (não validado na build atual): EntitySpawnParams.
struct Params {
    const char* name{};
    uint32_t model{};
    uint32_t model2{};
    Placement* placement{};
    uint64_t unk1{0};
    uint32_t unk2{1};
    uint32_t pad{0};
    uint64_t unk3{0};
    Vector4f unk4{};
    Vector4f unk5{};
    uint64_t unk6{0};
};
} // namespace

std::optional<uint32_t> spawn(const std::string& name, uint32_t model, uint32_t model2, const Vector3f& pos) {
    const auto fn = addresses::entity_spawn;
    const auto self = addresses::entity_spawn_this;
    if (!core::game_thread::is_game_thread() || fn == nullptr || !fn->ok() || self == nullptr || !self->ok() ||
        !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z) || name.empty() || name.size() > 31) {
        return std::nullopt;
    }
    Placement placement{};
    placement.position = Vector4f{pos.x, pos.y, pos.z, 1.0f};
    if (const auto player = EntityList::current_player_handle()) {
        if (const auto e = EntityList::get_by_handle(*player)) {
            const auto behavior = mem::safe_read<uintptr_t>(e->address() + Entity::OFFSET_BEHAVIOR);
            if (behavior && *behavior != 0) {
                placement.unknown = mem::safe_read<Vector4f>(*behavior + 0x90).value_or(Vector4f{});
            }
        }
    }
    Params params{};
    params.name = name.c_str();
    params.model = model;
    params.model2 = model2;
    params.placement = &placement;

    const uint64_t args[4]{reinterpret_cast<uint64_t>(&params), 0, 0, 0};
    uint64_t out{};
    if (!seh::call_generic(*fn->get(), *self->get(), args, 0, false, &out) || out == 0) {
        spdlog::warn("[Spawn] '{}' model {:#x}/{:#x}: the game returned no entity", name, model, model2);
        return std::nullopt;
    }
    const auto handle = mem::safe_read<uint32_t>(out + Entity::OFFSET_HANDLE);
    spdlog::info("[Spawn] '{}' model {:#x}/{:#x} -> entity {:#x} handle {:#x}", name, model, model2, out, handle.value_or(0));
    return handle;
}
} // namespace nierfw::sdk::spawn
