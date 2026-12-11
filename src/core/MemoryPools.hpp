#pragma once

#include <string>
#include <vector>

#include "sdk/MemoryPools.hpp"

// Bigger game memory pools for large texture/model mods (config.ini [Memory]), see sdk/MemoryPools.hpp.
// The pools are created once, early in the game's startup, so the sizes are rewritten from DllMain:
// the game's code hasn't run yet then (dinput8.dll is a static import of the exe).
namespace nierfw::core::memory_pools {
// DllMain, after config::load and addresses::register_all. No-op when [Memory] asks for nothing.
// Doesn't log (the log isn't open yet): the outcome is kept for log_startup_report.
void apply_at_startup();

// Writes what apply_at_startup did to the log. Call once the log is open.
void log_startup_report();

struct Status {
    bool requested{};    // [Memory] asked for a change
    bool applied{};      // at least one size was rewritten
    std::string failure; // why nothing could be applied (empty otherwise)
    std::vector<sdk::memory_pools::Patch> patches;
    std::vector<std::string> warnings;
};
const Status& status();

// Every pool with its current size (parsed again from the code on each call; empty if the anchor failed).
std::vector<sdk::memory_pools::Pool> pools();
} // namespace nierfw::core::memory_pools
