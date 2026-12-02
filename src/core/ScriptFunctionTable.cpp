// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <Windows.h>

#include "Addresses.hpp"
#include "Memory.hpp"

#include "ScriptFunctionTable.hpp"

namespace nierfw::core::script_table {
namespace {
constexpr size_t MAX_NODES = 50000; // hard stop if the list is corrupt / layout is wrong

std::optional<uintptr_t> head() {
    const auto global = addresses::script_functions != nullptr ? addresses::script_functions->get() : std::nullopt;
    if (!global) {
        return std::nullopt;
    }
    const auto h = mem::safe_read<uintptr_t>(*global);
    return h && *h != 0 ? h : std::nullopt;
}

// Visits nodes until fn returns true (found), the list closes, or something is unreadable.
template <typename Fn> void walk(Fn&& fn, bool* closed = nullptr) {
    const auto first = head();
    if (!first) {
        return;
    }

    auto node = *first;
    for (size_t i = 0; i < MAX_NODES && node != 0; ++i) {
        if (fn(node)) {
            return;
        }
        const auto next = mem::safe_read<uintptr_t>(node + NodeLayout::next);
        if (!next) {
            return;
        }
        if (*next == *first) {
            if (closed != nullptr) {
                *closed = true;
            }
            return;
        }
        node = *next;
    }
}
} // namespace

// Standard CRC-32 (reflected, poly 0xEDB88320), same algorithm as AutomataMP's utility/Crc32.cpp.
uint32_t crc32(std::string_view s) {
    uint32_t crc = 0xFFFFFFFF;
    for (const auto c : s) {
        crc ^= static_cast<uint8_t>(c);
        for (int j = 0; j < 8; ++j) {
            crc = (crc >> 1) ^ (0u - (crc & 1u) & 0xEDB88320u);
        }
    }
    return ~crc;
}

std::optional<uintptr_t> find(std::string_view name) {
    const auto wanted = crc32(name);
    std::optional<uintptr_t> result{};

    walk([&](uintptr_t node) {
        const auto crc = mem::safe_read<uint32_t>(node + NodeLayout::crc);
        if (crc && *crc == wanted) {
            const auto fn = mem::safe_read<uintptr_t>(node + NodeLayout::function);
            if (fn && *fn != 0) {
                result = *fn;
            }
            return true;
        }
        return false;
    });

    return result;
}

void for_each_node(const std::function<bool(uintptr_t node)>& fn) {
    walk([&](uintptr_t node) { return fn(node); });
}

Summary summarize() {
    Summary s{};
    s.available = head().has_value();
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));

    walk(
        [&](uintptr_t node) {
            ++s.nodes;
            const auto fn = mem::safe_read<uintptr_t>(node + NodeLayout::function);
            if (fn) {
                const auto section = mem::section_of(base, *fn);
                if (section && section->executable) {
                    ++s.functions_in_code;
                }
            }
            return false;
        },
        &s.cycle_closed);

    return s;
}
} // namespace nierfw::core::script_table
