// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <algorithm>

#include "core/Addresses.hpp"
#include "core/Memory.hpp"
#include "EntityList.hpp"
#include "Offsets.hpp"

#include "Player.hpp"

namespace nierfw::sdk {
namespace {
thread_local const char* g_reason = "";

std::nullopt_t fail(const char* reason) {
    g_reason = reason;
    return std::nullopt;
}
} // namespace

std::optional<Player> Player::get() {
    if (addresses::entity_list == nullptr || !addresses::entity_list->ok()) {
        return fail("EntityList anchor not resolved");
    }
    if (addresses::current_player_handle == nullptr || !addresses::current_player_handle->ok()) {
        return fail("CurrentPlayerHandle anchor not resolved");
    }
    if (addresses::vtable_pl0000 == nullptr || !addresses::vtable_pl0000->ok()) {
        return fail("Pl0000 vtable anchor not resolved");
    }
    if (!EntityList::available()) {
        return fail("EntityList not allocated yet");
    }
    if (!EntityList::capacity()) {
        return fail("EntityList capacity unreadable/invalid (layout changed?)");
    }

    const auto handle = EntityList::current_player_handle();
    if (!handle) {
        return fail("no controlled entity (menu / loading?)");
    }

    const auto entity = EntityList::get_by_handle(*handle);
    if (!entity) {
        return fail("player handle not found in EntityList");
    }

    const auto behavior = entity->behavior();
    if (!behavior) {
        return fail("entity has no behavior");
    }

    // Only trust the transform offsets if the object really is a Pl0000.
    if (mem::safe_read<uintptr_t>(*behavior) != addresses::vtable_pl0000->get()) {
        return fail("controlled entity is not a Pl0000");
    }

    g_reason = "";
    return Player{*entity, *behavior};
}

std::optional<Vector4f> Player::position() const {
    return pl().position();
}

std::optional<float> Player::facing() const {
    return pl().facing();
}

const char* player_unavailable_reason() {
    return g_reason;
}

std::optional<int32_t> Player::hp() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::BehaviorAppBase::health);
}

std::optional<int32_t> Player::hp_max() const {
    // Same sum as Pl0000 getHpMax (+0x433A00).
    const auto base = mem::safe_read<int32_t>(m_behavior + offsets::BehaviorAppBase::health_max);
    const auto bonus = mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::health_max_bonus);
    if (!base || !bonus) {
        return std::nullopt;
    }
    return *base + *bonus;
}

std::optional<int32_t> Player::level() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::level);
}

std::optional<int32_t> Player::max_level() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::max_level);
}

std::optional<int32_t> Player::weapon_set() const {
    const auto v = mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::weapon_set);
    return v && (*v == 0 || *v == 1) ? v : std::nullopt;
}

std::optional<int32_t> Player::pod() const {
    const auto v = mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::pod_index);
    return v && *v >= 0 && *v <= 2 ? v : std::nullopt;
}

std::optional<uint32_t> Player::model_id() const {
    return mem::safe_read<uint32_t>(m_behavior + offsets::cObj::model_index);
}

Character Player::character() const {
    const auto id = model_id();
    if (!id || (*id >> 16) != 1) {
        return Character::Unknown;
    }
    switch ((*id >> 8) & 0xFF) {
    case 0x01:
        return Character::A2; // validated live (0x10100)
    // TODO(reversing): 0x100xx = 2B and 0x102xx = 9S follow the pattern but are not validated live yet.
    case 0x00:
        return Character::TwoB;
    case 0x02:
        return Character::NineS;
    default:
        return Character::Unknown;
    }
}

bool Player::set_hp(int32_t hp) const {
    const auto max = hp_max();
    if (!max || *max <= 0) {
        return false;
    }
    hp = std::clamp(hp, 0, *max);
    return mem::safe_write<int32_t>(m_behavior + offsets::BehaviorAppBase::health, hp);
}

const char* to_string(Character c) {
    switch (c) {
    case Character::TwoB:
        return "2B";
    case Character::NineS:
        return "9S";
    case Character::A2:
        return "A2";
    default:
        return "unknown";
    }
}

namespace {
std::optional<uintptr_t> global(core::Anchor* anchor) {
    return anchor != nullptr && anchor->ok() ? anchor->get() : std::nullopt;
}
} // namespace

std::optional<int32_t> money() {
    const auto a = global(addresses::player_money);
    return a ? mem::safe_read<int32_t>(*a) : std::nullopt;
}

std::optional<int32_t> experience() {
    const auto a = global(addresses::player_exp);
    return a ? mem::safe_read<int32_t>(*a) : std::nullopt;
}

std::optional<EquippedWeapons> equipped_weapons() {
    const auto a = global(addresses::player_weapons);
    return a ? mem::safe_read<EquippedWeapons>(*a) : std::nullopt;
}

std::optional<PodPrograms> pod_programs() {
    const auto a = global(addresses::player_pod_programs);
    return a ? mem::safe_read<PodPrograms>(*a) : std::nullopt;
}

bool set_money(int32_t value) {
    const auto a = global(addresses::player_money);
    return a && mem::safe_write<int32_t>(*a, std::max(value, 0));
}
} // namespace nierfw::sdk
