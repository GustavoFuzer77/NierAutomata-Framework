// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <array>

#include "core/Memory.hpp"

#include "Entity.hpp"

namespace nierfw::sdk {
std::optional<std::string> Entity::name() const {
    const auto raw = mem::safe_read<std::array<char, NAME_SIZE>>(m_address + OFFSET_NAME);
    if (!raw) {
        return std::nullopt;
    }

    std::string out{};
    for (const auto c : *raw) {
        if (c == '\0') {
            return out;
        }
        if (c < 0x20 || c > 0x7E) {
            return std::nullopt; // not a name: wrong offset or not an entity
        }
        out.push_back(c);
    }

    return std::nullopt; // not terminated within the buffer
}

std::optional<uint32_t> Entity::handle() const {
    return mem::safe_read<uint32_t>(m_address + OFFSET_HANDLE);
}

std::optional<uintptr_t> Entity::behavior() const {
    const auto b = mem::safe_read<uintptr_t>(m_address + OFFSET_BEHAVIOR);
    return b && *b != 0 ? b : std::nullopt;
}

std::optional<uintptr_t> Entity::behavior_vtable() const {
    const auto b = behavior();
    return b ? mem::safe_read<uintptr_t>(*b) : std::nullopt;
}
} // namespace nierfw::sdk
