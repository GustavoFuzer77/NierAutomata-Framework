#include <cwchar>
#include <cwctype>
#include <string_view>

#include <Windows.h>

#include "Paths.hpp"

#include "Config.hpp"

namespace nierfw::config {
namespace {
Settings g_settings{};
}

const Settings& get() {
    return g_settings;
}

void load() {
    const auto ini = (paths::framework_dir() / L"config.ini").wstring();

    g_settings.console = GetPrivateProfileIntW(L"General", L"Console", 0, ini.c_str()) != 0;
    g_settings.log_level = static_cast<int>(GetPrivateProfileIntW(L"General", L"LogLevel", 2, ini.c_str()));
    g_settings.ui_self_test = GetPrivateProfileIntW(L"Debug", L"UiSelfTest", 0, ini.c_str()) != 0;
    g_settings.menu_open_on_start = GetPrivateProfileIntW(L"Debug", L"MenuOpenOnStart", 0, ini.c_str()) != 0;
    g_settings.developer_mode = GetPrivateProfileIntW(L"Debug", L"DeveloperMode", 0, ini.c_str()) != 0;
    g_settings.force_present_tick = GetPrivateProfileIntW(L"Debug", L"ForcePresentTick", 0, ini.c_str()) != 0;
    g_settings.log_spawns = GetPrivateProfileIntW(L"Debug", L"LogSpawns", 0, ini.c_str()) != 0;

    // [Memory]: LimitBreak=0/1 plus any "<pool name>=<MB>" line (pool names contain spaces and '+').
    g_settings.memory_limit_break = false;
    g_settings.memory_pools.clear();
    std::vector<wchar_t> section(32 * 1024);
    const auto len = GetPrivateProfileSectionW(L"Memory", section.data(), static_cast<DWORD>(section.size()), ini.c_str());
    for (const wchar_t* line = section.data(); line < section.data() + len && *line != L'\0'; line += wcslen(line) + 1) {
        const std::wstring_view entry{line};
        const auto eq = entry.find(L'=');
        if (eq == std::wstring_view::npos || entry.starts_with(L';')) {
            continue;
        }
        const auto trim = [](std::wstring_view s) {
            while (!s.empty() && iswspace(s.front())) {
                s.remove_prefix(1);
            }
            while (!s.empty() && iswspace(s.back())) {
                s.remove_suffix(1);
            }
            return s;
        };
        const auto key = trim(entry.substr(0, eq));
        const std::wstring value{trim(entry.substr(eq + 1))};
        if (_wcsicmp(std::wstring{key}.c_str(), L"LimitBreak") == 0) {
            g_settings.memory_limit_break = _wtoi(value.c_str()) != 0;
            continue;
        }
        wchar_t* end{};
        const double mb = wcstod(value.c_str(), &end);
        if (key.empty() || end == value.c_str()) {
            continue;
        }
        g_settings.memory_pools.emplace_back(paths::to_utf8(std::filesystem::path{std::wstring{key}}), mb);
    }
}
} // namespace nierfw::config
