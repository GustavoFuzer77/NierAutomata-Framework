#pragma once

#include <string>
#include <vector>

namespace nierfw::plugin {
struct PluginInfo {
    std::string name;
    bool loaded{};      // LoadLibrary succeeded
    bool initialized{}; // nierfw_plugin_initialize returned true
    std::string error;
};

// Loads every DLL in nierframework/plugins (sorted) and initializes it. Call once, on the init thread,
// after anchors are resolved. Plugins are never unloaded.
void load_all();

std::vector<PluginInfo> plugins(); // thread-safe copy
} // namespace nierfw::plugin
