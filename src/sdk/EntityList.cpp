// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include "core/Addresses.hpp"
#include "core/Memory.hpp"

#include "EntityList.hpp"

namespace nierfw::sdk {
namespace {
// Upper bound for iteration, independent of what memory says (the game allocates 0x4000 entries).
constexpr uint32_t MAX_CAPACITY = 0x10000; // index is 16 bits wide
} // namespace

std::optional<uintptr_t> EntityList::entries() {
    const auto global = addresses::entity_list != nullptr ? addresses::entity_list->get() : std::nullopt;
    if (!global) {
        return std::nullopt;
    }

    const auto table = mem::safe_read<uintptr_t>(*global);
    return table && *table != 0 ? table : std::nullopt;
}

bool EntityList::available() {
    return entries().has_value();
}

std::optional<uint32_t> EntityList::capacity() {
    const auto global = addresses::entity_list != nullptr ? addresses::entity_list->get() : std::nullopt;
    if (!global) {
        return std::nullopt;
    }

    const auto cap = mem::safe_read<uint32_t>(*global - 0x10);
    if (!cap || *cap == 0 || *cap > MAX_CAPACITY) {
        return std::nullopt;
    }
    return cap;
}

std::optional<uint32_t> EntityList::count() {
    const auto global = addresses::entity_list != nullptr ? addresses::entity_list->get() : std::nullopt;
    if (!global) {
        return std::nullopt;
    }
    return mem::safe_read<uint32_t>(*global - 0xC);
}

std::optional<Entity> EntityList::get_by_handle(uint32_t handle) {
    const auto table = entries();
    const auto cap = capacity();
    if (!table || !cap || handle == 0) {
        return std::nullopt;
    }

    const uint64_t index = static_cast<uint16_t>(handle >> 8);
    if (index >= *cap) {
        return std::nullopt;
    }

    const auto entry = mem::safe_read<Entry>(*table + index * sizeof(Entry));
    if (!entry || entry->entity == 0 || ((entry->handle ^ handle) & 0xFFFFFF00) != 0) {
        return std::nullopt;
    }

    return Entity{entry->entity};
}

void EntityList::for_each(const std::function<bool(const Entry&)>& fn) {
    const auto table = entries();
    const auto cap = capacity();
    if (!table || !cap) {
        return;
    }

    for (uint64_t i = 0; i < *cap; ++i) {
        const auto entry = mem::safe_read<Entry>(*table + i * sizeof(Entry));
        if (!entry) {
            return; // table became unreadable
        }
        if (entry->entity != 0 && !fn(*entry)) {
            return;
        }
    }
}

std::optional<uint32_t> EntityList::current_player_handle() {
    const auto addr = addresses::current_player_handle != nullptr ? addresses::current_player_handle->get() : std::nullopt;
    if (!addr) {
        return std::nullopt;
    }

    const auto handle = mem::safe_read<uint32_t>(*addr);
    return handle && *handle != 0 ? handle : std::nullopt;
}
} // namespace nierfw::sdk
