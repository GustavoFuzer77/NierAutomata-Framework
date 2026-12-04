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
}
} // namespace nierfw::config
