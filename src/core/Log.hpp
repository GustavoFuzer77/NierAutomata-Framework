#pragma once

#include <functional>
#include <string>

#include <spdlog/spdlog.h>

namespace nierfw::log {
// Sets up spdlog as the default logger: nierframework/log.txt (+ console window if enabled in config)
// + an in-memory ring buffer for the ImGui log console.
void init(bool console, int level);
void shutdown();

struct Line {
    spdlog::level::level_enum level;
    std::string text;
};

// Visits buffered lines under the buffer's lock (keep the visitor cheap).
void for_each_line(const std::function<void(const Line&)>& fn);
void clear_lines();
} // namespace nierfw::log
