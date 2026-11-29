#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <safetyhook.hpp>

namespace nierfw::core {
// Central owner of every hook the framework installs. Failures are logged, never thrown:
// callers get nullptr and must disable the dependent feature.
class HookManager {
public:
    static HookManager& get();

    safetyhook::InlineHook* create_inline(std::string_view name, void* target, void* destination);
    safetyhook::MidHook* create_mid(std::string_view name, void* target, safetyhook::MidHookFn destination);

    struct Info {
        std::string name;
        void* target;
        bool mid;
    };
    std::vector<Info> list();

private:
    std::mutex m_mutex{};
    std::vector<std::pair<Info, std::unique_ptr<safetyhook::InlineHook>>> m_inline{};
    std::vector<std::pair<Info, std::unique_ptr<safetyhook::MidHook>>> m_mid{};
};
} // namespace nierfw::core
