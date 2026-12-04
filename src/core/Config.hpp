#pragma once

namespace nierfw::config {
// Values read from nierframework/config.ini at boot. Missing file/keys -> defaults.
struct Settings {
    bool console{false};   // [General] Console=1 opens a debug console window
    int log_level{2};      // [General] LogLevel: 0=trace 1=debug 2=info 3=warn 4=error
    bool ui_self_test{false}; // [Debug] UiSelfTest=1 draws every panel every frame (smoke tests)
    bool menu_open_on_start{false}; // [Debug] MenuOpenOnStart=1 opens the menu (and blocks game input) at startup
    bool developer_mode{false};     // [Debug] DeveloperMode=1 shows the developer tabs (Anchors, Hooks, Entities, Camera)
    bool force_present_tick{false}; // [Debug] ForcePresentTick=1 treats the render thread as the game thread (smoke tests)
    bool log_spawns{false};         // [Debug] LogSpawns=1 logs every entity the game spawns (name, model ids, handle)
};

const Settings& get();
void load();
} // namespace nierfw::config
