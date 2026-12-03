// Field registry. Offsets come from sdk/Offsets.hpp (ported from AutomataMP, MIT, (c) 2022 praydog).

#include <format>

#include "core/Memory.hpp"
#include "EntityList.hpp"
#include "Math.hpp"
#include "Offsets.hpp"
#include "ScriptFunctions.hpp"

#include "Fields.hpp"

namespace nierfw::sdk::fields {
namespace {
constexpr const char* AMP = "FROM AutomataMP (não validado na build atual)";

// cObj::entity must point back to the entity that owns this behavior.
std::optional<bool> check_entity_backpointer(uintptr_t entity, uintptr_t object) {
    const auto p = mem::safe_read<uintptr_t>(object + offsets::cObj::entity);
    if (!p) {
        return std::nullopt;
    }
    return *p == entity;
}

// A buddy handle is either 0 or resolves through the EntityList.
std::optional<bool> check_handle(uintptr_t, uintptr_t object) {
    const auto h = mem::safe_read<uint32_t>(object + offsets::Pl0000::buddy_handle);
    if (!h) {
        return std::nullopt;
    }
    if (*h == 0) {
        return std::nullopt; // no buddy: can't tell
    }
    return EntityList::get_by_handle(*h).has_value();
}

// health must equal what the game's own getHp script function returned (last game-thread sample).
std::optional<bool> check_health(uintptr_t entity, uintptr_t object) {
    const auto handle = Entity{entity}.handle();
    const auto sample = handle ? script::last_hp(*handle) : std::nullopt;
    const auto field = mem::safe_read<uint32_t>(object + offsets::BehaviorAppBase::health);
    if (!sample || !field) {
        return std::nullopt;
    }
    return static_cast<int64_t>(*field) == sample->hp;
}

const std::vector<Def> g_fields = {
    {"cModel", "position", offsets::cModel::position, Type::Vec4, Status::Validated,
        "FROM AutomataMP; validated in-game on build 0x6AC89519 (2026-11-29): read tracks movement and writes move the player (fly.lua)"},
    {"cModel", "facing", offsets::cModel::facing, Type::F32, Status::Unverified, AMP},
    {"cModel", "tick_count", offsets::cModel::tick_count, Type::F32, Status::Unverified, AMP},

    {"cObj", "obj_flags", offsets::cObj::obj_flags, Type::U32, Status::Unverified, AMP},
    {"cObj", "model_index", offsets::cObj::model_index, Type::U32, Status::Unverified, AMP},
    {"cObj", "entity", offsets::cObj::entity, Type::Ptr, Status::Unverified, "FROM AutomataMP; self-check: must equal the owning Entity",
        &check_entity_backpointer},

    {"BehaviorAppBase", "health", offsets::BehaviorAppBase::health, Type::U32, Status::Unverified,
        "FROM AutomataMP; self-check: equals getHp() called on the game thread", &check_health},
    {"BehaviorAppBase", "anim_spd_rate", offsets::BehaviorAppBase::anim_spd_rate, Type::F32, Status::Unverified, AMP},

    {"Pl0000", "held_flags", offsets::Pl0000::held_flags, Type::U32, Status::Unverified, AMP},
    {"Pl0000", "speed", offsets::Pl0000::speed, Type::F32, Status::Unverified, AMP},
    {"Pl0000", "controller_facing", offsets::Pl0000::controller_facing, Type::F32, Status::Unverified, AMP},
    {"Pl0000", "weapon_index", offsets::Pl0000::weapon_index, Type::U32, Status::Unverified, AMP},
    {"Pl0000", "pod_index", offsets::Pl0000::pod_index, Type::U32, Status::Unverified, AMP},
    {"Pl0000", "buddy_handle", offsets::Pl0000::buddy_handle, Type::Handle, Status::Unverified,
        "FROM AutomataMP; self-check: 0 or a live EntityList handle", &check_handle},
    {"Pl0000", "control_type", offsets::Pl0000::control_type, Type::U32, Status::Validated, "0 player, 1 buddy AI, 4 NPC (setPlayerFromNPC / setBuddyFromNpc / setNpcFromBuddy)"},
    {"Pl0000", "shorts_torn", offsets::Pl0000::shorts_torn, Type::Bool, Status::Unverified, AMP},
    {"Pl0000", "wearing_mask", offsets::Pl0000::wearing_mask, Type::Bool, Status::Unverified, AMP},
    {"Pl0000", "flashlight", offsets::Pl0000::flashlight, Type::Bool, Status::Unverified, AMP},
};
} // namespace

const std::vector<Def>& all() {
    return g_fields;
}

std::vector<const Def*> for_class(const std::string& owner) {
    std::vector<const Def*> out{};
    for (const auto& f : g_fields) {
        if (owner == f.owner) {
            out.push_back(&f);
        }
    }
    return out;
}

std::optional<std::string> read_formatted(const Def& def, uintptr_t object) {
    const auto at = object + def.offset;

    switch (def.type) {
    case Type::U32:
        if (const auto v = mem::safe_read<uint32_t>(at); v) {
            return std::format("{} (0x{:X})", *v, *v);
        }
        break;
    case Type::I32:
        if (const auto v = mem::safe_read<int32_t>(at); v) {
            return std::format("{}", *v);
        }
        break;
    case Type::F32:
        if (const auto v = mem::safe_read<float>(at); v) {
            return std::format("{:.4f}", *v);
        }
        break;
    case Type::Bool:
        if (const auto v = mem::safe_read<uint8_t>(at); v) {
            return *v == 0 ? std::string{"false"} : (*v == 1 ? std::string{"true"} : std::format("? ({})", *v));
        }
        break;
    case Type::Vec4:
        if (const auto v = mem::safe_read<Vector4f>(at); v) {
            return std::format("{:.3f}, {:.3f}, {:.3f}, {:.3f}", v->x, v->y, v->z, v->w);
        }
        break;
    case Type::Ptr:
        if (const auto v = mem::safe_read<uintptr_t>(at); v) {
            return std::format("{:X}", *v);
        }
        break;
    case Type::Handle:
        if (const auto v = mem::safe_read<uint32_t>(at); v) {
            return std::format("{:08X}", *v);
        }
        break;
    }

    return std::nullopt;
}

const char* to_string(Type type) {
    switch (type) {
    case Type::U32:
        return "u32";
    case Type::I32:
        return "i32";
    case Type::F32:
        return "f32";
    case Type::Bool:
        return "bool";
    case Type::Vec4:
        return "vec4";
    case Type::Ptr:
        return "ptr";
    case Type::Handle:
        return "handle";
    }
    return "?";
}
} // namespace nierfw::sdk::fields
