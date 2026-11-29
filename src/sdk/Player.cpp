// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include "core/Addresses.hpp"
#include "core/Memory.hpp"
#include "EntityList.hpp"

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
    return mem::safe_read<Vector4f>(m_behavior + OFFSET_POSITION);
}

std::optional<float> Player::facing() const {
    return mem::safe_read<float>(m_behavior + OFFSET_FACING);
}

const char* player_unavailable_reason() {
    return g_reason;
}
} // namespace nierfw::sdk
