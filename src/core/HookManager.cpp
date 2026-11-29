#include <spdlog/spdlog.h>

#include "HookManager.hpp"

namespace nierfw::core {
HookManager& HookManager::get() {
    static HookManager instance{};
    return instance;
}

safetyhook::InlineHook* HookManager::create_inline(std::string_view name, void* target, void* destination) {
    if (target == nullptr) {
        spdlog::error("[Hook] {}: target is null, not hooking", name);
        return nullptr;
    }

    auto result = safetyhook::InlineHook::create(target, destination);

    if (!result) {
        spdlog::error("[Hook] {}: inline hook at {:p} FAILED (error type {}, ip {:p})", name, target,
            static_cast<int>(result.error().type), static_cast<void*>(result.error().ip));
        return nullptr;
    }

    spdlog::info("[Hook] {}: inline hook at {:p} OK", name, target);

    std::scoped_lock _{m_mutex};
    auto& entry = m_inline.emplace_back(Info{std::string{name}, target, false}, std::make_unique<safetyhook::InlineHook>(std::move(*result)));
    return entry.second.get();
}

safetyhook::MidHook* HookManager::create_mid(std::string_view name, void* target, safetyhook::MidHookFn destination) {
    if (target == nullptr) {
        spdlog::error("[Hook] {}: target is null, not hooking", name);
        return nullptr;
    }

    auto result = safetyhook::MidHook::create(target, destination);

    if (!result) {
        spdlog::error("[Hook] {}: mid hook at {:p} FAILED (error type {})", name, target, static_cast<int>(result.error().type));
        return nullptr;
    }

    spdlog::info("[Hook] {}: mid hook at {:p} OK", name, target);

    std::scoped_lock _{m_mutex};
    auto& entry = m_mid.emplace_back(Info{std::string{name}, target, true}, std::make_unique<safetyhook::MidHook>(std::move(*result)));
    return entry.second.get();
}

std::vector<HookManager::Info> HookManager::list() {
    std::scoped_lock _{m_mutex};
    std::vector<Info> out{};

    for (const auto& [info, _h] : m_inline) {
        out.push_back(info);
    }
    for (const auto& [info, _h] : m_mid) {
        out.push_back(info);
    }

    return out;
}
} // namespace nierfw::core
