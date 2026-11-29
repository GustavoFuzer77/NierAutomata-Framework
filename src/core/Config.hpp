#pragma once

namespace nierfw::config {
// Values read from nierframework/config.ini at boot. Missing file/keys -> defaults.
struct Settings {
    bool console{false};   // [General] Console=1 opens a debug console window
    int log_level{2};      // [General] LogLevel: 0=trace 1=debug 2=info 3=warn 4=error
};

const Settings& get();
void load();
} // namespace nierfw::config
