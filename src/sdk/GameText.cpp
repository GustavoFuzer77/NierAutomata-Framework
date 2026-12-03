#include <format>
#include <mutex>
#include <string>
#include <unordered_map>

#include <Windows.h>

#include "core/Addresses.hpp"
#include "core/Memory.hpp"
#include "SehCall.hpp"
#include "UiText.hpp"

#include "GameText.hpp"

namespace nierfw::sdk::text {
namespace {
std::optional<uintptr_t> fn(core::Anchor* a) {
    return a != nullptr && a->ok() ? a->get() : std::nullopt;
}

// fn(a0[, a1[, a2]]) through the SEH-guarded generic caller (first argument passed as `self`).
std::optional<uint64_t> call(core::Anchor* a, uint64_t a0, uint64_t a1 = 0, uint64_t a2 = 0) {
    const auto f = fn(a);
    if (!f) {
        return std::nullopt;
    }
    const uint64_t args[4]{a1, a2, 0, 0};
    uint64_t out{};
    return seh::call_generic(*f, static_cast<uintptr_t>(a0), args, 0, false, &out) ? std::optional{out} : std::nullopt;
}

// UTF-16 string at `p` (SEH-checked, at most 1024 characters) -> UTF-8.
std::optional<std::string> read_wide(uintptr_t p) {
    if (p == 0) {
        return std::nullopt;
    }
    std::wstring w{};
    for (size_t i = 0; i < 1024; ++i) {
        const auto c = mem::safe_read<wchar_t>(p + i * sizeof(wchar_t));
        if (!c) {
            return std::nullopt;
        }
        if (*c == L'\0') {
            break;
        }
        w.push_back(*c);
    }
    if (w.empty()) {
        return std::nullopt;
    }
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::mutex g_mutex{};
std::unordered_map<int32_t, std::string> g_item_names{};
} // namespace

std::optional<uint32_t> hash(std::string_view key) {
    if (key.empty() || key.size() >= 128) { // the game hashes keys < 128 characters
        return std::nullopt;
    }
    const std::string z{key}; // NUL-terminated copy
    const auto h = call(addresses::text_hash, reinterpret_cast<uintptr_t>(z.c_str()));
    return h ? std::optional<uint32_t>{static_cast<uint32_t>(*h)} : std::nullopt;
}

std::optional<std::string> get(uint32_t h, int table) {
    const auto mgr = fn(addresses::text_manager);
    if (!mgr || h == 0 || table < 0 || table >= TABLE_COUNT) {
        return std::nullopt;
    }
    const auto p = call(addresses::text_lookup, *mgr, h, static_cast<uint64_t>(table));
    return p ? read_wide(static_cast<uintptr_t>(*p)) : std::nullopt;
}

std::optional<std::string> get_by_hash(uint32_t h) {
    for (int t = 0; t < TABLE_COUNT; ++t) {
        if (auto s = get(h, t)) {
            return s;
        }
    }
    return std::nullopt;
}

std::optional<std::string> get(std::string_view key) {
    const auto h = hash(key);
    if (!h) {
        return std::nullopt;
    }
    if (auto s = get_by_hash(*h)) {
        return s;
    }
    return ui_text::get(*h); // UI texts: area names, menu labels...
}

std::optional<std::string> location_name(int32_t id) {
    if (id < 0 || id > 0xD2) { // the game's own range check
        return std::nullopt;
    }
    // Same call as the loading screen: (id, 0, 0). 0 = no name for this id. ui_text caches the decoded text.
    const auto h = call(addresses::location_name_hash, static_cast<uint32_t>(id), 0, 0);
    if (!h || static_cast<uint32_t>(*h) == 0) {
        return std::nullopt;
    }
    return ui_text::get(static_cast<uint32_t>(*h));
}


std::optional<std::string> pod_program_name(int32_t program_id) {
    return program_id > 0 ? item_name(2000 + program_id) : std::nullopt;
}

std::optional<std::string> pod_name(int index) {
    if (index < 0 || index > 2) {
        return std::nullopt;
    }
    return get(std::format("CORE_POD_NAME_{:02d}", index + 1));
}

std::optional<std::string> item_name(int32_t item_id) {
    if (item_id < 0) {
        return std::nullopt;
    }
    {
        std::scoped_lock _{g_mutex};
        if (const auto it = g_item_names.find(item_id); it != g_item_names.end()) {
            return it->second;
        }
    }
    const auto table = call(addresses::item_text_table, static_cast<uint32_t>(item_id));
    const auto h = call(addresses::item_text_hash, static_cast<uint32_t>(item_id));
    if (!table || !h) {
        return std::nullopt;
    }
    auto name = get(static_cast<uint32_t>(*h), static_cast<int32_t>(*table));
    if (name) { // only cache hits: the text may not be loaded yet (title screen)
        std::scoped_lock _{g_mutex};
        g_item_names[item_id] = *name;
    }
    return name;
}
} // namespace nierfw::sdk::text
